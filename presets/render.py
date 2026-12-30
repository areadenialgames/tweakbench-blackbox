"""Play the factory bank on this computer: python presets/render.py [--wav DIR] [numbers]
Sets every effect's LEVEL so it returns the loudness it was given, writes presets/bank.json, and reports each scene."""
import ctypes as C,json,os,sys,wave,numpy as np
from multiprocessing import Pool
sys.path[:0]=['defs','presets']; from table import *; from bank import BANK
R=48000; LOOPS=os.environ.get('LOOPS','loops'); LANES={'GATE','CUT','RES','TIME','FB','PITCH','SIZE','STEP'}
def wav(f):
    w=wave.open(f); return np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,2)/32768.
def save(f,x):
    w=wave.open(f,'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes((np.clip(x,-1,1)*32767).astype('<i2').tobytes()); w.close()
def loud(x):   # K-weighted, quiet passages gated out
    F=np.fft.rfft(x,axis=0); f=np.fft.rfftfreq(len(x),1/R)+1e-9; s=1j*f
    hp=(s/38.)**2/((s/38.)**2+2*s/38.+1); q=s/1500.; sh=(1.585*q*q+1.78*q+1)/(q*q+1.41*q+1); y=np.fft.irfft(F*(hp*sh)[:,None],len(x),axis=0)
    n=R//10; p=(y[:len(y)//n*n].reshape(-1,n,2)**2).mean((1,2)); g=p>p.max()*.003; return 10*np.log10(p[g].mean()*2+1e-12)-.691
def values(n,o):
    ps=module(n)[0]['parameters']; v={p['name']:p['default'] for p in ps}
    for a,b in o.items():
        if a=='TRIM': continue
        if a=='KNOB': v[ps[0]['name']]=b
        elif a in LANES and not isinstance(b,int):
            if isinstance(b,str): b=[int(c=='x') for c in b.replace(' ','')]
            for i,x in enumerate(b): v[f'{a} {i+1}']=x
        else: assert a in v,(n,a); v[a]=b
    for p in ps: assert p['min']<=v[p['name']]<=p['max'],(n,p['name'],v[p['name']])
    return v
def play(n,v,x,bpm,foot=None):
    L=C.CDLL(f'out/host/{n}.dylib'); st=C.create_string_buffer(4000064); b=(C.addressof(st)+15)&~15; bits=at=0
    for p in module(n)[0]['parameters']: bits|=int(v[p['name']])<<at; at+=p['bits']
    pb=C.create_string_buffer(bits.to_bytes(68,'little')); io=np.ascontiguousarray((np.clip(x,-1,.9999999)*8388608).astype(np.int32)); r=L.tb_render; r.argtypes=[C.c_void_p,C.c_void_p,C.c_void_p,C.c_uint,C.c_uint,C.c_uint32,C.c_uint]
    F=C.c_uint.in_dll(L,'tb_foot')
    for a,e,h in (foot or [(0,len(io),0)]): F.value=h; r(b,pb,io.ctypes.data+a*8,e-a,bpm,a,16)
    F.value=0; return io/8388608.
def near(b): return min((90,110,128),key=lambda t:abs(t-b))
def sources(bpm):
    o={}
    for s in('mix','drums','piano','bass'):
        x=wav(f'{LOOPS}/{s}-{bpm}.wav'); m=x.mean(1,keepdims=True); n=int(R*60/bpm*8)//16*16; o[s]=np.repeat(m[:n]*10**((-20-loud(np.repeat(m[:n],2,1)))/20),2,1)   # the pedal's input is one mono jack
    return o
def chain(blocks,vals,sc,x,bpm,foot=None):
    for (n,_,on),v in zip(blocks,vals):
        if sc in on: x=play(n,v,x,bpm,foot)
    return x
def one(i):
    name,bpm,note,blocks=BANK[i]; t=near(bpm); S=sources(t); vals=[values(n,o) for n,o,_ in blocks]; cal=[S['mix'],S['piano'],S['drums']]
    n=len(cal[0]); foot=[(0,n//4,0),(n//4,n//2,1),(n//2,n,0)] if any(b[0] in('Hold','Yoink') for b in blocks) else None
    for j,(m,o,on) in enumerate(blocks):
        up=[c for c in cal]; sc=on[0]
        for q in range(j):
            if sc in blocks[q][2]: up=[play(blocks[q][0],vals[q],c,t,foot) for c in up]
        for _ in range(3):
            d=np.mean([loud(c)-loud(play(m,vals[j],c,t,foot)) for c in up])+(o.get('TRIM',0)); g=vals[j]['LEVEL']/50; vals[j]['LEVEL']=int(np.clip(round(50*g*10**(d/40)),8,100))
            if abs(d)<.3: break
    rep=[]
    for sc in 'ABCD':
        row=[]
        for s,x in S.items():
            y=chain(blocks,vals,sc,x,t,foot); row.append((s,loud(y)-loud(x),float(abs(y).max()),float(10*np.log10(((y[:,0]-y[:,1])**2).mean()/((y[:,0]+y[:,1])**2).mean()+1e-9)),y))
        rep.append((sc,row))
    if OUT:
        gap=np.zeros((R//4,2))
        for s in('mix','piano'):
            x=S[s]; save(f'{OUT}/{i:02d}-{s}.wav',np.vstack([x[:n//2]]+[np.vstack([gap,dict((r[0],r[4]) for r in row)[s]]) for _,row in rep]))
    def dist(a,b): F=lambda z:np.log10(np.abs(np.fft.rfft(z[:,0].reshape(-1,1024)*np.hanning(1024)))+1e-3); m=len(a)//1024*1024; return float(np.abs(F(a[:m])-F(b[:m])).mean()*20)
    ys=[row[0][4] for _,row in rep]; dry=dist(ys[0],S['mix']); sep=min((dist(ys[a],ys[b]),'ABCD'[b]+'ABCD'[a]) for a in range(4) for b in range(a)); dp=[dist(row[2][4],S['piano']) for _,row in rep]
    return i,vals,[(sc,[(a,round(b,1),round(c,2),round(d,1)) for a,b,c,d,_ in row]) for sc,row in rep],dry,sep,dp
OUT=os.environ.get('TB_OUT')
if __name__=='__main__':
    a=sys.argv[1:]
    if a[:1]==['--wav']: OUT=os.environ['TB_OUT']=a[1]; a=a[2:]; os.makedirs(OUT,exist_ok=True)
    ids=[int(q) for q in a] or list(range(len(BANK))); J='presets/bank.json'; doc=json.load(open(J)) if os.path.exists(J) and a else [None]*len(BANK)
    with Pool(9) as P:
        for i,vals,rep,dry,sep,dp in P.imap(one,ids):
            name,bpm,note,bl=BANK[i]; doc[i]=dict(name=name,bpm=bpm,note=note,slots=[dict(effect=n,values=v,scenes=[c in on for c in 'ABCD']) for (n,_,on),v in zip(bl,vals)])
            print(f'{i:02d} {name:16} change {dry:4.1f} closest scenes {sep[1]} {sep[0]:4.1f}  '+'  '.join(sc+' '+'/'.join(f'{r[1]:+.0f}' for r in row)+f' pk{max(r[2] for r in row):.2f} w{row[2][3]:.0f}' for sc,row in rep)+'  lv '+' '.join(str(v['LEVEL']) for v in vals))
    json.dump(doc,open(J,'w'),indent=1)
