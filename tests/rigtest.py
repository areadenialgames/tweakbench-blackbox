"""The rig: every route source x target is audible, every block order works, extreme settings stay safe. python tests/rigtest.py"""
import sys,itertools; sys.path.insert(0,'tests'); from multi import *
rms=lambda a:float(np.sqrt((a**2).mean())); OFF={f'SOURCE {i}':0 for i in range(1,7)}; ps=module('Rig')[0]['parameters']; C={p['name']:p.get('choices') for p in ps}
X=np.vstack([Y[:R],np.zeros((R//2,2))])
def go(v,y=X): return M('Rig',{**OFF,**v}).run(y)
def rt(a):
    s,d=a; k={'SOURCE 1':s,'TARGET 1':d,'AMOUNT 1':20 if d==15 else 85}
    if d==13: k.update({'SOURCE 2':4,'TARGET 2':2,'AMOUNT 2':80})
    h=go(k); g=go({**k,'AMOUNT 1':50}); return s,d,20*np.log10(rms(h-g)/rms(g)+1e-9),bool(np.isfinite(h).all())
def order(p): h=go({f'SLOT {i+1}':v for i,v in enumerate(p)}); return round(rms(h),6),float(abs(h).max())
def rnd(seed):
    g=np.random.default_rng(seed); v={p['name']:int(g.choice([p['min'],p['max'],g.integers(p['min'],p['max']+1)])) for p in ps}; h=go(v,np.vstack([X*2.4,np.zeros((R,2))])); return float(abs(h).max()),rms(h[-4800:]),bool(np.isfinite(h).all())
def width(a):
    v,pp=a; m=np.repeat(X.mean(1,keepdims=True),2,1); h=go({'SLOT 1':3,'SLOT 2':0,'SLOT 3':0,'SLOT 4':0,'SLOT 5':0,'ECHO WIDTH':v,'PING PONG':pp},m); s,d=h.sum(1),h[:,0]-h[:,1]; return f'width {v:3} ping-pong {pp}: side/mid {20*np.log10(rms(d)/rms(s)+1e-9):6.1f} dB'
if __name__=='__main__':
    with Pool(9) as p:
        A=p.map(rt,list(itertools.product(range(1,8),range(1,19)))); print('routes',len(A),'weak:',[(C['SOURCE 1'][a],C['TARGET 1'][b],round(c,1)) for a,b,c,f in A if c<-45 or not f] or 'none')
        O=p.map(order,list(itertools.permutations([1,2,3,4,5]))+[(0,)*5,(4,)*5,(3,0,0,1,0)]); print('orders',len(O),'distinct',len({o[0] for o in O}),'peak',round(max(o[1] for o in O),2))
        Z=p.map(rnd,range(120)); print('extreme settings',len(Z),'worst peak',round(max(z[0] for z in Z),3),'loudest after silence',round(max(z[1] for z in Z),4),'finite',all(z[2] for z in Z))
        print(*p.map(width,[(0,0),(50,0),(100,0),(50,1),(100,1)]),sep='\n')
