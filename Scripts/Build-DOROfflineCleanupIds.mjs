import fs from 'node:fs';
import { fileURLToPath } from 'node:url';

const read = path => JSON.parse(fs.readFileSync(new URL('../' + path, import.meta.url), 'utf8'));
const output = fileURLToPath(new URL('../Tools/OfflineSaveCleanup/identities.txt', import.meta.url));
// The v1.1 tool covers the identities verified before the Season 7 expansion.
// A later tool must extend this range only with its own save-format and cooked evidence.
const v11MaxCode = 456;
const admitted = read('Authoring/admission.json').pairs.filter(row => row.runtimeCode <= v11MaxCode);
const registration = read('Analysis/config/build-readback-expectations.json').registrationRows.filter(row =>
  row.testIndex <= v11MaxCode);
const native = new Set(read('Authoring/native-compatibility.json').roots.map(row =>
  row.nativeGuid.replace(/[^\da-f]/gi, '').toUpperCase()));

const crcTable = Array.from({ length: 256 }, (_, value) => {
  for (let bit = 0; bit < 8; bit++) value = (value >>> 1) ^ (value & 1 ? 0xedb88320 : 0);
  return value >>> 0;
});

function ueStringCrc(value) {
  let crc = 0xffffffff;
  for (const character of value) {
    let word = character.charCodeAt(0);
    for (let byte = 0; byte < 4; byte++, word >>>= 8) {
      crc = (crc >>> 8) ^ crcTable[(crc ^ word) & 255];
    }
  }
  return ((~crc) >>> 0).toString(16).padStart(8, '0').toUpperCase();
}

function rootGuid(pairId) {
  return pairId.toUpperCase() + ueStringCrc(pairId + '|DOR|A') + ueStringCrc(pairId + '|DOR|B');
}

const legacy = [
  [277, 'C13A775E9AF6BE89534348454D413237'],
  [359, '8D77DBB8F0914479534348454D413539'],
  [385, 'CBDB1B90F7DA184B534348454D413335'],
  [388, 'A2EDC4FA1D61B86F534348454D413338'],
  [435, '79C731E7DD86051C534348454D413435'],
  [438, 'CF63212230811CEB534348454D413338'],
  [444, 'DB0DC6F2B8B4F8ED534348454D413434'],
];

// DOR_LoadOwnedIds and the retained shipped readback establish this legacy identity.
const legacy300 = {
  testIndex: 300,
  pairId: 'd64b7266c5d8d016',
  rootGuid: rootGuid('d64b7266c5d8d016'),
  schematicGuid: 'D64B7266C5D8D016534348454D413030',
};

// Add independently verified exact overlaps here, even if the matching native asset is a schematic.
const additionalProtected = [];
for (const guid of additionalProtected) native.add(guid);

const rows = new Map(registration.map(row => [row.testIndex, row]));
const active = admitted.filter(pair => pair.admitted);
const restored = rows.get(legacy300.testIndex);
const legacy300Matches = restored
  ? ['pairId', 'rootGuid', 'schematicGuid'].every(key => restored[key] === legacy300[key])
  : admitted.some(pair => !pair.admitted && pair.runtimeCode === legacy300.testIndex &&
      pair.pairId === legacy300.pairId);
if (rows.size !== registration.length || rows.size !== active.length ||
    active.some(pair => rows.get(pair.runtimeCode)?.pairId !== pair.pairId) ||
    legacy.some(([code, id]) => rows.get(code)?.schematicGuid !== id) ||
    !legacy300Matches) {
  throw new Error('Registration, admission or retained legacy IDs differ. Review before publishing.');
}

const seen = new Set();
const lines = [
  '# Second Overclock offline save cleanup identity list v1',
  '# Generated from maintained registration readback and proven legacy identities.',
  '# kind code UE-FGuid (32 hex digits); protected rows require refusal if encountered.',
];
const owned = restored ? registration : [...registration, legacy300];
for (const row of owned.sort((a, b) => a.testIndex - b.testIndex)) {
  if (row.rootGuid !== rootGuid(row.pairId)) throw new Error('Root GUID mismatch at ' + row.testIndex);
  for (const [kind, guid] of [['root', row.rootGuid], ['schematic', row.schematicGuid]]) {
    if (!/^[0-9A-F]{32}$/.test(guid) || seen.has(guid)) throw new Error('Invalid or duplicate GUID ' + guid);
    seen.add(guid);
    lines.push(`${native.has(guid) ? 'protected' : kind} ${row.testIndex} ${guid}`);
  }
}
const generated = lines.join('\n') + '\n';
if (process.argv[2] === '--check') {
  if (fs.readFileSync(output, 'utf8').replace(/\r\n/g, '\n') !== generated) {
    throw new Error('Offline cleanup identity list is stale. Review and run without --check.');
  }
} else if (process.argv.length === 2) {
  fs.mkdirSync(new URL('../Tools/OfflineSaveCleanup/', import.meta.url), { recursive: true });
  fs.writeFileSync(output, generated);
} else {
  throw new Error('Usage: node Scripts/Build-DOROfflineCleanupIds.mjs [--check]');
}
