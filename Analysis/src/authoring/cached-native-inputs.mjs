import fs from 'node:fs';
import path from 'node:path';
import {gzipSync, gunzipSync} from 'node:zlib';
import {createHash, randomUUID} from 'node:crypto';
import {withNativeInspectorCache} from '../parse/parse-assets.mjs';
import {sha256File} from '../shared/io.mjs';
import {prepareNativeInputs} from './prepare-native-inputs.mjs';
import {canonical, fileHash, hash, json, requireFact, verifySourceReceipt} from './prepared-inputs.mjs';

const batchSchema = 'dual-overclock-reward.uasset-batch-result.v1';
const digest = value => hash(canonical(value));
const checksum = (key,payload) => createHash('sha256').update(key).update(payload).digest('hex');
const sourceKeyOf = source => digest({pak:source.pak.sha256,shippingExe:source.shippingExe.sha256});
const cacheRoot = options => path.resolve(options.cacheDirectory ?? path.join(options.publicRoot,'.local/native-cache'));

function direct(filename) {
  const stat = fs.lstatSync(filename, {throwIfNoEntry:false});
  requireFact(!stat?.isSymbolicLink(), 'Linked native cache path: '+filename);
  return stat;
}

function directory(root) {
  const parent = path.dirname(root);
  if (parent !== root) directory(parent);
  if (!direct(root)) fs.mkdirSync(root);
}

function publish(filename, bytes) {
  direct(filename);
  const pending = filename+'.'+randomUUID();
  fs.writeFileSync(pending, bytes, {flag:'wx'});
  fs.renameSync(pending, filename);
}

function saveAnchor(root, sourceKey, receipt, profile) {
  const profileSha256 = fileHash(profile);
  const snapshot = path.join(root,profileSha256+'.profile.json');
  if (!direct(snapshot)) publish(snapshot,fs.readFileSync(profile));
  requireFact(fileHash(snapshot)===profileSha256,'Damaged native cache profile: '+snapshot);
  const record = {schema:1,sourceKey,receipt:path.resolve(receipt),receiptSha256:fileHash(receipt),profileSha256};
  publish(path.join(root,sourceKey+'.json'),JSON.stringify(record));
}

function loadAnchor(root,sourceKey) {
  const anchor = path.join(root,sourceKey+'.json');
  if (!direct(anchor)) return;
  const saved = json(anchor);
  requireFact(saved.schema===1 && saved.sourceKey===sourceKey && /^[0-9a-f]{64}$/.test(saved.profileSha256),
    'Invalid native cache anchor: '+anchor);
  const profile = path.join(root,saved.profileSha256+'.profile.json');
  requireFact(direct(saved.receipt)?.isFile() && fileHash(saved.receipt)===saved.receiptSha256 &&
    direct(profile)?.isFile() && fileHash(profile)===saved.profileSha256,
    'Stale native cache anchor. Supply a verified ReuseReceipt or request FreshExtraction.');
  return {receipt:saved.receipt,profile};
}

// Register a retained private preparation without rebuilding or copying Content.
// The actual PAK and EXE are still hashed on every preparation.
export function registerNativeSource(options) {
  const root = cacheRoot(options);
  const profile = options.reuseProfile ?? path.join(options.publicRoot,'Authoring/native-compatibility.json');
  const {receipt} = verifySourceReceipt(options.reuseReceipt,profile);
  const sourceKey = sourceKeyOf(receipt.source);
  directory(root);
  saveAnchor(root,sourceKey,options.reuseReceipt,profile);
  return {sourceKey, ...loadAnchor(root,sourceKey)};
}

function inspectorIdentity({inspector,dotnet}) {
  const folder = path.dirname(inspector);
  const dependencies = fs.readdirSync(folder).filter(name => /\.(dll|deps\.json|runtimeconfig\.json)$/i.test(name)).sort();
  return digest({schema:1, batchSchema, engine:'UE4.27', mappings:null,
    inspector:fileHash(inspector), host:fileHash(dotnet),
    dependencies:dependencies.map(name => [name,fileHash(path.join(folder,name))])});
}

function inspectionKey(input, content, tool) {
  const relative = path.relative(content,input).replaceAll('\\','/');
  requireFact(!relative.startsWith('../') && !path.isAbsolute(relative) && relative.endsWith('.uasset'),
    'Inspector input outside original Content: '+input);
  const members = ['.uasset','.uexp','.ubulk'].map(ext => {
    const filename = input.slice(0,-7)+ext;
    return [ext,direct(filename) ? fileHash(filename) : null];
  });
  return digest({tool,packagePath:'/Game/'+relative.slice(0,-7).toLowerCase(),members});
}

// The source receipt deliberately excludes inspection output. Never import a
// historical batch-result.json as proof that its JSON files are authentic.
function batchCache(root, content, tool, stats) {
  let previous;
  return (list, dir, inspect) => {
    // The preparer has parsed the preceding batch into memory by this point.
    if (previous) fs.rmSync(previous,{recursive:true});
    previous = dir;
    const entries = list.map(input => {
      const key = inspectionKey(input,content,tool);
      const filename = path.join(root,key+'.bin');
      return {input,key,filename,hit:!!direct(filename)};
    });
    const misses = entries.filter(e=>!e.hit);
    const batch = misses.length ? inspect(misses.map(e=>e.input)) : null;
    if (batch) requireFact(batch.schema===batchSchema && batch.engine==='UE4.27' && batch.mappings===null,
      'Unexpected native Inspector format or options');
    const rows = new Map(batch?.results.map(row=>[path.resolve(row.input).toLowerCase(),row]));
    const results = entries.map(({input,key,filename,hit}) => {
      if (hit) {
        const packed = fs.readFileSync(filename), payload = packed.subarray(64);
        requireFact(packed.toString('utf8',0,64)===checksum(key,payload),
          'Damaged native inspection cache: '+filename);
        const output = path.join(dir,key+'.json');
        fs.writeFileSync(output,gunzipSync(payload),{flag:'wx'});
        stats.hits++;
        return {input,output,success:true};
      }
      const row = rows.get(path.resolve(input).toLowerCase());
      requireFact(row?.success && path.resolve(row.output)===path.join(dir,hash(path.resolve(row.input)).slice(0,20)+'.json')
        && direct(row.output)?.isFile(), 'Invalid native Inspector output for '+input);
      const raw = fs.readFileSync(row.output);
      JSON.parse(raw.toString('utf8'));
      const payload = gzipSync(raw,{level:1});
      publish(filename,Buffer.concat([Buffer.from(checksum(key,payload)),payload]));
      stats.misses++;
      return row;
    });
    return {results};
  };
}

export async function prepareCachedNativeInputs(options) {
  const {publicRoot,pak,shippingExe,reuseReceipt,reuseProfile,freshExtraction,keepInspection} = options;
  requireFact(!reuseProfile || reuseReceipt,'ReuseProfile requires ReuseReceipt');
  requireFact(!freshExtraction || !reuseReceipt,'FreshExtraction conflicts with ReuseReceipt');
  const output = path.resolve(options.outputDirectory);
  const root = cacheRoot(options);
  const independent = (a,b) => path.isAbsolute(path.relative(a,b)) || path.relative(a,b).split(path.sep)[0]==='..';
  requireFact(independent(root,output) && independent(output,root),
    'Keep the native cache separate from the preparation output');
  directory(output);
  requireFact(fs.readdirSync(output).length===0,'Native output must be empty/private: '+output);
  const inspections = path.join(root,'inspection');
  directory(inspections);
  const profile = path.join(publicRoot,'Authoring/native-compatibility.json');
  const sourceKey = digest({pak:await sha256File(pak),shippingExe:await sha256File(shippingExe)});
  const saved = !reuseReceipt && !freshExtraction ? loadAnchor(root,sourceKey) : null;
  const receipt = reuseReceipt ?? saved?.receipt;
  const oldProfile = reuseProfile ?? saved?.profile;
  // Explicit receipt-only calls retain the strict legacy fact-reuse checks.
  // A profile supplied by the caller or the anchor forces semantic revalidation.
  if (keepInspection) {
    requireFact(receipt,'KeepInspection requires a verified source receipt or a populated cache');
    return prepareNativeInputs({...options,reuseReceipt:receipt,reuseProfile:oldProfile ?? profile});
  }
  const scratch = fs.mkdtempSync(path.join(output,'.native-'));
  const stats = {hits:0,misses:0};
  try {
    const content = receipt ? path.join(path.dirname(path.resolve(receipt)),'Content')
      : path.join(scratch,'extraction/unpacked/FSD/Content');
    const cache = batchCache(inspections,content,inspectorIdentity(options),stats);
    const prepared = await withNativeInspectorCache(cache,()=>prepareNativeInputs({
      ...options,outputDirectory:scratch,reuseReceipt:receipt,reuseProfile:oldProfile
    }));
    const source = json(prepared.receiptFile).source;
    requireFact(sourceKeyOf(source)===sourceKey,'Originals changed during preparation');
    const receiptFile = path.join(output,'source-receipt.json');
    for (const name of ['Content','dependency-inventory.json','native-facts.json','source-receipt.json'])
      fs.renameSync(path.join(scratch,name),path.join(output,name));
    if (!saved) saveAnchor(root,sourceKey,receipt ?? receiptFile,oldProfile ?? profile);
    return {...prepared,receiptFile,cacheDirectory:root,sourceReceipt:receipt ?? null,inspection:stats};
  } finally {
    // Only this invocation's unique workspace, never a prior batch or cache.
    fs.rmSync(scratch,{recursive:true,force:true,maxRetries:3});
  }
}
