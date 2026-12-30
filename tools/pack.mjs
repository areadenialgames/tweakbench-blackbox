// Build the shareable pack from the compiled effects and presets/bank.json.
//   node tools/pack.mjs COMPUTE_CHECKOUT LLFX_DIR OUT_DIR
// Uses COMPUTE's own offline encoder, so the bank is checked by the same rules as the pedal's. No device, no network.
import {readFileSync,writeFileSync,mkdirSync,readdirSync} from "node:fs"; import {resolve,join} from "node:path"; import {pathToFileURL} from "node:url";
globalThis.localStorage??={getItem:()=>"off",setItem(){},removeItem(){}};
const [repo,dir,out]=process.argv.slice(2), web=p=>import(pathToFileURL(resolve(repo,"web",p)).href);
const {DemoPedal,moduleImage}=await web("demo-pedal.js"), {makeLLB,parseLLB}=await web("preset-banks.js"), {makePack,parsePack,inspect}=await web("sound-pack.js"), {checkPreset}=await web("lib6.js");
const bank=JSON.parse(readFileSync(new URL("../presets/bank.json",import.meta.url))), pedal=new DemoPedal(), items=[], byName=new Map();
for(const f of readdirSync(dir).filter(f=>f.endsWith(".llfx")).sort()){const bytes=new Uint8Array(readFileSync(join(dir,f))), item=await inspect("llfx",bytes), m=moduleImage(bytes); pedal.modules.set(m.id,m); byName.set(f.slice(0,-5),m); items.push(item);}
const rgb=h=>((h>>19)&31)<<11|((h>>10)&63)<<5|(h>>3)&31, colors=[0xF2C14E,0x36C9D6,0xE4572E,0x9B7EDE].map(rgb);
const positions=[];
for(const [i,p] of bank.entries()){
  const slots=Array(16).fill(null);
  p.slots.forEach((s,k)=>{const m=byName.get(s.effect); if(!m)throw Error("missing "+s.effect); const names=Object.keys(s.values);
    if(names.length>m.params.length)throw Error(p.name+" "+s.effect+" fields"); const values=m.params.map((q,j)=>j<names.length?s.values[names[j]]:q.value);
    m.params.forEach((q,j)=>{if(j<names.length&&q.name.trim()!==names[j].slice(0,q.name.length).trim())throw Error(`${p.name} ${s.effect}: ${q.name} / ${names[j]}`); if(!(values[j]>=q.min&&values[j]<=q.max))throw Error(`${p.name} ${s.effect} ${q.name}=${values[j]}`);});
    slots[k]={id:m.id,values,enabled:s.scenes};});
  const preset={name:p.name,maps:Array(8).fill(null),color:Math.floor(i/10)%8,scene:0,parallel:0,pre:0,mid:1,end:2,mode:1,mix:[100,0,0,100],manual:0,balance:50,latency:4,limit:90,bpm:p.bpm,overclock:0,usbSend:0,usbReturn:0,gate:[0,0,0,0],slots,sceneColors:colors};
  const raw=pedal.encode(preset); raw[434]|=4;                    // follow MIDI clock when there is one
  checkPreset(raw); const back=pedal.decode(raw); back.slots.forEach((s,k)=>{if(!!s!==!!slots[k]||s&&JSON.stringify(s.values)!==JSON.stringify(slots[k].values))throw Error(p.name+" does not survive a round trip");}); if(back.name!==p.name||back.bpm!==p.bpm)throw Error("name");
  positions.push(raw);}
while(positions.length<40)positions.push(null);
mkdirSync(out,{recursive:true}); const llb=await makeLLB("TWEAKBENCH",positions); await parseLLB(llb); const text=new TextEncoder().encode(JSON.stringify(llb)); items.push(await inspect("bank",text));
let pack=await makePack(items); if(!(pack instanceof Uint8Array))pack=new Uint8Array(pack instanceof ArrayBuffer?pack:await pack.arrayBuffer()); const again=await parsePack(pack); if(again.length!==items.length)throw Error("pack");
writeFileSync(join(out,"Tweakbench.compute-pack"),pack); writeFileSync(join(out,"Tweakbench.llb"),text);
console.log(`${items.length-1} effects, ${bank.length} presets, ${pack.length} bytes`);
