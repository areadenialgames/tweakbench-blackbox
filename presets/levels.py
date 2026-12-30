"""How each preset's loudness against its input moves when the source is quieter or hotter than nominal. python presets/levels.py"""
from render import *
def job(i):
    p=json.load(open('presets/bank.json'))[i]; bl=BANK[i][3]; v=[s['values'] for s in p['slots']]; t=near(p['bpm']); S=sources(t); o=[]
    n=len(S['mix']); foot=[(0,n//4,0),(n//4,n//2,1),(n//2,n,0)] if any(b[0] in('Hold','Yoink') for b in bl) else None
    for sc in 'ABCD': o.append([np.mean([loud(chain(bl,v,sc,S[s]*10**(d/20),t,foot))-loud(S[s])-d for s in('mix','piano','drums')]) for d in(-14,-7,0,7)])
    return i,p['name'],o
if __name__=='__main__':
    with Pool(9) as P:
        for i,n,o in P.imap(job,range(40)): print(f'{i:02d} {n:16}'+'   '.join('ABCD'[k]+' '+'/'.join(f'{x:+.0f}' for x in r) for k,r in enumerate(o))+('   <<' if max(max(r) for r in o)>5 or min(min(r) for r in o)<-7 else ''))
