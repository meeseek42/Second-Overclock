import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import {prepareCachedNativeInputs,registerNativeSource} from '../../src/authoring/cached-native-inputs.mjs';
import {fileHash, hash, json, writeJson} from '../../src/authoring/prepared-inputs.mjs';

// Node stands in for both tools. Only this test-created script is ever passed
// as the disposable fixture PAK, and the fixture has no real game assets.
function fixture(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(),'dor-cache-'));
  t.after(()=>fs.rmSync(root,{recursive:true,force:true}));
  const local = name => path.join(root,name);
  const put = (name,data) => {
    fs.mkdirSync(path.dirname(local(name)),{recursive:true});
    fs.writeFileSync(local(name),data);
    return local(name);
  };
  for (const name of ['parse/parse-assets','authoring/prepare-native-inputs','authoring/prepared-inputs','authoring/native-semantics'])
    put('Analysis/src/'+name+'.mjs','fixture');
  for (const name of ['Program.cs','UAssetInspector.csproj']) put('Analysis/tools/UAssetInspector/'+name,'fixture');
  const inspector = put('inspector.cjs',String.raw`
    const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
    const [list,dir]=process.argv.slice(2);
    const results=fs.readFileSync(list,'utf8').trim().split('\n').map(input=>{
      fs.appendFileSync(path.join(__dirname,'inspected.txt'),path.basename(input)+'\n');
      const output=path.join(dir,crypto.createHash('sha256').update(input).digest('hex').slice(0,20)+'.json');
      fs.copyFileSync(input,output);
      return {input,output,success:true};
    });
    fs.writeFileSync(path.join(dir,'batch-result.json'),JSON.stringify({
      schema:'dual-overclock-reward.uasset-batch-result.v1',engine:'UE4.27',mappings:null,results
    }));
  `);
  const native = JSON.stringify({Imports:[{ObjectName:'/Script/Test.Type'},{ClassName:'Package',ObjectName:'/Game/Extra'}],
    Exports:[{ClassIndex:-1,ObjectName:'Root',Data:[{Name:'Amount',Value:3}]}]});
  const pak = put('fixture.pak',`
    const fs=require('node:fs'),path=require('node:path');
    if(process.argv[2]!=='-Extract'||path.basename(process.argv[1])!=='source.pak') process.exit(1);
    const folder=path.join(process.argv[3],'FSD/Content');
    fs.mkdirSync(folder,{recursive:true});
    fs.writeFileSync(path.join(folder,'Root.uasset'),${JSON.stringify(native)});
    fs.writeFileSync(path.join(folder,'Root.uexp'),'root');
    fs.writeFileSync(path.join(folder,'Extra.uasset'),'{}');
    fs.writeFileSync(path.join(folder,'Extra.uexp'),'extra');
    fs.writeFileSync(path.join(folder,'Other.uasset'),'{}');
  `);
  const mirror={};
  for (const kind of ['Weapon','Bank','ItemId']) {
    mirror['source'+kind+'Package']='/Game/Root';
    mirror['source'+kind+'UassetSha256']=hash(native);
    mirror['source'+kind+'UexpSha256']=hash('root');
  }
  writeJson(local('Analysis/config/weapon-mirrors.vertical.json'),{weapons:[mirror]});
  for (const name of ['gf01-pairs','overclock-identities','runtime-base','recipes/gf02','recipes/gf03','recipes/gf04','recipes/remaining'])
    writeJson(local('Authoring/'+name+'.json'),[]);
  writeJson(local('Authoring/native-dependencies.json'),{selectors:[],ownership:[]});
  const profile = local('Authoring/native-compatibility.json');
  writeJson(profile,{profileId:'fixture',source:{},knownPackages:[],roots:[],carrierSources:[],carriers:[],
    inputs:[{sourceObjectPath:'/Game/Root.Root',classPath:'/Script/Test.Type',fields:{Amount:3},fieldStates:{}}]});
  const cacheDirectory = local('cache');
  const defaults = {publicRoot:root,cacheDirectory,pak,shippingExe:put('shipping','fixture'),inspector,
    unrealPak:process.execPath,dotnet:process.execPath};
  const run = (batch,options={}) => prepareCachedNativeInputs({...defaults,outputDirectory:local(batch),...options});
  return {local,run,profile,pak,inspector};
}

test('cold and revised preparations reuse the verified closure and inspect only changed members', async t=>{
  const {local,run,profile,pak,inspector}=fixture(t);
  const first=await run('first');
  assert.equal(first.packages,2);
  assert.deepEqual(first.inspection,{hits:0,misses:2});
  assert.deepEqual(fs.readdirSync(local('first')).sort(),['Content','dependency-inventory.json','native-facts.json','source-receipt.json']);
  const old=local('old.json');
  fs.copyFileSync(profile,old);
  const revised=json(profile);
  revised.profileId='revised';
  writeJson(profile,revised);
  const next=await run('next',{unrealPak:local('must-not-run')});
  assert.equal(next.sourceReceipt,first.receiptFile);
  assert.deepEqual(next.inspection,{hits:2,misses:0});
  assert.equal(json(local('next/native-facts.json')).profileSha256,fileHash(profile));
  assert.equal(fs.readFileSync(local('inspected.txt'),'utf8'),'Root.uasset\nExtra.uasset\n');
  revised.inputs[0].fields.Amount=4;
  writeJson(profile,revised);
  await assert.rejects(run('wrong'),/Consumed source mismatch/);
  assert.deepEqual(fs.readdirSync(local('wrong')),[]);
  fs.copyFileSync(old,profile);
  const research=await run('research',{reuseReceipt:first.receiptFile,reuseProfile:old,keepInspection:true});
  assert.ok(fs.existsSync(local('research/inspection/0/batch-result.json')));
  assert.equal(fileHash(research.receiptFile),fileHash(first.receiptFile));
  fs.appendFileSync(inspector,'\n// revised inspector');
  assert.deepEqual((await run('tool')).inspection,{hits:0,misses:2});
  fs.writeFileSync(pak,fs.readFileSync(pak,'utf8').replace("'extra'","'changed'"));
  const changed=await run('new-source');
  assert.equal(changed.sourceReceipt,null);
  assert.deepEqual(changed.inspection,{hits:1,misses:1});
  writeJson(local('Authoring/recipes/gf02.json'),['/Game/Other']);
  await assert.rejects(run('missing'),/Missing native package/);
  const expanded=await run('expanded',{freshExtraction:true});
  assert.equal(expanded.packages,3);
  assert.deepEqual(expanded.inspection,{hits:2,misses:1});
});

test('a damaged cache or stale receipt cannot produce a completed preparation', async t=>{
  const {local,run}=fixture(t);
  const first=await run('first');
  const cache=local('cache/inspection');
  const [a,b]=fs.readdirSync(cache);
  fs.copyFileSync(path.join(cache,a),path.join(cache,b));
  await assert.rejects(run('crossed'),/Damaged native inspection cache/);
  assert.deepEqual(fs.readdirSync(local('crossed')),[]);
  fs.appendFileSync(local('first/Content/Extra.uexp'),'changed');
  await assert.rejects(run('changed'),/Prepared member changed/);
  fs.appendFileSync(first.receiptFile,' ');
  await assert.rejects(run('stale'),/Stale native cache anchor/);
  await assert.rejects(run('first'),/output must be empty/);
  assert.ok(fs.existsSync(first.receiptFile));
});

test('registration uses only a verified receipt and the exact profile, never loose research files', async t=>{
  const {local,run,profile}=fixture(t);
  const seed=await run('seed');
  const capture=await run('research',{reuseReceipt:seed.receiptFile,keepInspection:true});
  const manifest=json(local('research/inspection/0/batch-result.json'));
  fs.writeFileSync(manifest.results[0].output,'{}');
  const cacheDirectory=local('registered');
  const options={publicRoot:local('.'),cacheDirectory,reuseReceipt:capture.receiptFile};
  registerNativeSource(options);
  assert.equal(fs.readdirSync(cacheDirectory).length,2);
  const first=await run('first',{cacheDirectory,unrealPak:local('never-run')});
  assert.equal(first.sourceReceipt,capture.receiptFile);
  assert.deepEqual(first.inspection,{hits:0,misses:2});
  assert.equal(fileHash(first.receiptFile),fileHash(seed.receiptFile));
  assert.deepEqual((await run('second',{cacheDirectory})).inspection,{hits:2,misses:0});
  fs.appendFileSync(profile,' ');
  assert.throws(()=>registerNativeSource(options),/Native profile changed/);
});
