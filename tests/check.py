"""Shared by the tests: a test signal and a way to run an effect. On its own: the knob effects at three settings,
then the same bar again after 20 minutes. python tests/check.py [names]"""
import ctypes as C,numpy as np,sys,os
from multiprocessing import Pool
sys.path.insert(0,'defs'); from table import *
R=48000; n=R*4; t=np.arange(n)/R; g=np.random.default_rng(5); x=np.zeros(n)
for k,f in enumerate((110,164.8,220,329.6,440,277.2)):
    i=int(k*.4*R); u=np.arange(min(R,n-i))/R; x[i:i+len(u)]+=.22*np.exp(-u*5)*(np.sin(2*np.pi*f*u)+.5*np.sin(4*np.pi*f*u)+.3*np.sin(6*np.pi*f*u))
    j=i+int(.2*R); w=np.arange(3000); x[j:j+3000]+=.3*np.exp(-w/300)*g.normal(0,.5,3000)
db=lambda a:20*np.log10(np.sqrt((a**2).mean())+1e-9)
def spec(a):
    F=np.abs(np.fft.rfft(a*np.hanning(len(a))))**2; f=np.fft.rfftfreq(len(a),1/R); return np.array([10*np.log10(F[(f>=lo)&(f<lo*2)].sum()+1e-9) for lo in (60,120,240,480,960,1920,3840,7680)])
class Mod:
    def __init__(s,p,bits):
        s.L=C.CDLL(f'out/host/{p}.dylib'); s.st=C.create_string_buffer(4000000+64); s.b=(C.addressof(s.st)+15)&~15; s.pb=(C.c_ubyte*128)(); v=0
        for val,bit in bits: v|=int(val)<<bit
        for i in range(64): s.pb[i]=v>>(8*i)&255
        s.f=s.L.llfx_process; s.f.argtypes=[C.c_void_p,C.c_void_p,C.c_void_p,C.c_uint]; s.ph=C.c_uint32.in_dll(s.L,'tb_phase'); s.frame=0
    def run(s,x,bpm=120,block=16):
        io=np.asarray(x*8388607).astype(np.int32).copy(); io=np.ascontiguousarray(io); m=len(io)
        C.c_uint.in_dll(s.L,'tb_bpm').value=bpm
        for i in range(0,m-block+1,block): s.ph.value=(s.frame*bpm)%2880000; s.f(s.b,s.pb,io.ctypes.data+i*8,block); s.frame+=block
        return io/8388608.
    def used(s): s.L.tb_used.argtypes=[C.c_void_p]; return s.L.tb_used(s.b)
def one(a): p,k=a; m=Mod(p,[(k*100,0),(50,7)]); h=m.run(np.stack([x,x],1)); return p,k,m.used(),db(h),abs(h).max(),bool(np.isfinite(h).all())
def drift(p):   # the same bar at the start and after 20 minutes must sound alike
    y=np.stack([x,x],1)[:R*4]; a=Mod(p,[(70,0),(50,7)]); a.run(y); first=a.run(y); sil=np.zeros((R*4,2)); c=0
    while a.frame<R*60*20: a.run(sil[:R*4],block=16)
    a.run(y); late=a.run(y); return p,db(first),db(late),float(np.abs(spec(first[:,0])-spec(late[:,0])).max()),bool(np.isfinite(late).all())
if __name__=='__main__':
    N=sys.argv[1:] or list(KNOB)
    with Pool(8) as P:
        dr=P.map_async(drift,N,1)
        for p,k,u,a,m,ok in P.map(one,[(p,k) for p in N for k in(.3,.7,1.)],1): print(f'{p:11}{int(k*100):4} mem {u/1024:6.1f}K level {a:6.1f} (in {db(x):.1f}) peak {m:.2f}{"" if ok else " NOT FINITE"}')
        print('--- after 20 minutes'); [print(f'{p:11} first {a:6.1f} late {b:6.1f} worst octave {s:4.1f} dB {"" if ok else "NOT FINITE"}') for p,a,b,s,ok in dr.get()]
