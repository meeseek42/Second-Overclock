import { canonical, requireFact } from './prepared-inputs.mjs';
import { environmentLimit, guid, isGameObject, key, packageOf, snapshotSchema, traceObjects } from './season-snapshot.mjs';

const reportSchema = 'dor.season-overclock-diff.v1';
const index = (rows, field) => new Map(rows.map(row => [key(row[field]), row]));
const same = (a, b) => canonical(a) === canonical(b);
const knownRoot = root => root.evidence === 'decoded-export' && root.rootClassObserved && root.nativeGuid;
const referenceType = /^(?:Soft)?(?:Object|Class|WeakObject|Interface)PropertyData$/;

function group(rows, selector) {
  const result = new Map();
  for (const row of rows) {
    const id = selector(row);
    if (!id) continue;
    if (!result.has(id)) result.set(id, []);
    result.get(id).push(row);
  }
  return result;
}

export function pairSources(pairs, profile) {
  const carrierByIndex = new Map((profile.carriers ?? []).map(row => [row.testIndex, row]));
  return new Map(pairs.map(pair => {
    const carrier = carrierByIndex.get(pair.testIndex);
    const paths = [pair.nativeShellObjectPath, ...(pair.orderedLeafObjectPaths ?? []), ...(pair.finalLeafObjectPaths ?? []),
      carrier?.finalChargedClass, ...(carrier?.classRelations ?? []).flatMap(row => [row.classPath, row.baseClassPath])];
    return [pair.pairId, [...new Set(paths.filter(isGameObject).filter(p => !key(p).startsWith('/game/dualoverclockreward/')))]];
  }));
}

function loadSnapshot(snapshot) {
  requireFact(snapshot.schema === snapshotSchema, 'Unsupported season snapshot schema');
  const objects = index(snapshot.objects, 'objectPath');
  const packages = index(snapshot.packages, 'packagePath');
  requireFact(objects.size === snapshot.objects.length && packages.size === snapshot.packages.length,
    'Duplicate snapshot object or package');
  const owners = group(snapshot.banks, bank => key(bank.weaponPath));
  const guidGroups = group(snapshot.roots, row => guid(row.nativeGuid));
  const pathGroups = group(snapshot.roots, row => key(row.objectPath));
  const ambiguity = new Map();
  for (const row of snapshot.roots) {
    const issues = [];
    if (owners.get(key(row.weaponPath))?.length !== 1) issues.push('ambiguous-bank-owner');
    if (pathGroups.get(key(row.objectPath)).length !== 1) issues.push('duplicate-bank-root-path');
    if (guidGroups.get(guid(row.nativeGuid))?.length > 1) issues.push('duplicate-native-guid');
    if (issues.length) ambiguity.set(row, issues);
  }
  return { ...snapshot, objects, packages, owners, guidGroups, pathGroups, ambiguity };
}

function matchRoots(old, next) {
  const previous = new Set(old.roots.filter(row => !old.ambiguity.has(row)));
  const current = new Set(next.roots.filter(row => !next.ambiguity.has(row)));
  const retained = [];
  function match(groups, from, by) {
    for (const before of previous) {
      const candidates = groups.get(from(before));
      if (candidates?.length !== 1) continue;
      const [after] = candidates;
      if (!current.has(after)) continue;
      retained.push({ before, after, matchedBy: by });
      previous.delete(before);
      current.delete(after);
    }
  }
  match(next.guidGroups, row => guid(row.nativeGuid), 'native-guid');
  match(next.pathGroups, row => key(row.objectPath), 'object-path');
  return { retained, previous, current };
}

function unmatchedStatus(root, opposing, opposingUnmatched) {
  if (!knownRoot(root)) return 'root-identity-unobserved';
  if (opposing.owners.get(key(root.weaponPath))?.length !== 1) return 'opposite-weapon-bank-unobserved';
  const unresolvedOpposite = [...opposingUnmatched, ...opposing.ambiguity.keys()].some(row =>
    key(row.weaponPath) === key(root.weaponPath) && (!knownRoot(row) || opposing.ambiguity.has(row)));
  return unresolvedOpposite ? 'opposite-root-identity-unobserved' : null;
}

function kindOf(before, after, field) {
  if (before === undefined || after === undefined) return 'serialized-field-presence';
  if (before.type !== after.type) return 'property-type';
  if (field === 'CombinedUpgrades') return 'ordered-leaf-references';
  const values = [before.value, after.value];
  if (values.every(value => typeof value === 'number')) return 'numeric';
  if (referenceType.test(before.type)) return 'reference';
  return 'serialized-value';
}

function comparableFields(value) {
  if (Array.isArray(value)) return value.map(comparableFields);
  if (!value || typeof value !== 'object') return value;
  if (referenceType.test(value.type ?? '') && typeof value.value === 'string') return { ...value, value: key(value.value) };
  return Object.fromEntries(Object.entries(value).map(([name, item]) => [name, comparableFields(item)]));
}

function hasUndecodedField(value) {
  return value && typeof value === 'object' &&
    (value.evidence === 'undecoded' || Object.values(value).some(hasUndecodedField));
}

function compareFields(before, after, field = '') {
  const changes = [];
  for (const name of [...new Set([...Object.keys(before), ...Object.keys(after)])].sort()) {
    const left = before[name], right = after[name], property = field ? field + '.' + name : name;
    if (left?.evidence || right?.evidence || same(left, right) || same(comparableFields(left), comparableFields(right))) continue;
    if (left?.type === right?.type && left?.value && right?.value &&
        [left.value, right.value].every(value => typeof value === 'object' && !Array.isArray(value) &&
          Object.values(value).every(item => item && typeof item === 'object' && 'type' in item))) {
      changes.push(...compareFields(left.value, right.value, property));
      continue;
    }
    if (hasUndecodedField(left) || hasUndecodedField(right)) continue;
    changes.push({ field: property, kind: kindOf(left, right, property),
      before: left ?? { evidence: 'absent-from-serialized-export' },
      after: right ?? { evidence: 'absent-from-serialized-export' } });
  }
  return changes;
}

function compareObjects(before, after) {
  if (before?.evidence !== 'decoded-export' || after?.evidence !== 'decoded-export') return [];
  const changes = [];
  for (const field of ['classPath', 'archetypePath', 'superClassPath']) {
    if (key(before[field] ?? '') !== key(after[field] ?? '')) {
      changes.push({ field, kind: 'reference', before: before[field], after: after[field] });
    }
  }
  changes.push(...compareFields(before.fields, after.fields));
  return changes;
}

function evidenceGaps(trace, side) {
  return [...trace.values()].flatMap(({ objectPath, observation }) => {
    const evidence = observation?.evidence ?? 'missing-observation';
    if (evidence === 'decoded-export' && !observation.issues?.length) return [];
    return [{ side, objectPath, evidence, ...(observation?.detail ? { detail: observation.detail } : {}),
      ...(observation?.issues?.length ? { issues: observation.issues } : {}) }];
  });
}

function compareTraces(old, next, oldStarts, nextStarts, rootLink) {
  const before = traceObjects(old.objects, oldStarts);
  const after = traceObjects(next.objects, nextStarts);
  const changes = [];
  const changedPackages = new Set();
  const matched = [...before.keys()].filter(id => after.has(id)).map(id => [id, id]);
  if (rootLink && key(rootLink.before.objectPath) !== key(rootLink.after.objectPath)) {
    matched.push([key(rootLink.before.objectPath), key(rootLink.after.objectPath)]);
  }
  for (const [a, b] of matched) {
    const oldExport = before.get(a).observation, newExport = after.get(b).observation;
    const fields = compareObjects(oldExport, newExport);
    if (!fields.length) continue;
    changedPackages.add(key(packageOf(newExport.objectPath)));
    changes.push({ beforeObjectPath: oldExport.objectPath, afterObjectPath: newExport.objectPath, fields });
  }
  const gaps = [...evidenceGaps(before, 'old'), ...evidenceGaps(after, 'new')];
  const hasGaps = new Set(gaps.map(gap => key(packageOf(gap.objectPath))));
  const byteChanges = [];
  const comparedPackages = new Set(matched.filter(([a, b]) => key(packageOf(a)) === key(packageOf(b)))
    .map(([, b]) => key(packageOf(b))));
  for (const id of comparedPackages) {
    const previous = old.packages.get(id), current = next.packages.get(id);
    if (!previous || !current || changedPackages.has(id) || same(previous.members, current.members)) continue;
    byteChanges.push({ packagePath: current.packagePath, beforeMembers: previous.members, afterMembers: current.members,
      evidence: hasGaps.has(id) ? 'bytes-changed-with-missing-observations' : 'bytes-changed-without-decoded-field-difference' });
  }
  return { changes, byteChanges, evidenceGaps: gaps };
}

function rootEvidence(root, side) {
  return knownRoot(root) ? [] : [{ side, objectPath: root.objectPath, evidence: 'root-identity-unobserved',
    nativeGuid: root.nativeGuid, rootClassObserved: root.rootClassObserved }];
}

function attachExisting(before, identityByPath, identityByGuid) {
  const pathMatch = identityByPath.get(key(before.objectPath));
  const guidMatch = identityByGuid.get(guid(before.nativeGuid));
  if (guidMatch && pathMatch && guidMatch.overclockId !== pathMatch.overclockId) return null;
  return pathMatch ?? guidMatch ?? null;
}

function bankCoverage(old, next, identities) {
  const paths = new Map(identities.map(row => [key(row.weaponIdObjectPath), row.weaponIdObjectPath]));
  for (const bank of [...old.banks, ...next.banks]) paths.set(key(bank.weaponPath), bank.weaponPath);
  return [...paths].flatMap(([id, weaponPath]) => {
    const oldCount = old.owners.get(id)?.length ?? 0, newCount = next.owners.get(id)?.length ?? 0;
    return oldCount === 1 && newCount === 1 ? [] : [{ weaponPath, oldCount, newCount }];
  });
}

function candidates(next, added, retained, existing) {
  const addedPaths = new Set(added.map(row => key(row.after.objectPath)));
  const identities = new Map(retained.map(row => [key(row.after.objectPath), row.overclockId]));
  for (const row of added) if (row.overclockId) identities.set(key(row.after.objectPath), row.overclockId);
  const observed = next.roots.filter(row => knownRoot(row) && !next.ambiguity.has(row));
  const sameWeapon = group(observed, row => key(row.weaponPath));
  const result = [];
  for (const row of added) {
    const { after } = row;
    const a = key(after.objectPath);
    for (const partner of sameWeapon.get(key(after.weaponPath)) ?? []) {
      const b = key(partner.objectPath);
      if (a === b || (addedPaths.has(b) && a > b)) continue;
      const roots = [after, partner].map(r => ({ objectPath: r.objectPath, nativeGuid: r.nativeGuid,
        overclockId: identities.get(key(r.objectPath)) ?? null }));
      if (roots.every(r => r.overclockId) && existing.has(roots.map(r => r.overclockId).sort().join('|'))) continue;
      result.push({ weaponPath: after.weaponPath, roots });
    }
  }
  return result;
}

export function compareSeasons(oldSnapshot, newSnapshot, { identities, profile, pairs, sources }) {
  const old = loadSnapshot(oldSnapshot), next = loadSnapshot(newSnapshot);
  const identityByPath = index(identities, 'objectPath');
  const identityByGuid = new Map(profile.roots.map(row => [guid(row.nativeGuid), identityByPath.get(key(row.sourceObjectPath))])
    .filter(([nativeGuid, identity]) => nativeGuid && identity));
  const { retained, previous, current } = matchRoots(old, next);
  const rootReports = [];
  const addReport = row => {
    const existing = attachExisting(row.before ?? row.after, identityByPath, identityByGuid);
    const result = { ...row, overclockId: existing?.overclockId ?? null, nameZh: existing?.nameZh ?? null };
    rootReports.push(result);
    return result;
  };
  const retainedReports = retained.map(row => {
    const { before, after } = row;
    const differences = compareTraces(old, next, [before.objectPath], [after.objectPath], row);
    differences.evidenceGaps.push(...rootEvidence(before, 'old'), ...rootEvidence(after, 'new'));
    const identityChanged = key(before.objectPath) !== key(after.objectPath) || key(before.weaponPath) !== key(after.weaponPath) ||
      (before.nativeGuid && after.nativeGuid && before.nativeGuid !== after.nativeGuid);
    const status = identityChanged || differences.changes.length ? 'changed' :
      differences.byteChanges.length ? 'byte-change-review' : differences.evidenceGaps.length ? 'incomplete-evidence' : 'no-observed-change';
    return addReport({ ...row, ...differences, status });
  });
  const added = [];
  for (const [side, unmatched, opposing, opposingUnmatched] of [['old', previous, next, current], ['new', current, old, previous]]) {
    for (const root of unmatched) {
      const reason = unmatchedStatus(root, opposing, opposingUnmatched);
      const report = addReport({ [side === 'old' ? 'before' : 'after']: root,
        status: reason ? 'unresolved-inventory' : side === 'old' ? 'removed' : 'added', ...(reason ? { reason } : {}) });
      if (report.status === 'added') added.push(report);
    }
  }
  for (const [side, snapshot] of [['old', old], ['new', next]]) {
    for (const [root, issues] of snapshot.ambiguity) {
      addReport({ [side === 'old' ? 'before' : 'after']: root, status: 'unresolved-inventory', issues });
    }
  }

  const rootById = group(rootReports.filter(row => row.status !== 'no-observed-change'), row => row.overclockId);
  const affectedPairs = [];
  for (const pair of pairs) {
    const rootReasons = [pair.overclockAId, pair.overclockBId].flatMap(id =>
      (rootById.get(id) ?? []).map(row => ({ overclockId: id, status: row.status })));
    const nativeSources = sources.get(pair.pairId) ?? [];
    const differences = compareTraces(old, next, nativeSources, nativeSources);
    if (!rootReasons.length && !Object.values(differences).some(rows => rows.length)) continue;
    const needsCompatibilityReview = differences.changes.length > 0 ||
      rootReasons.some(row => ['changed', 'removed', 'added'].includes(row.status));
    affectedPairs.push({
      pairId: pair.pairId, testIndex: pair.testIndex, formalDisplayNumber: pair.formalDisplayNumber,
      pairRootGuid: pair.pairRootGuid, schematicGuid: pair.schematicGuid,
      status: needsCompatibilityReview ? 'compatibility-review' : 'evidence-review', rootReasons, nativeSources: differences
    });
  }

  const existingPairs = new Set(pairs.map(pair => [pair.overclockAId, pair.overclockBId].sort().join('|')));
  const newPairCandidates = candidates(next, added, retainedReports, existingPairs);
  const linkedOld = new Set(rootReports.filter(row => row.before).map(row => row.overclockId));
  const coverage = bankCoverage(old, next, identities);
  const statuses = Object.fromEntries([...group(rootReports, row => row.status)].map(([status, rows]) => [status, rows.length]));
  return {
    schema: reportSchema,
    scope: 'Serialized native weapon-bank roots, ordered leaves, and bounded attributable asset references.',
    shippingLimit: environmentLimit,
    provenance: { old: old.provenance, new: next.provenance },
    summary: {
      oldBankCount: old.banks.length, newBankCount: next.banks.length,
      oldRootCount: old.roots.length, newRootCount: next.roots.length,
      rootStatuses: statuses,
      compatibilityReviewPairs: affectedPairs.filter(pair => pair.status === 'compatibility-review').length,
      evidenceReviewPairs: affectedPairs.filter(pair => pair.status === 'evidence-review').length,
      theoreticalPairCandidates: newPairCandidates.length
    },
    inventoryEvidence: {
      oldUnresolvedBanks: old.bankGaps, newUnresolvedBanks: next.bankGaps, ownersWithoutUniqueBankOnBothSides: coverage,
      maintainedOverclocksUnobservedInOld: identities.filter(row => !linkedOld.has(row.overclockId))
        .map(row => ({ overclockId: row.overclockId, objectPath: row.objectPath }))
    },
    overclocks: rootReports.filter(row => row.status !== 'no-observed-change'),
    affectedPairs,
    newPairCandidates
  };
}
