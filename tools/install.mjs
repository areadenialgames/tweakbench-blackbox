// Put a pack on a connected pedal from the command line (the browser Library does the same job).
//   node tools/install.mjs COMPUTE_CHECKOUT Tweakbench.compute-pack
import {readFileSync} from "node:fs"; import {resolve} from "node:path"; import {pathToFileURL} from "node:url"; import {createRequire} from "node:module";
Object.defineProperty(globalThis,"localStorage",{value:{getItem:()=>"off",setItem(){},removeItem(){}},configurable:true});
const [repo,file]=process.argv.slice(2), web=p=>import(pathToFileURL(resolve(repo,"web",p)).href), sleep=ms=>new Promise(r=>setTimeout(r,ms)), t0=Date.now(), say=(...a)=>console.log(((Date.now()-t0)/1000).toFixed(0).padStart(4)+"s",...a);
const {Updater}=await web("pxota.js"), L=await web("llfx.js"), {parsePack}=await web("sound-pack.js"), B=await web("preset-banks.js"), {nodeMidiAccess}=await import(pathToFileURL(resolve(repo,"tools/midi-node.mjs")).href);
const items=await parsePack(new Uint8Array(readFileSync(file))), access=nodeMidiAccess(createRequire(resolve(repo,"tools/x.js"))("@julusian/midi")), dev=await new Updater(access).find(id=>/^BlackBox_/.test(id.text)); if(!dev)throw Error("no pedal found"); const k=dev.link;
try{
  const s=await L.editorState(k,true,true,true,true,null,true,false,12); await L.editorEdit(k,s.rev,L.edit.temp,[]).catch(e=>say("empty sound:",e.message)); await sleep(1000);   // an effect in use cannot be replaced
  const have=await L.installedEffects(k);
  for(const e of items.filter(e=>e.kind==="llfx")){ if(have.some(h=>h.id===e.id&&h.version===e.version)&&!process.argv.includes("--again"))continue; for(let n=0;;n++){try{await L.upload(k,e.bytes,1,false,true);break;}catch(x){if(n>1)throw Error(e.name+": "+x.message);await sleep(1000);}} say("installed",e.name,"v"+e.version); }
  for(const b of items.filter(e=>e.kind==="bank")){ let rows=await B.readBanks(k); const old=rows.find(r=>r.uid&&r.name===b.name); if(old){ if(rows.find(r=>r.active===old.index)||rows[0].active===old.index){await B.selectBank(k,rows[0]);await sleep(1500);rows=await B.readBanks(k);} await B.deleteBank(k,rows.find(r=>r.name===b.name)); await sleep(800); rows=await B.readBanks(k);} await B.importPositions(k,rows.find(r=>!r.uid),b.name,b.positions); await sleep(800); rows=await B.readBanks(k); await B.selectBank(k,rows.find(r=>r.name===b.name)); await sleep(1500); say("bank",b.name,b.positions.filter(Boolean).length,"presets"); }
  console.log((await B.readBanks(k)).filter(r=>r.uid).map(r=>`${r.index}:${r.name} ${r.count} presets${r.active===r.index?" ACTIVE":""}`).join(", "));
}catch(e){say("ERROR",e.message,"status",e.pedalStatus??"");process.exitCode=1;}finally{k.close();access.close();} process.exit();
