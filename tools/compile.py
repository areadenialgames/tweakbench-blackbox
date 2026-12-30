"""Runs in the build container: python3 /w/tb/tools/compile.py [names]. Compiles with the SDK packager, all in parallel."""
import json,os,subprocess,sys,re
from concurrent.futures import ThreadPoolExecutor
os.chdir('/w'); sys.path.insert(0,'tb/defs'); from table import *
O='tb/out'; os.makedirs(O,exist_ok=True); os.environ['JIELI_TOOLCHAIN']='/w/jieli/toolchain'
b=open('compute/sdk/llfx/build.py').read()
flags='*(["-x","c++","-std=c++1z","-fno-exceptions","-fno-rtti","-fno-threadsafe-statics","-ffast-math","-Xclang","-cl-single-precision-constant","-I","/w/tb/shim","-I","/w/tb/src","-fno-jump-tables","-mllvm","-build-lookup-table=0","-Wdouble-promotion","-I","/w/tb/dsp","-I","/w/tb/dsp/Common/Source"] if str(path).endswith(".cpp") else ["-Werror"]),'
assert '"-Wall", "-Werror",' in b and 'return native_text(obj.read_bytes(), symbol)' in b
b=b.replace('"-Wall", "-Werror",','"-Wall", '+flags).replace('return native_text(obj.read_bytes(), symbol)','import sys; sys.path.insert(0,"/w/tb/tools"); from link import linked_text; return linked_text(tc,obj,symbol)')
open('compute/sdk/llfx/build_tb.py','w').write(b)
def one(n):
    s,src,d=module(n); f=f'{O}/{n}'
    for e in('.llfx','.ui.json'): os.path.exists(f+e) and os.remove(f+e)
    json.dump(s,open(f+'.json','w'),indent=1)
    if ui(n): json.dump(ui(n),open(f+'.ui.json','w'),indent=1)
    r=subprocess.run(['python3','compute/sdk/llfx/build_tb.py',f+'.json','tb/src/'+src,f+'.llfx']+[x for y in d for x in('-D',y)]+['-D',f'TB_WAIT={4*ALL.index(n)+1}'],capture_output=True,text=True)
    e=[l for l in (r.stderr+r.stdout).splitlines() if re.search(r'error|Error|undefined|double-promotion',l) and 'CalledProcess' not in l]
    open(f+".log","w").write(r.stderr+r.stdout)
    return n,r.returncode,os.path.getsize(f+'.llfx') if os.path.exists(f+'.llfx') else 0,e[:6]
with ThreadPoolExecutor(24) as p:
    for n,c,z,e in p.map(one,sys.argv[1:] or ALL): print(('ok   ' if not c else 'FAIL ')+f'{n:12}{z:7} bytes',*[x[:260] for x in e],sep='\n   ' if e else ' ')
