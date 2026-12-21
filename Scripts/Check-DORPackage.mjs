import fs from 'node:fs';
import path from 'node:path';
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
const [pak,directory,build]=process.argv.slice(2);
const text=p=>fs.readFileSync(p,'utf8').replace(/^\uFEFF/,'');
const hash=p=>crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const list=text(path.join(directory,'pak-list.log')),verify=text(path.join(directory,'pak-verify.log'));
const members=[...list.matchAll(/Display: "([^"]+)" offset: (\d+), size: (\d+) bytes, sha1: ([A-Fa-f0-9]+), compression: ([^.]+)\./g)].map(m=>m[1]);
const sources=text(path.join(directory,'pak-response.txt')).trim().split(/\r?\n/).map(line=>{
  const m=/^"([^"]+)" "\.\.\/\.\.\/\.\.\/FSD\/([^"]+)"$/.exec(line);assert.ok(m,line);
  return {source:m[1],member:m[2]};
});
assert.ok(list.includes('Mount point ../../../FSD/'));
assert.equal(new Set(members).size,members.length);
assert.deepEqual([...members].sort(),sources.map(x=>x.member).sort(),'PAK member list');
assert.ok(members.every(m=>m==='AssetRegistry.bin'||m.startsWith('Content/DualOverclockReward/')));
for(const entry of ['AssetRegistry.bin','Content/DualOverclockReward/InitCave.uasset','Content/DualOverclockReward/InitSpacerig.uasset','Content/DualOverclockReward/Blueprints/BP_DOR_Master.uasset','Content/DualOverclockReward/Blueprints/BP_DOR_SaveSafety.uasset'])assert.ok(members.includes(entry),'Required entry: '+entry);
assert.ok(verify.includes('healthy, '+members.length+' files checked'),'UnrealPak verify');
// Only the current build literal, not every serialized asset or extracted byte.
assert.ok(sources.filter(x=>/^Content\/DualOverclockReward\/Blueprints\/BP_DOR_Master\.(uasset|uexp)$/.test(x.member)).some(x=>{
  const bytes=fs.readFileSync(x.source);return bytes.includes(Buffer.from(build,'utf8'))||bytes.includes(Buffer.from(build,'utf16le'));
}),'Cooked master is missing the current build identity');
const result={schema:'dor.package-validation.v1',passed:true,build,path:pak,bytes:fs.statSync(pak).size,sha256:hash(pak),exactMembers:members.length,scope:'UnrealPak create/verify/list, required entries, current cooked build identity and final hash; no gameplay claim'};
fs.writeFileSync(path.join(directory,'package-validation.json'),JSON.stringify(result,null,2)+'\n');console.log(JSON.stringify(result,null,2));
