import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const tool = fileURLToPath(new URL('../../../Tools/OfflineSaveCleanup/', import.meta.url));
const launcher = 'Clean-SecondOverclockSave.ps1';
const powershell = path.join(process.env.SystemRoot ?? 'C:/Windows',
  'System32', 'WindowsPowerShell', 'v1.0', 'powershell.exe');
const skip = process.platform !== 'win32' || !fs.existsSync(powershell);
const asBuffer = (...items) => Buffer.concat(items);
const int = number => {
  const bytes = Buffer.alloc(4);
  bytes.writeInt32LE(number);
  return bytes;
};
const str = value => asBuffer(int(value.length + 1), Buffer.from(value + '\0', 'ascii'));
const wide = value => asBuffer(int(-value.length - 1), Buffer.from(value + '\0', 'utf16le'));
const guid = id => asBuffer(...id.match(/.{8}/g).map(word => {
  const bytes = Buffer.alloc(4);
  bytes.writeUInt32LE(parseInt(word, 16));
  return bytes;
}));
const dorRootHex = '8798251D6822B0389343D87E81F67790';
const dorSchematicHex = 'D64B7266C5D8D016534348454D413030';
const dorRoot = guid(dorRootHex);
const dorSchematic = guid(dorSchematicHex);
const native = guid('3D3BE03547F25513D022FBB7151ACC24');
const zero = Buffer.alloc(16);
const tag = (name, type, payload, ...extra) => asBuffer(str(name), str(type),
  int(payload.length), int(0), ...extra, Buffer.of(0), payload);
const obj = (...fields) => asBuffer(...fields, str('None'));
const struct = (name, type, data) => tag(name, 'StructProperty', data, str(type), zero);
const array = (name, type, ...values) => tag(name, 'ArrayProperty',
  asBuffer(int(values.length), struct(name, type, asBuffer(...values))), str('StructProperty'));
const selectionMap = (...values) => tag('Loadout', 'MapProperty',
  asBuffer(int(0), int(values.length), ...values.map(value => asBuffer(native, value))),
  str('StructProperty'), str('StructProperty'));

function makeSave(dirty, extra = Buffer.alloc(0), { changelist = 158958, playerClass = '/Script/FSD.FSDSaveGame' } = {}) {
  const pending = dirty ? dorSchematic : zero;
  const owned = dirty ? [dorSchematic, native] : [native];
  const forged = dirty ? [dorSchematic] : [];
  const overclock = dirty ? dorRoot : zero;
  const purchased = dirty ? [native, dorRoot, native] : [native, native];
  const selection = obj(
    struct('EquippedOverclock', 'Guid', overclock),
    array('EquippedUpgrades', 'Guid', ...purchased),
    array('PermanentUpgrades', 'Guid', ...(dirty ? [dorRoot] : [])),
    struct('EquippedSkinColor', 'Guid', native),
  );
  const loadout = obj(selectionMap(selection));
  const character = obj(tag('XP', 'IntProperty', int(10203)),
    array('ItemUpgradeLoadouts', 'UpgradeLoadout', loadout),
    struct('RandomItemUpgradeLoadouts', 'UpgradeLoadout', loadout));
  return asBuffer(
    Buffer.from('GVAS'), int(2), int(522), Buffer.of(4, 0, 27, 0, 2, 0),
    int(changelist), str('main'), int(3), int(0), str(playerClass),
    obj(
      tag('VersionNumber', 'IntProperty', int(2)),
      struct('SchematicSave', 'SchematicSave', obj(
        struct('PendingReward', 'Guid', pending),
        array('OwnedSchematics', 'Guid', ...owned),
        array('ForgedSchematics', 'Guid', ...forged),
      )),
      array('CharacterSaves', 'CharacterSave', character),
      array('ItemUpgradeLoadouts', 'UpgradeLoadout', loadout),
      array('PurchasedItemUpgrades', 'Guid', ...purchased),
      tag('Credits', 'IntProperty', int(712032)),
      struct('Resources', 'ResourcesSave', obj(struct('NativeId', 'Guid', native))),
      tag('Name', 'StrProperty', wide('离线存档')),
      extra,
    ),
    int(0),
  );
}

function temp(t) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'second-overclock-cleanup-test-'));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  return directory;
}

function run(input, output, folder = tool) {
  const argumentsForOutput = output ? ['-Apply', '-OutputPath', output] : [];
  const result = spawnSync(powershell,
    ['-NoLogo', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(folder, launcher),
      '-InputPath', input, ...argumentsForOutput],
    { encoding: 'utf8', timeout: 30_000 });
  if (result.error) throw result.error;
  return { status: result.status, text: result.stdout + result.stderr };
}

test('offline preview and apply preserve unrelated save bytes and clear every supported reference', { skip }, t => {
  const folder = temp(t);
  const input = path.join(folder, '存档副本.sav');
  const output = path.join(folder, '清理副本.sav');
  const dirty = makeSave(true);
  fs.writeFileSync(input, dirty);
  const preview = run(input);
  assert.equal(preview.status, 0, preview.text);
  assert.match(preview.text, /Total references to remove or clear: 13/);
  assert.deepEqual(fs.readdirSync(folder), ['存档副本.sav']);
  const apply = run(input, output);
  assert.equal(apply.status, 0, apply.text);
  assert.deepEqual(fs.readFileSync(output), makeSave(false));
  assert.deepEqual(fs.readFileSync(input), dirty);
  assert.match(run(output).text, /No supported Second Overclock references found/);
  assert.match(run(input, output).text, /output already exists/);
  assert.deepEqual(fs.readFileSync(output), makeSave(false));
});

test('offline cleanup does not produce partial recovery for unknown placement, native overlap or unsupported formats', { skip }, t => {
  const folder = temp(t);
  const input = path.join(folder, 'input.sav');
  const output = path.join(folder, 'output.sav');
  const foreignId = tag('UnrecognizedData', 'StrProperty', dorRoot);
  const unsupported = [
    [makeSave(true, foreignId), /outside a supported field/],
    [makeSave(true).subarray(0, -10), /Truncated Unreal save data|Unsupported save trailer/],
    [makeSave(true, Buffer.alloc(0), { changelist: 160000 }), /Unverified game changelist/],
    [makeSave(true, Buffer.alloc(0), { playerClass: '/Game/Mods/Journal_C' }), /player save/],
  ];
  for (const [bytes, reason] of unsupported) {
    fs.writeFileSync(input, bytes);
    const refusal = run(input, output);
    assert.equal(refusal.status, 1, refusal.text);
    assert.match(refusal.text, reason);
    assert.deepEqual(fs.readFileSync(input), bytes);
    assert.equal(fs.existsSync(output), false);
  }
  for (const name of [launcher, 'SaveCleanup.cs']) fs.copyFileSync(path.join(tool, name), path.join(folder, name));
  const catalog = fs.readFileSync(path.join(tool, 'identities.txt'), 'utf8');
  const protectedCatalog = catalog.replace('root 1 ' + dorRootHex, 'protected 1 ' + dorRootHex);
  assert.notEqual(protectedCatalog, catalog);
  fs.writeFileSync(path.join(folder, 'identities.txt'), protectedCatalog);
  const dirty = makeSave(true);
  fs.writeFileSync(input, dirty);
  const overlap = run(input, output, folder);
  assert.equal(overlap.status, 1, overlap.text);
  assert.match(overlap.text, /Ambiguous native\/mod GUID/);
  assert.deepEqual(fs.readFileSync(input), dirty);
  assert.equal(fs.existsSync(output), false);
});

test('Steam discovery previews the newest local slot and writes a dated copy only on confirmation', { skip }, t => {
  const folder = temp(t);
  const steamRoot = path.join(folder, 'Steam');
  const secondLibrary = path.join(folder, '独立 [Steam] Library');
  const legacyLibrary = path.join(folder, 'Legacy Steam Library');
  const localAppData = path.join(folder, 'Local');
  const recovery = path.join(localAppData, 'SecondOverclock-Recovery');
  fs.mkdirSync(localAppData);
  fs.mkdirSync(path.join(steamRoot, 'steamapps'), { recursive: true });
  fs.writeFileSync(path.join(steamRoot, 'steamapps', 'libraryfolders.vdf'), `
    "libraryfolders"
    {
      "0" { "path" ${JSON.stringify(steamRoot)} "apps" { "548430" "42" } }
      "1" { "path" ${JSON.stringify(secondLibrary)} "apps" { "548430" "42" } }
      "2" ${JSON.stringify(legacyLibrary)}
    }
  `);
  function saveDirectory(library, installName) {
    const steamapps = path.join(library, 'steamapps');
    const saves = path.join(steamapps, 'common', installName, 'FSD', 'Saved', 'SaveGames');
    fs.mkdirSync(saves, { recursive: true });
    fs.writeFileSync(path.join(steamapps, 'appmanifest_548430.acf'),
      `"AppState" { "appid" "548430" "installdir" "${installName}" }`);
    return saves;
  }
  const first = saveDirectory(secondLibrary, 'DRG Custom');
  const second = saveDirectory(legacyLibrary, 'DRG Older');
  const newestName = '11111111111111111_Player_Slot_sandbox.sav';
  const mainName = '22222222222222222_Player.sav';
  const nested = path.join(first, 'Mods');
  const cloud = path.join(steamRoot, 'userdata', '548430', 'remote');
  fs.mkdirSync(nested);
  fs.mkdirSync(cloud, { recursive: true });
  const ignored = [
    path.join(first, '11111111111111111_Player_Slot_sandbox_ExternalBackup_1.sav'),
    path.join(first, '11111111111111111_Backup_1.sav'),
    path.join(nested, '33333333333333333_Player.sav'),
    path.join(cloud, '44444444444444444_Player.sav'),
  ];
  const newest = path.join(first, newestName);
  const main = path.join(second, mainName);
  const dirty = makeSave(true);
  for (const [file, day] of [[newest, 2], [main, 1], ...ignored.map(file => [file, 3])]) {
    fs.writeFileSync(file, dirty);
    const time = new Date(Date.UTC(2026, 10, day));
    fs.utimesSync(file, time, time);
  }
  for (const name of [launcher, 'SaveCleanup.cs', 'identities.txt']) fs.copyFileSync(path.join(tool, name), path.join(folder, name));
  const discovery = 'Find-SteamPlayerSaves.ps1';
  const functions = fs.readFileSync(path.join(tool, discovery), 'utf8');
  fs.writeFileSync(path.join(folder, discovery), functions + '\nfunction Get-SteamRoots { $env:DOR_TEST_STEAM }\n');
  function interact(lines, steam = steamRoot) {
    const result = spawnSync(powershell, ['-NoLogo', '-NoProfile', '-ExecutionPolicy', 'Bypass',
      '-File', path.join(folder, launcher), '-Interactive'], {
      env: { ...process.env, LOCALAPPDATA: localAppData, DOR_TEST_STEAM: steam },
      input: lines.join('\r\n') + '\r\n', encoding: 'utf8', timeout: 30_000,
    });
    if (result.error) throw result.error;
    assert.equal(result.status, 0, result.stdout + result.stderr);
    return result.stdout;
  }
  const preview = interact(['', '']);
  assert.match(preview, /\[1\].+11111111111111111_Player_Slot_sandbox\.sav/);
  assert.match(preview, /\[2\].+22222222222222222_Player\.sav/);
  assert.match(preview, /Previewing .+11111111111111111_Player_Slot_sandbox\.sav/);
  assert.match(preview, /Preview finished\. No file written/);
  assert.doesNotMatch(preview, /ExternalBackup|_Backup|33333333333333333|44444444444444444/);
  assert.equal(fs.existsSync(recovery), false);

  const written = interact(['2', 'WRITE']);
  assert.match(written, /Previewing .+22222222222222222_Player\.sav/);
  assert.match(written, /Cleaned copy written and verified/);
  const outputs = fs.readdirSync(recovery);
  assert.equal(outputs.length, 1);
  assert.match(outputs[0], /^22222222222222222_Player\.second-overclock-cleaned-\d{8}-\d{6}-\d{3}\.sav$/);
  assert.deepEqual(fs.readFileSync(path.join(recovery, outputs[0])), makeSave(false));
  assert.deepEqual(fs.readFileSync(newest), dirty);
  assert.deepEqual(fs.readFileSync(main), dirty);

  // A missing Steam registry location/library file leaves manual selection available.
  const manual = path.join(folder, 'manual.sav');
  const custom = path.join(folder, 'custom.sav');
  fs.writeFileSync(manual, dirty);
  const customWrite = interact([manual, 'WRITE AS', custom], path.join(folder, 'Missing Steam'));
  assert.match(customWrite, /No Steam player saves found/);
  assert.match(customWrite, /Cleaned copy written and verified/);
  assert.deepEqual(fs.readFileSync(custom), makeSave(false));
});
