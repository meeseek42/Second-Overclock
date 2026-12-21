import {loadPublicFamily} from '../authoring/prepared-inputs.mjs';
import { resolveInput, resolveEvidence } from "../shared/paths.mjs";
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import assert from 'node:assert/strict';
import {projectDir} from '../shared/paths.mjs';
import {emitterLeaf} from './gf04-contract.mjs';
import {placeNumericOccurrences, validateNativeSelection} from './native-numeric-policy.mjs';

export const remainingContractPath=path.join(projectDir,'Analysis/data/manual/remaining-recipes.json');
export const remainingResolvedInputsPath=path.join(projectDir,'Analysis/data/manual/remaining-resolved-native-inputs.json');
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
export function loadRemainingInputs(preparedReceipt=null){
  if(preparedReceipt){const result=loadPublicFamily(preparedReceipt,"remaining",projectDir);assert.equal(result.contract.schema,"dor.remaining.batch-recipes.v1");assert.equal(result.evidence.schema,"dor.remaining.resolved-native-inputs.v1");return result;}
  const bytes=fs.readFileSync(resolveInput(remainingContractPath)),contract=JSON.parse(bytes);
  const evidenceBytes=fs.readFileSync(resolveInput(remainingResolvedInputsPath)),evidence=JSON.parse(evidenceBytes);
  assert.equal(contract.schema,'dor.remaining.batch-recipes.v1');
  assert.equal(evidence.schema,'dor.remaining.resolved-native-inputs.v1');
  assert.equal(evidence.contractSha256,hash(bytes));
  assert.ok(contract.releaseScope && contract.releaseScope.label==='本批新增');
  assert.equal(contract.releaseScope.pairIds.length,contract.releaseScope.codes.length);
  const releaseRows=new Map(contract.recipes.map(r=>[r.pairId,r]));
  contract.releaseScope.pairIds.forEach((pairId,index)=>assert.equal(releaseRows.get(pairId)?.testIndex,contract.releaseScope.codes[index]));
  for(const ref of [...contract.authority.sources,...evidence.inputs.flatMap(i=>[i.exportEvidence,i.packageEvidence,i.payloadEvidence]),...evidence.roots.flatMap(i=>[i.exportEvidence,i.packageEvidence,i.payloadEvidence])])
    assert.equal(hash(fs.readFileSync(resolveEvidence(path.resolve(projectDir,ref.path)))),ref.sha256,ref.path);
  return {contract,evidence,contractSha256:hash(bytes),evidenceSha256:hash(evidenceBytes)};
}

export function overlayRemainingRecipes(pairs,contract,evidence){
  const byId=new Map(contract.recipes.map(r=>[r.pairId,r]));
  assert.equal(byId.size,contract.recipes.length);
  assert.ok(contract.recipes.length > 0);
  assert.ok(contract.recipes.every(row=>row.testIndex!==300 ||
    (row.pairId==='d64b7266c5d8d016' && row.spinningDeathMotion?.mode==='steering')));
  const inputs=new Map(evidence.inputs.map(i=>[i.sourceObjectPath,i]));
  const stockSourceEdits=new Map((evidence.stockSourceEdits??[]).map(i=>[i.sourceObjectPath,i]));
  const roots=new Map(evidence.roots.map(i=>[i.sourceObjectPath,i]));
  let matched=0;
  const result=pairs.map(row=>{
    const recipe=byId.get(row.pairId);if(!recipe)return row;++matched;
    for(const key of ['testIndex','classKey','slot','weaponFolder','weaponIdObjectPath','pairUpgradeObjectPath','overclockAId','overclockBId'])assert.equal(row[key],recipe[key],key);
    assert.deepEqual(row.orderedLeafObjectPaths,recipe.catalogOrderedLeafObjectPaths);
    assert.deepEqual(['A','B'].flatMap(s=>roots.get(recipe['overclock'+s+'ObjectPath']).orderedLeaves),recipe.orderedLeafObjectPaths);
    for(const op of recipe.operations){
      validateNativeSelection(op);
      assert.ok(op.executionGate.productionEmissionAllowed);
      for(const source of op.sourceOccurrences){
        const input=inputs.get(source.sourceObjectPath);
        assert.equal(input.classPath,op.sourceClassPath??source.sourceClassPath,source.sourceObjectPath+' source class');
        assert.equal(recipe.orderedLeafObjectPaths[source.index],source.sourceObjectPath);
        for(const fact of Object.values(source))if(fact&&typeof fact==='object'&&fact.field)assert.deepEqual(input.fields[fact.field],fact.value);
      }
    }
    for (const edit of recipe.sourceEdits ?? []) {
      const input=inputs.get(edit.sourceObjectPath)??stockSourceEdits.get(edit.sourceObjectPath);
      assert.equal(input?.classPath,edit.sourceClassPath);
      for (const fact of Object.values(edit.sourceOccurrences[0])) if(fact&&typeof fact==='object'&&fact.field) assert.deepEqual(input.fields[fact.field],fact.value);
      if (edit.outputObjectPath && edit.outputObjectPath!==recipe.manualFatBoy?.speedLeafObjectPath &&
          edit.outputObjectPath!==recipe.shockwaveFusion?.leafObjectPath)
        assert.ok((recipe.templateLeafClones ?? []).some(c=>c.objectPath===edit.outputObjectPath && c.sourceObjectPath===edit.sourceObjectPath));
    }
    const final=placeNumericOccurrences(recipe.orderedLeafObjectPaths,recipe.operations,recipe.sourceEdits);
    if (recipe.hurricaneMineFusion) {
      const spec = recipe.hurricaneMineFusion;
      const cluster = recipe.pairId === '5500da996ed18da2';
      assert.ok(cluster || recipe.pairId === '61207721031e8a31');
      assert.equal(recipe.formalDisplayNumber, cluster ? 335 : 325);
      assert.equal(recipe.weaponFolder, 'MicroMissileLauncher');
      const projectLeaf = suffix => {
        const name = 'UPG_DOR' + recipe.testIndex + '_' + suffix;
        return '/Game/DualOverclockReward/AdaptedLeaves/MicroMissileLauncher/' + name + '.' + name;
      };
      assert.equal(spec.leafObjectPath, projectLeaf('MineProjectile'));
      if (cluster) {
        assert.equal(spec.radialLeafObjectPath, projectLeaf('MineMotherRadial'));
        assert.equal(spec.directLeafObjectPath, projectLeaf('MineMotherDirect'));
        final.push(spec.radialLeafObjectPath, spec.directLeafObjectPath);
      }
      final.push(spec.leafObjectPath);
    }
    if (recipe.thermalArrowFusion || recipe.plasmaClusterFusion) {
      const thermal = Boolean(recipe.thermalArrowFusion);
      const spec = recipe.thermalArrowFusion ?? recipe.plasmaClusterFusion;
      assert.equal(recipe.testIndex,thermal ? 603 : 604);
      assert.equal(recipe.formalDisplayNumber,thermal ? 137 : 336);
      assert.equal(recipe.pairId,thermal ? '71b1dd3faca3d85f' : 'bcb0ac9904f94af0');
      assert.equal(recipe.weaponFolder,thermal ? 'Crossbow' : 'MicroMissileLauncher');
      const leaf = suffix => {
        const name='UPG_DOR'+recipe.testIndex+'_'+suffix;
        return '/Game/DualOverclockReward/AdaptedLeaves/'+recipe.weaponFolder+'/'+name+'.'+name;
      };
      assert.deepEqual(recipe.operations,[]);
      if (thermal) {
        assert.deepEqual(final,[]);
        assert.equal(spec.leafObjectPath,leaf('ThermalArrow'));
        assert.equal(spec.installLeafObjectPath,leaf('ThermalStuck'));
        final.push(spec.leafObjectPath,spec.installLeafObjectPath);
      } else {
        assert.deepEqual(final.map(path=>path.split('.').at(-1)),[
          'Bonus_ClusterEnabled_MML','Penalty_ClipSize_50p_MML','Penalty_MaxAmmo_-108_MML',
          'Penalty_MaxAmmo_50p_MML','Penalty_velocity_50P_MML','Penalty_MaxVelocity_50P_MML',
          'Penalty_RateOfFire_Cluster_MML','Bonus_AreaDamage_2x_MML','Bonus_DirectDamage_2x_MML',
        ]);
        assert.deepEqual(spec.plasmaLeaves.map(item=>item.sourceObjectPath),recipe.orderedLeafObjectPaths.slice(10,15));
        assert.deepEqual(spec.plasmaLeaves.map(item=>item.amount),[0.5,0.5,Math.fround(1.3),0.75,0.5]);
        for (const item of spec.plasmaLeaves) {
          assert.equal(item.leafObjectPath,leaf('Mother_'+item.sourceObjectPath.split('.').at(-1)));
          final.push(item.leafObjectPath);
        }
        assert.equal(spec.leafObjectPath,leaf('PlasmaCluster'));
        final.push(spec.leafObjectPath);
      }
    }
    if (recipe.neuroLassoOnHit) {
      assert.equal(recipe.testIndex,303);
      assert.equal(recipe.pairId,'9148c82f03e3ff31');
      assert.equal(recipe.neuroLassoOnHit.leafObjectPath,
        '/Game/DualOverclockReward/AdaptedLeaves/LockOnRifle/UPG_DOR303_NeuroLasso.UPG_DOR303_NeuroLasso');
      assert.deepEqual(recipe.operations,[]);
      const [edit]=recipe.sourceEdits;
      assert.equal(recipe.sourceEdits.length,1);
      assert.equal(edit.operation,'remove-original-source');
      assert.match(edit.sourceObjectPath,/\.Bonus_PushSTEOnLock_LockOnRifle$/);
      assert.deepEqual(final,recipe.orderedLeafObjectPaths.filter(path=>path!==edit.sourceObjectPath));
      final.push(recipe.neuroLassoOnHit.leafObjectPath);
    }
    if(recipe.spinningDeathMotion){
      const {mode,leafObjectPath}=recipe.spinningDeathMotion;
      assert.ok(['velocity','steering'].includes(mode));
      assert.equal(mode==='steering',recipe.testIndex===300);
      assert.equal(recipe.weaponFolder,'LineCutter');
      const leaf='UPG_DOR'+recipe.testIndex+'_Projectile';
      assert.equal(leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/LineCutter/'+leaf+'.'+leaf);
      final.push(leafObjectPath);
    }
    if(recipe.coilTrailFusion){
      const {mode,leafObjectPath}=recipe.coilTrailFusion;
      assert.ok(['deflection','discharge'].includes(mode));
      const [code,id,first,second,...removed]=mode==='deflection'
        ? [601,'25215db7b8c33e2a','TrickShot_B','Mole','OC_Bonus_Coilgun_TerrainPierceBonus','OC_Bonus_Coilgun_PenetrationDepth']
        : [602,'e936b9ead961ff54','LightningBolt','Hellfire','OC_Bonus_ExplodingTrail_CoilGun'];
      assert.equal(recipe.testIndex,code);
      assert.equal(recipe.pairId,id);
      assert.equal(recipe.weaponFolder,'CoilGun');
      assert.ok(recipe.overclockAObjectPath.endsWith('.OC_Coilgun_'+first));
      assert.ok(recipe.overclockBObjectPath.endsWith('.OC_Coilgun_'+second));
      if (mode==='deflection') assert.deepEqual(recipe.operations,[]);
      else {
        assert.equal(recipe.operations.length,1);
        const duration=recipe.operations[0];
        assert.equal(duration.operation,'emit-native-numeric-leaf');
        assert.equal(duration.identity.target,'ECoilgunUpgrades::EEffectTrailDuration');
        assert.deepEqual(duration.consumedSourceIndices,[1,7]);
        assert.deepEqual(duration.sourceOccurrences.map(s=>[s.index,s.amount.value]),[[1,-3],[7,-2]]);
        assert.equal(duration.isPercentage,false);
      }
      assert.deepEqual(recipe.sourceEdits.map(edit=>[edit.operation,edit.sourceObjectPath.split('.').at(-1)]),
        removed.map(name=>['remove-original-source',name]));
      const leaf='UPG_DOR'+code+'_CoilTrail';
      assert.equal(leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/CoilGun/'+leaf+'.'+leaf);
      final.push(leafObjectPath);
    }
    if(recipe.shockwaveFusion){
      const {mode,leafObjectPath}=recipe.shockwaveFusion;
      const variants={
        stuffed:['DMG_C','Bonus_NumPellets1_SawedOff','Bonus_Damage1_SawedOff'],
        narrow:['Accuracy_B','OC_Penalty_AmmoPercentage_HPR_SawedOff'],
        electric:['ShellShocker_U','Bonus_ElectricField_ShellShocker_SawedOff','Penalty_PelletCount_ShellShocker_SawedOff'],
      };
      assert.ok(Object.hasOwn(variants,mode));
      const [partner,...removed]=variants[mode];
      assert.ok(recipe.overclockAObjectPath.endsWith('.OC_SawedOff_HighPressureRounds_U'));
      assert.ok(recipe.overclockBObjectPath.endsWith('.OC_SawedOff_'+partner));
      assert.deepEqual(recipe.sourceEdits.filter(e=>e.operation==='remove-original-source')
        .map(e=>e.sourceObjectPath.split('.').at(-1)),removed);
      if(mode==='narrow'){
        const last=final.slice(-2).map(p=>p.split('.').at(-1));
        assert.deepEqual(last,['OC_Penalty_AmmoSmall_SawedOff',removed[0]]);
      }
      assert.equal(recipe.weaponFolder,'SawedOffShotgun');
      const leaf='UPG_DOR'+recipe.testIndex+'_Launcher';
      assert.equal(leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/SawedOffShotgun/'+leaf+'.'+leaf);
      const replacements=recipe.sourceEdits.filter(edit=>edit.outputObjectPath===leafObjectPath);
      assert.equal(replacements.length,1);
      assert.equal(replacements[0].operation,'replace-with-generated-source');
      assert.match(replacements[0].sourceObjectPath,/\.OC_Bonus_ProjectileLauncher_SawedOff_HighPressureRounds$/);
    }
    if(recipe.shardShield){
      const {mode,leafObjectPath}=recipe.shardShield;
      const [first,second,...removed] = {
        feedback:['ShieldTransferModule_U','FeedbackLoop'],
        boost:['ShieldTransferModule_U','ReloadActivatesBooster'],
        relay:['ShieldTransferModule_U','ProjectionModule'],
        magma:['ShieldTransferModule_U','VolatileImpact','OC_HPC_Bonus_BulkyBeam'],
        platform:['PrismaticLens_B','ProjectionModule','OC_HPC_PlatformExplodes'],
        prismMagma:['PrismaticLens_B','VolatileImpact'],
        support:['PrismaticLens_B','ShieldTransferModule_U','OC_HPC_Bonus_ArmorHeal_ShieldTransferModule','OC_HPC_Bonus_ShieldModuleField'],
      }[mode];
      assert.equal(recipe.weaponFolder,'HeavyParticleCannon');
      assert.ok(recipe.overclockAObjectPath.endsWith('.OC_HeavyParticleCannon_'+first));
      assert.ok(recipe.overclockBObjectPath.endsWith('.OC_HeavyParticleCannon_'+second));
      const leaf='UPG_DOR'+recipe.testIndex+'_ShieldSupport';
      assert.equal(leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/HeavyParticleCannon/'+leaf+'.'+leaf);
      assert.deepEqual(recipe.sourceEdits.map(edit=>[edit.operation,edit.sourceObjectPath.split('.').at(-1)]),
        removed.map(name=>['remove-original-source',name]));
      if(mode==='prismMagma'){
        assert.equal(recipe.testIndex,521);
        assert.equal(recipe.pairId,'b3e3c6c716722be0');
        assert.equal(recipe.operations.length,1);
        assert.equal(recipe.operations[0].serializedResult,0.25);
        assert.ok(final.some(p=>p.endsWith('.OC_HPC_Bonus_BulkyBeam')));
      }else assert.deepEqual(final,recipe.orderedLeafObjectPaths.filter(p=>!removed.includes(p.split('.').at(-1))));
      final.push(leafObjectPath);
    }
    if(recipe.supercellRadiation){
      assert.equal(recipe.testIndex,578);assert.equal(recipe.pairId,'b0675dd415b1b3dc');
      assert.equal(recipe.supercellRadiation.leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR578_Field.UPG_DOR578_Field');
      final.push(recipe.supercellRadiation.leafObjectPath);
    }
    if(recipe.supercellManual){
      assert.equal(recipe.testIndex,579);assert.equal(recipe.pairId,'22ec7f29311ba788');
      assert.equal(recipe.supercellManual.leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR579_Field.UPG_DOR579_Field');
      final.push(recipe.supercellManual.leafObjectPath);
    }
    if(recipe.supercellHyper){
      assert.equal(recipe.testIndex,580);assert.equal(recipe.pairId,'a55a08db6cfe4043');
      assert.equal(recipe.supercellHyper.leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR580_Projectile.UPG_DOR580_Projectile');
      final.push(recipe.supercellHyper.leafObjectPath);
    }
    if(recipe.manualFatBoy){
      assert.equal(recipe.testIndex,581);assert.equal(recipe.pairId,'4cbf17a6c042e966');
      assert.equal(recipe.manualFatBoy.leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR581_Projectile.UPG_DOR581_Projectile');
      const speed=recipe.sourceEdits.find(edit=>edit.outputObjectPath===recipe.manualFatBoy.speedLeafObjectPath);
      assert.equal(recipe.manualFatBoy.speedLeafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR581_Speed.UPG_DOR581_Speed');
      assert.equal(speed.operation,'replace-with-generated-source');
      assert.equal(speed.sourceIndex,5);
      assert.equal(speed.sourceObjectPath,recipe.orderedLeafObjectPaths[2]);
      assert.equal(speed.sourceOccurrences[0].amount.value,Math.fround(0.7));
      final.push(recipe.manualFatBoy.leafObjectPath);
    }
    if(recipe.manualHyper){
      assert.equal(recipe.testIndex,582);assert.equal(recipe.pairId,'8917692f98ed1aca');
      assert.equal(recipe.manualHyper.leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR582_Projectile.UPG_DOR582_Projectile');
      final.push(recipe.manualHyper.leafObjectPath);
    }
    for(const [contract,index,id] of [['smartClusterRJ',583,'9f2c87b6063179b9'],
      ['smartClusterManual',584,'faf015ad0a9229da'],['smartClusterHyper',585,'981194b39b2cec03'],
      ['smartClusterSupercell',586,'95f8d74f14bf17ae'],['smartClusterFatBoy',587,'8caa1adbc1baf59c']]){
      if(!recipe[contract]) continue;
      assert.equal(recipe.testIndex,index);
      assert.equal(recipe.pairId,id);
      const name='UPG_DOR'+index+'_Projectile';
      assert.equal(recipe[contract].leafObjectPath,'/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/'+name+'.'+name);
      assert.equal(final.some(leaf=>leaf.endsWith('.Bonus_SmartVolley_PGL')),contract!=='smartClusterManual');
      if(contract==='smartClusterManual'){
        assert.ok(recipe.orderedLeafObjectPaths[7].endsWith('.Bonus_ManualDetonationUpgrade_PGL'));
        assert.deepEqual(final,[1,2,8,3,4,5,6,9].map(i=>recipe.orderedLeafObjectPaths[i]));
      }
      if(contract==='smartClusterSupercell'){
        for(const leaf of ['Bonus_SupercellPayload_PGL','Bonus_SupercellPayloadCloud_PGL'])
          assert.equal(final.filter(path=>path.endsWith('.'+leaf)).length,1);
      }
      if(contract==='smartClusterFatBoy'){
        assert.deepEqual(final.map(path=>path.split('.').at(-1)),[
          'Bonus_SmartVolley_PGL','Penalty_AoEDamage_ClusterMunitions_PGL',
          'Penalty_DirectDamage_ClusterMunitions_PGL','Penalty_Radius_ClusterMunitions_PGL1',
          'Penalty_Ammo_ClusterMunitions_PGL','Penalty_ClusterMunitions_ProjectileSpeed_PGL',
          'Penalty_SelfDamage_ClusterMunitions_PGL','Bonus_Radius_100_PGL','Bonus_Damage300Percent_PGL',
          'Penalty_ProjectileSpeed075_PGL','Penalty_Ammo-80p_PGL','Bonus_RadiationArea_PGL',
        ]);
      }
      final.push(recipe[contract].leafObjectPath);
    }
    if(recipe.bulldogRicochet){
      assert.equal(recipe.testIndex,406);assert.equal(recipe.pairId,'0b1ee9ac4b262a5d');
      final.push(recipe.bulldogRicochet.leafObjectPath);
    }
    if(recipe.specialPowderDouble){
      assert.equal(recipe.testIndex,421);assert.equal(recipe.pairId,'43043a5f02b4b525');
      final.push(recipe.specialPowderDouble.leafObjectPath);
    }
    assert.deepEqual(final,recipe.finalLeafObjectPaths);
    const {rowHash,...base}=row;
    return {...base,orderedLeafObjectPaths:recipe.orderedLeafObjectPaths,finalLeafObjectPaths:final,
      mergedSharedLeaves:recipe.operations.filter(op=>op.operation==='emit-native-numeric-leaf').map(op=>emitterLeaf(op,false)),
      adjustedLeaves:recipe.operations.filter(op=>op.operation==='emit-native-flat-adjustment').map(op=>emitterLeaf(op,true)),
      numericStackDecisions:recipe.operations.map(op=>({target:op.identity.target,sourceObjectPaths:op.sourceOccurrences.map(s=>s.sourceObjectPath),mode:op.selection.mode,utility:op.selection.utility,runtimeMerge:op.operation==='emit-native-numeric-leaf',runtimeAdjustment:op.operation==='emit-native-flat-adjustment',formula:op.selection.formula??null})),
      remainingPrepared:true,formalFamilyId:recipe.formalFamilyId,executionGroupId:recipe.executionGroupId,
      ...(recipe.templateLeafClones?.length ? {templateLeafClones:recipe.templateLeafClones} : {}),
      ...(recipe.hurricaneChargedCarrier ? {hurricaneChargedCarrier:recipe.hurricaneChargedCarrier} : {}),
      ...(recipe.hurricaneMineFusion ? {hurricaneMineFusion:recipe.hurricaneMineFusion} : {}),
      ...(recipe.thermalArrowFusion ? {thermalArrowFusion:recipe.thermalArrowFusion} : {}),
      ...(recipe.plasmaClusterFusion ? {plasmaClusterFusion:recipe.plasmaClusterFusion} : {}),
      ...(recipe.bulldogRicochet ? {bulldogRicochet:recipe.bulldogRicochet} : {}),
      ...(recipe.cryoSnowballCarrier ? {cryoSnowballCarrier:recipe.cryoSnowballCarrier} : {}),
      ...(recipe.fullLockAuto ? {fullLockAuto:recipe.fullLockAuto} : {}),
      ...(recipe.specialPowderDouble ? {specialPowderDouble:recipe.specialPowderDouble} : {}),
      ...(recipe.supercellRadiation ? {supercellRadiation:recipe.supercellRadiation} : {}),
      ...(recipe.supercellManual ? {supercellManual:recipe.supercellManual} : {}),
      ...(recipe.supercellHyper ? {supercellHyper:recipe.supercellHyper} : {}),
      ...(recipe.manualFatBoy ? {manualFatBoy:recipe.manualFatBoy} : {}),
      ...(recipe.manualHyper ? {manualHyper:recipe.manualHyper} : {}),
      ...(recipe.smartClusterRJ ? {smartClusterRJ:recipe.smartClusterRJ} : {}),
      ...(recipe.smartClusterManual ? {smartClusterManual:recipe.smartClusterManual} : {}),
      ...(recipe.smartClusterHyper ? {smartClusterHyper:recipe.smartClusterHyper} : {}),
      ...(recipe.smartClusterSupercell ? {smartClusterSupercell:recipe.smartClusterSupercell} : {}),
      ...(recipe.smartClusterFatBoy ? {smartClusterFatBoy:recipe.smartClusterFatBoy} : {}),
      ...(recipe.spinningDeathMotion ? {spinningDeathMotion:recipe.spinningDeathMotion} : {}),
      ...(recipe.coilTrailFusion ? {coilTrailFusion:recipe.coilTrailFusion} : {}),
      ...(recipe.shockwaveFusion ? {shockwaveFusion:recipe.shockwaveFusion} : {}),
      ...(recipe.shardShield ? {shardShield:recipe.shardShield} : {}),
      ...(recipe.neuroLassoOnHit ? {neuroLassoOnHit:recipe.neuroLassoOnHit} : {}),
      ...(recipe.rootElementReferences?.length ? {rootElementReferences:recipe.rootElementReferences} : {}),
      implementationSummaryZh:recipe.implementationSummaryZh,protectionBoundaryZh:recipe.protectionBoundaryZh};
  });
  assert.equal(matched,byId.size);return result;
}

export function appendRemainingCatalogRows(pairs,contract,overclocks,assessments){
  const result=[...pairs], byOc=new Map(overclocks.map(row=>[row.overclockId,row]));
  for(const recipe of contract.recipes.filter(row=>row.appendRuntimeRow).sort((a,b)=>a.testIndex-b.testIndex)){
    const declaration=recipe.appendRuntimeRow;
    assert.ok([452,455].includes(declaration.baselineMaxTestIndex));
    assert.equal(recipe.testIndex,result.length+1);
    assert.ok(!result.some(row=>row.pairId===recipe.pairId));
    const assessment=assessments.assessments.find(row=>row.pairId===recipe.pairId);
    const a=byOc.get(recipe.overclockAId),b=byOc.get(recipe.overclockBId);
    assert.equal(assessment.ocA.overclockId,a.overclockId);assert.equal(assessment.ocB.overclockId,b.overclockId);
    result.push({pairId:recipe.pairId,testIndex:recipe.testIndex,classKey:a.classKey,classNameZh:assessment.className,
      slot:recipe.slot,weaponFolder:recipe.weaponFolder,weaponNameZh:assessment.weaponName,weaponObjectPath:a.weaponObjectPath,weaponIdObjectPath:recipe.weaponIdObjectPath,
      pairUpgradeObjectPath:recipe.pairUpgradeObjectPath,weaponMirrorClassPath:'',weaponMirrorSavegameId:'',weaponMirrorItemIdPath:'',nativeItemIdPath:'',fusionRootPath:recipe.pairUpgradeObjectPath,pairSpecificWeaponClassPath:'',
      overclockAId:a.overclockId,overclockANameZh:a.nameZh,overclockANameEn:a.nameEn,overclockAEffectZh:a.effectZh,overclockAObjectPath:a.objectPath,
      overclockBId:b.overclockId,overclockBNameZh:b.nameZh,overclockBNameEn:b.nameEn,overclockBEffectZh:b.effectZh,overclockBObjectPath:b.objectPath,
      orderedLeafObjectPaths:recipe.catalogOrderedLeafObjectPaths,finalLeafObjectPaths:recipe.catalogOrderedLeafObjectPaths,
      duplicateLeafObjectPaths:[],mergedSharedLeaves:[],adjustedLeaves:[],numericStackDecisions:[],sharedWriteTargets:assessment.collision.sharedWrites??[],
      route:assessment.route,feasibility:assessment.feasibility,implementationComplexity:assessment.scores.implementationComplexity,bridgeHandlerId:'',
      implementationNameZh:assessment.recommendation.nameZh,implementationSummaryZh:assessment.recommendation.funChangeZh,protectionBoundaryZh:assessment.recommendation.protectionBoundaryZh});
  }
  return result;
}
