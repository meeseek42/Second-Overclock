import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {prepareCachedNativeInputs,registerNativeSource} from '../Analysis/src/authoring/cached-native-inputs.mjs';
const args=process.argv.slice(2),options={publicRoot:path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..')};
const keys={'--pak':'pak','--shipping-exe':'shippingExe','--unreal-pak':'unrealPak','--dotnet':'dotnet','--inspector':'inspector','--output':'outputDirectory','--reuse-receipt':'reuseReceipt','--reuse-profile':'reuseProfile'};
keys['--cache-directory']='cacheDirectory';
for(let i=0;i<args.length;i++){
  if(args[i]==='--register-source'){options.registerSource=true;continue;}
  if(args[i]==='--fresh-extraction'){options.freshExtraction=true;continue;}
  if(args[i]==='--keep-inspection'){options.keepInspection=true;continue;}
  const key=keys[args[i]];
  if(!key || !args[i+1])throw Error('Unknown/missing option '+args[i]);
  options[key]=path.resolve(args[++i]);
}
if(options.registerSource){
  if(!options.reuseReceipt || Object.keys(options).some(k=>!['publicRoot','registerSource','reuseReceipt','reuseProfile','cacheDirectory'].includes(k)))
    throw Error('Usage: --register-source --reuse-receipt <receipt> [--reuse-profile <profile>] [--cache-directory <path>]');
  console.log(JSON.stringify(registerNativeSource(options),null,2));
}else{
  for(const k of ['pak','shippingExe','unrealPak','dotnet','inspector','outputDirectory'])if(!options[k])throw Error('Required option missing: '+k);
  console.log(JSON.stringify(await prepareCachedNativeInputs(options),null,2));
}
