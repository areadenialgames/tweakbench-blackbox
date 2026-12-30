"""Every effect's memory use against the memory it asks the pedal for. python tests/room.py"""
import ctypes,glob,os,sys; sys.path.insert(0,'defs'); from table import *
bad=0
for n in ALL:
    f=[x for x in glob.glob(f'out/host/{n}.*') if x.endswith(('.dylib','.so'))][0]; L=ctypes.CDLL(os.path.abspath(f)); s=module(n)[0]
    m=(ctypes.c_uint8*4000000)(); v=(ctypes.c_uint8*64)(); io=(ctypes.c_int32*32)(); L.tb_render(m,v,io,16,120,0,16); u=L.tb_used(m); bad+=u>s['state_bytes']; print(f"{n}:{u}/{s['state_bytes']}"+('  TOO SMALL' if u>s['state_bytes'] else ''),end='  ')
print('\n',bad,'too small'); sys.exit(bad>0)
