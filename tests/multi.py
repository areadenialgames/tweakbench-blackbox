"""Tests for the multi-control modules: memory, level at defaults, each control audible, random settings safe. python tests/multi.py [names]"""
import sys; sys.path.insert(0,'tests'); from check import *
from table import MULTI,module,layout
def bits(n,vals):
    s=module(n)[0]['parameters']; r,_=layout(s); return [(vals.get(p['name'],p['default']),o) for p,(k,o,w) in zip(s,r)]
class M(Mod):
    def __init__(s,n,vals): Mod.__init__(s,n,bits(n,vals))
    def set(s,n,vals):
        v=0
        for val,bit in bits(n,vals): v|=int(val)<<bit
        for i in range(64): s.pb[i]=v>>(8*i)&255
Y=np.stack([x,np.roll(x,37)*.9],1)[:R*3]
CTX={'Yoink':None}
def render(n,vals,y=Y):
    m=M(n,dict(vals))
    if n=='Yoink': g=dict(vals); g['RECORD']=1; m.set(n,g); a=m.run(y[:R]); m.set(n,dict(vals)|{'RECORD':vals.get('RECORD',0)}); return m,np.vstack([a,m.run(y[R:])])
    return m,m.run(y)
def one(n):
    ps=module(n)[0]['parameters']; m,b=render(n,{}); out=[f'{n:11} mem {m.used()/1024:6.1f}K of {module(n)[0]["state_bytes"]/1024:6.1f}K  in {db(Y):6.1f} out {db(b):6.1f} peak {abs(b).max():.2f}']; weak=[]
    base={'Pudding':{},'Throb':{'FILTER':90,'PAN':90,'CELLS':3,'XOVER':80,'SMOOTH':10},'Maelcum':{'MODE':6,'SPRING':60,'HISS':50,'SYNC':0},'Yoink':{'DELAY':40,'FEEDBACK':50,'CRUSH':30,'START':20,'END':80},'Rig':{'SOURCE 1':1,'TARGET 1':2,'SOURCE 2':4,'TARGET 2':4,'AMOUNT 2':56,'SOURCE 3':7,'TARGET 3':15,'AMOUNT 3':80,'SOURCE 4':2,'TARGET 4':8,'AMOUNT 4':80,'FILTER TYPE':0},'Grumblebum':{'PRE CUT':50,'PRE RES':50}}.get(n,{})
    _,b=render(n,base)
    for p in ps:
        if p['name'] in('RETRIG','FOOT','RECORD') : continue
        d=0
        for alt in {p['min'],p['max'],(p['min']+p['max'])//2}-{base.get(p['name'],p['default'])}: d=max(d,db(render(n,{**base,p['name']:alt})[1]-b)-db(b))
        if d<-26: weak.append((p['name'],round(float(d),1)))
    g=np.random.default_rng(3); worst=0; bad=0
    for k in range(40):
        v={p['name']:int(g.integers(p['min'],p['max']+1)) for p in ps}; 'LEVEL' in v and v.update(LEVEL=50); q=np.clip(Y[:R]*(1 if k%2 else 3),-1,1); _,o=render(n,v,np.vstack([q,q]) if n=='Yoink' else q); worst=max(worst,abs(o).max()); bad+=not np.isfinite(o).all()
    m.run(np.zeros((R*4,2))); tail=db(m.run(np.zeros((R,2)))) if n!='Yoink' else -200
    return '\n'.join(out+[f'            weak controls {weak or "none"}; random settings: worst peak {worst:.2f}, not finite {bad}; silence after 4 s {tail:.0f} dB'])
if __name__=='__main__':
    with Pool(9) as P:
        for r in P.imap(one,sys.argv[1:] or list(MULTI)): print(r)
