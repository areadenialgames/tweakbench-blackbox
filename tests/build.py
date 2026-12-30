"""Compile modules for this computer: python tests/build.py [names]"""
import subprocess,sys,os
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0,'defs'); from table import *
os.makedirs('out/host',exist_ok=True)
F='-std=c++17 -O2 -fPIC -shared -w'.split()
def one(n):
    o=f'out/host/{n}.dylib'; os.path.exists(o) and os.remove(o)
    a=subprocess.run(['clang++','-x','c++',*F,'-nostdinc++','-fno-exceptions','-fno-rtti','-fno-threadsafe-statics','-ffast-math','-DHOST','-DLLFX_SNAPSHOT_BYTES='+str(module(n)[0].get('snapshot_bytes',16)),'-DSTATE_BYTES=4000000',*['-D'+d for d in module(n)[2] if not d.startswith('STATE_BYTES')],'-Itests','-Ishim','-Isrc','-Idsp','-Idsp/Common/Source',f'-Idsp/Plugins/{n}/Source','src/'+module(n)[1],'-o',o],capture_output=True,text=True)
    e=[l for l in a.stderr.splitlines() if 'error:' in l]; return n,e[:5]
with ThreadPoolExecutor(8) as p:
    for n,e in p.map(one,sys.argv[1:] or ALL): print(('FAIL ' if e else 'ok ')+n,*[x[-200:] for x in e],sep='\n   ' if e else ' ')
