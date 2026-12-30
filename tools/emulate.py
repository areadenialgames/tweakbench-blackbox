"""Run the built effects on the real firmware in COMPUTE's emulator. Runs in the build container (see emulate.sh):
  effects [names]    each effect alone, at 16 and 8 frame buffers: load, longest block, late blocks
  presets [numbers]  each factory preset as a chain, stepping through scenes A-D
  startup [names]    what an effect costs in the block where it is switched on"""
import json,math,os,random,shutil,struct,subprocess,sys,wave
from concurrent.futures import ThreadPoolExecutor
T='/w/tb'; sys.path.insert(0,T+'/defs'); from table import ALL
os.chdir('/w/compute'); os.environ.update(HOME='/w/home',CARGO_HOME='/w/home/cargo')
FW=os.environ.get('FIRMWARE','web/firmware/0.9.7/COMPUTE-0.9.7-Legacy-BlackBox.fwsc'); IN=T+'/out/test.wav'
def signal():   # three seconds of chords and hits
    random.seed(1); w=wave.open(IN,'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); b=bytearray()
    for i in range(144000):
        t=i/48000; h=t%.5; c=(220,277.2,329.6) if t<1.5 else (196,246.9,293.7); x=.12*sum(math.sin(6.2832*f*t) for f in c)*math.exp(-h*3)+.35*random.uniform(-1,1)*math.exp(-h*60)
        b+=struct.pack('<hh',int(x*32767),int(x*32767))
    w.writeframes(bytes(b)); w.close()
def run(tag,**scenario):
    o=f'{T}/out/run/{tag}'; shutil.rmtree(o,ignore_errors=True); os.makedirs(o); json.dump(scenario,open(o+'/s.json','w'))
    r=subprocess.run(['timeout','280','tools/compumulator.sh','run','--firmware',FW,'--scenario',o+'/s.json','--input',IN,'--mode','strict','--out',o+'/r'],capture_output=True,text=True)
    try: q=json.load(open(o+'/r/report.json')); return q,[json.loads(x)['previous_irq_ticks']/2880 for x in open(o+'/r/blocks.jsonl')],r.returncode
    except Exception: sys.exit(tag+': '+(r.stdout+r.stderr)[-600:])
def file(n): return f'{T}/out/{n}.llfx'
def effect(j): n,d=j; q,_,c=run(f'{n}-{d}',modules=[file(n)],dma=d); return f"{n:11} {d:2} frames  load {q['cpu0_irq_percent']:4.1f}%  longest {q['irq_peak_us']:4.0f} of {d/.048:.0f} us  late {q['late_blocks']}"+('' if not c else '  FAILED')
def preset(i):
    p=BANK[i]; s=p['slots']; q,v,c=run(f'preset-{i}',modules=[file(x['effect']) for x in s],dma=64,parameters={str(k):{f'#{a}':b for a,b in enumerate(x['values'].values())} for k,x in enumerate(s)},scenes=[sum(1<<k for k,x in enumerate(s) if x['scenes'][c]) for c in range(4)],events=[dict(frame=36000*c,scene=c) for c in(1,2,3)])
    v.sort(); return f"{i:02d} {p['name']:16} usual {v[len(v)//2]:4.0f}  longest {v[-1]:4.0f} of 1333 us  late {q['late_blocks']}"+('' if not c else '  FAILED')
def startup(n): _,v,c=run(f'start-{n}',modules=[file(n)],dma=64,scenes=[0,1,0,1],events=[dict(frame=24000,scene=1)]); e=375; s=sorted(v[e+200:]); return f'{n:11} usual {s[len(s)//2]:4.0f}  first {max(v[e:e+60]):4.0f} of 1333 us'
if __name__=='__main__':
    what,a=sys.argv[1],sys.argv[2:]; BANK=json.load(open(T+'/presets/bank.json')); signal()
    f,L=dict(effects=(effect,[(n,d) for n in(a or ALL) for d in(16,8)]),presets=(preset,[int(x) for x in a] or range(len(BANK))),startup=(startup,a or ALL))[what]; bad=0
    with ThreadPoolExecutor(os.cpu_count() or 4) as p:
        for r in p.map(f,L): print(r,flush=True); bad+='FAILED' in r
    sys.exit(bad>0)
