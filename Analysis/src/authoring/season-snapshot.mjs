import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';
import { runInspector } from '../parse/parse-assets.mjs';
import { objectReference } from './native-semantics.mjs';
import { canonical, fileHash, json, requireFact } from './prepared-inputs.mjs';

export const snapshotSchema = 'dor.season-overclock-snapshot.v1';
export const environmentLimit = 'Cooked asset inspection cannot establish Shipping constructor defaults, native executable behavior, or Blueprint bytecode behavior.';
export const key = value => value.toLowerCase();
export const packageOf = objectPath => objectPath.split('.')[0];
export const isGameObject = value => typeof value === 'string' && /^\/Game\/[^.]+\.[^/]+$/i.test(value);
export const guid = value => {
  const normalized = typeof value === 'string' ? value.replaceAll(/[-{}]/g, '').toLowerCase() : '';
  return /^[a-f0-9]{32}$/.test(normalized) && !/^0+$/.test(normalized) ? normalized : null;
};

const bankClass = '/script/fsd.overclockbank';
const rootClass = '/script/fsd.overclockupgrade';
const referenceDepth = 2;
const presentation = /^(?:Name|Description|StatTexts?|DisplayName|Tooltip|Icon|Thumbnail|UpgradeCraftingCost|ResourceCost)$/i;
const leafLinks = /^(?:CombinedUpgrades)$/i;
const terminalRefs = /^(?:Category|SchematicCategory|.*(?:Icon|Sound|Mesh|Particle|Animation|Material|Texture))$/i;
const cosmeticPackages = /^\/game\/(?:audio|art|characterstructure|character\/rumble|ui|localization|particles|vfx|materials|textures)\//i;
const propertyType = property => property.$type.split(',')[0].split('.').at(-1);
const byPath = (a, b) => key(a).localeCompare(key(b), 'en');

function indexContent(content) {
  const packages = new Map();
  function visit(directory) {
    for (const entry of fs.readdirSync(directory, { withFileTypes: true })) {
      const filename = path.join(directory, entry.name);
      if (entry.isDirectory()) visit(filename);
      if (!entry.isFile() || !/\.uasset$/i.test(entry.name)) continue;
      const packagePath = '/Game/' + path.relative(content, filename).replaceAll('\\', '/').slice(0, -7);
      requireFact(!packages.has(key(packagePath)), 'Ambiguous package path ' + packagePath);
      packages.set(key(packagePath), { packagePath, filename });
    }
  }
  requireFact(fs.statSync(path.join(content, 'WeaponsNTools'), { throwIfNoEntry: false })?.isDirectory(),
    'Expected an extracted Content root containing WeaponsNTools');
  visit(content);
  return packages;
}

function packageMembers(filename) {
  const members = {};
  for (const extension of ['.uasset', '.uexp', '.ubulk', '.uptnl']) {
    const member = filename.slice(0, -7) + extension;
    if (fs.existsSync(member)) members[extension] = { bytes: fs.statSync(member).size, sha256: fileHash(member) };
  }
  return members;
}

function inspect(dotnet, inspectorPath, reads, workingDirectory) {
  const results = new Map();
  for (let offset = 0; offset < reads.length; offset += 128) {
    const files = reads.slice(offset, offset + 128);
    const batchDirectory = fs.mkdtempSync(path.join(workingDirectory, 'batch-'));
    const list = files.map(x => x.filename);
    try {
      let batch;
      try {
        batch = runInspector(dotnet, list, batchDirectory, { inspectorPath, readResult: json });
      } catch (error) {
        if (!error.message.startsWith('UAssetInspector failed with exit code 1.')) throw error;
        // UAssetInspector writes its per-package results even when a package fails to parse.
        batch = json(path.join(batchDirectory, 'batch-result.json'));
      }
      const requested = new Map(files.map(row => [key(row.filename), row]));
      requireFact(Array.isArray(batch.results), 'Missing per-package inspector results');
      for (const row of batch.results) {
        const input = key(path.resolve(row.input));
        const request = requested.get(input);
        requireFact(request, 'Unexpected or duplicate inspector input ' + row.input);
        requested.delete(input);
        const { packagePath, filename } = request;
        const members = packageMembers(filename);
        results.set(key(packagePath), {
          packagePath, members, ...(row.success ? { document: json(row.output) } : { error: row.error })
        });
      }
      requireFact(requested.size === 0, 'Inspector omitted package results');
    } finally {
      const realBatch = fs.realpathSync(batchDirectory);
      requireFact(path.dirname(realBatch) === fs.realpathSync(workingDirectory), 'Inspector scratch path escaped output');
      fs.rmSync(realBatch, { recursive: true });
    }
  }
  return results;
}

function describeBank(packagePath, document) {
  const resolve = index => objectReference(document, packagePath, index);
  const banks = document.Exports.flatMap((exp, index) =>
    key(resolve(exp.ClassIndex) ?? '') === bankClass ? [{ exp, objectPath: resolve(index + 1) }] : []);
  requireFact(banks.length === 1, 'Expected exactly one OverclockBank export');
  const { exp, objectPath } = banks[0];
  const data = new Map((exp.Data ?? []).map(prop => [prop.Name, prop]));
  const weaponPath = resolve(data.get('OwningItem')?.Value);
  const map = data.get('Overclocks');
  requireFact(isGameObject(weaponPath), 'Missing serialized weapon owner');
  requireFact(map && propertyType(map) === 'MapPropertyData' && Array.isArray(map.Value),
    'Missing serialized Overclocks map');
  const roots = map.Value.map(([upgrade]) => resolve(upgrade.Value));
  requireFact(roots.every(isGameObject) && new Set(roots.map(key)).size === roots.length, 'Invalid or duplicate bank root references');
  return { packagePath, objectPath, weaponPath, roots: roots.sort(byPath) };
}

function typedValue(property, resolve, edges, follow, depth, issues) {
  let type = propertyType(property);
  const value = property.Value ?? (type === 'BytePropertyData' ? property.EnumValue ?? property.ByteValue : property.Value);
  let normalized = value;
  if (/^(?:Object|Class|WeakObject|Interface)PropertyData$/.test(type)) {
    normalized = resolve(value);
  } else if (/^Soft(?:Object|Class)PropertyData$/.test(type)) {
    const assetName = value?.AssetPath?.AssetName;
    const packageName = value?.AssetPath?.PackageName;
    const subPath = value?.SubPathString;
    if (assetName && assetName !== 'None') {
      normalized = (packageName && !assetName.startsWith('/') ? packageName + '.' : '') +
        assetName + (subPath && subPath !== 'None' ? ':' + subPath : '');
    } else {
      normalized = null;
      if (value && assetName !== 'None' && assetName !== null) {
        issues.add('Unresolved soft reference ' + property.Name);
        return { type, evidence: 'undecoded' };
      }
    }
  } else if (type === 'StructPropertyData' && Array.isArray(value)) {
    return { type: property.StructType ?? type, value: fieldsOf(value, resolve, edges, follow, depth, issues) };
  } else if (/^(?:Array|Map|Set)PropertyData$/.test(type) && Array.isArray(value)) {
    const item = entry => typedValue(entry, resolve, edges, follow, depth, issues);
    normalized = type === 'MapPropertyData' ? value.map(([k, v]) => [item(k), item(v)]) : value.map(item);
    if (type !== 'ArrayPropertyData') normalized.sort((a, b) => canonical(a).localeCompare(canonical(b), 'en'));
  } else if (type === 'GuidPropertyData') {
    normalized = guid(value) ?? value;
  } else if (value === undefined || /(?:Unknown|Raw)PropertyData$/.test(type)) {
    issues.add('Unresolved ' + type + ' ' + property.Name);
    return { type, evidence: 'undecoded' };
  }
  if (type === 'BytePropertyData' && property.EnumType && property.EnumType !== 'None') type += '<' + property.EnumType + '>';
  if (follow && isGameObject(normalized) && (depth === 0 || !cosmeticPackages.test(normalized))) {
    edges.push({ objectPath: normalized, cost: depth });
  }
  return { type, value: normalized };
}

function fieldsOf(data, resolve, edges, follow, depth, issues) {
  const entries = new Map();
  for (const property of data) {
    if (presentation.test(property.Name)) continue;
    const field = property.Name + (property.ArrayIndex ? '[' + property.ArrayIndex + ']' : '');
    requireFact(!entries.has(field), 'Duplicate serialized field ' + field);
    entries.set(field, typedValue(property, resolve, edges, follow && !terminalRefs.test(property.Name),
      leafLinks.test(property.Name) ? 0 : depth, issues));
  }
  return Object.fromEntries([...entries].sort(([a], [b]) => byPath(a, b)));
}

function inspectObject(objectPath, read) {
  if (!read) return { objectPath, evidence: 'missing-package' };
  if (!read.document) return { objectPath, evidence: 'inspector-failed', detail: read.error };
  const { document, packagePath } = read;
  const resolve = index => objectReference(document, packagePath, index);
  try {
    if (!read.exports) {
      read.exports = new Map();
      for (const [index, exp] of document.Exports.entries()) {
        const exportPath = resolve(index + 1);
        const list = read.exports.get(key(exportPath)) ?? [];
        list.push({ objectPath: exportPath, exp });
        read.exports.set(key(exportPath), list);
      }
    }
    const matches = read.exports.get(key(objectPath));
    if (!matches) return { objectPath, evidence: 'missing-export' };
    if (matches.length !== 1) return { objectPath, evidence: 'ambiguous-export' };
    const { exp, objectPath: actualPath } = matches[0];
    const edges = [];
    const classPath = resolve(exp.ClassIndex);
    const archetypePath = resolve(exp.TemplateIndex);
    const superClassPath = resolve(exp.SuperIndex);
    const issues = new Set();
    const fields = fieldsOf(exp.Data ?? [], resolve, edges, true, 1, issues);
    for (const ref of [classPath, archetypePath, superClassPath, resolve(exp.ClassDefaultObject)]) {
      if (isGameObject(ref)) edges.push({ objectPath: ref, cost: 0 });
    }
    if (exp.ClassDefaultObject) {
      for (const [name, child] of read.exports) {
        if (child.length === 1 && name.startsWith(key(actualPath) + ':') &&
            /_GEN_VARIABLE$/i.test(child[0].exp.ObjectName)) {
          edges.push({ objectPath: child[0].objectPath, cost: 0 });
        }
      }
    }
    const observed = Array.isArray(exp.Data);
    // References inside the same package identify object/component exports, not extra package hops.
    for (const edge of edges) if (key(packageOf(edge.objectPath)) === key(packagePath)) edge.cost = 0;
    return { objectPath: actualPath, evidence: observed ? 'decoded-export' : 'opaque-export',
      classPath, archetypePath, superClassPath, fields, edges, issues: [...issues] };
  } catch (error) {
    return { objectPath, evidence: 'unresolved-export', detail: error.message };
  }
}

export function traceObjects(objects, starts) {
  const trace = new Map();
  const queue = starts.map(objectPath => ({ objectPath, cost: 0 }));
  for (let i = 0; i < queue.length; i++) {
    const { objectPath, cost } = queue[i];
    const id = key(objectPath);
    if (cost > referenceDepth || (trace.get(id)?.cost ?? Infinity) <= cost) continue;
    const observation = objects.get(id);
    trace.set(id, { objectPath, cost, observation });
    for (const edge of observation?.edges ?? []) queue.push({ objectPath: edge.objectPath, cost: cost + edge.cost });
  }
  return trace;
}

function findRoots(banks, objects) {
  return banks.flatMap(bank => bank.roots.map(objectPath => {
    const observation = objects.get(key(objectPath));
    const fields = observation?.fields;
    const nativeGuid = guid(fields?.SaveGameID?.value?.SaveGameID?.value);
    const rootClassObserved = key(observation?.classPath ?? '') === rootClass;
    return { objectPath, weaponPath: bank.weaponPath, nativeGuid, rootClassObserved,
      evidence: observation?.evidence ?? 'missing-observation' };
  }));
}

async function streamFileHash(filename) {
  const digest = createHash('sha256');
  for await (const chunk of fs.createReadStream(filename)) digest.update(chunk);
  return digest.digest('hex');
}

export async function captureSeason({ content, directory, dotnet, inspector, shippingExe, seeds }) {
  const indexed = indexContent(content);
  const banks = [], bankGaps = [], reads = new Map(), objects = new Map();
  const bankInputs = [...indexed.values()].filter(row =>
    /^\/Game\/WeaponsNTools\//i.test(row.packagePath) && /\/(?:OSB_|[^/]*OverclockBank)[^/]*$/i.test(row.packagePath));
  requireFact(bankInputs.length > 0, 'No OverclockBank package candidates found in Content/WeaponsNTools');
  for (const [id, read] of inspect(dotnet, inspector, bankInputs, directory)) {
    reads.set(id, read);
    try {
      requireFact(read.document, read.error);
      banks.push(describeBank(read.packagePath, read.document));
    } catch (error) {
      bankGaps.push({ packagePath: read.packagePath, evidence: 'unresolved-bank', detail: error.message });
    }
  }
  const starts = [...banks.flatMap(bank => bank.roots), ...seeds];
  while (true) {
    const todo = [...traceObjects(objects, starts)].filter(([id]) => !objects.has(id));
    if (todo.length === 0) break;
    const packageKeys = new Set(todo.map(([, { objectPath }]) => key(packageOf(objectPath))));
    const newReads = [...packageKeys].filter(id => !reads.has(id) && indexed.has(id)).map(id => indexed.get(id));
    for (const [id, read] of inspect(dotnet, inspector, newReads, directory)) reads.set(id, read);
    for (const [id, { objectPath }] of todo) objects.set(id, inspectObject(objectPath, reads.get(key(packageOf(objectPath)))));
  }
  return {
    schema: snapshotSchema,
    provenance: { inspectorSha256: fileHash(inspector), shippingExeSha256: shippingExe ? await streamFileHash(shippingExe) : null },
    banks: banks.sort((a, b) => byPath(a.weaponPath, b.weaponPath)),
    bankGaps: bankGaps.sort((a, b) => byPath(a.packagePath, b.packagePath)),
    roots: findRoots(banks, objects).sort((a, b) => byPath(a.objectPath, b.objectPath)),
    packages: [...reads.values()].map(({ packagePath, members }) => ({ packagePath, members })).sort((a, b) => byPath(a.packagePath, b.packagePath)),
    objects: [...objects.values()].sort((a, b) => byPath(a.objectPath, b.objectPath))
  };
}
