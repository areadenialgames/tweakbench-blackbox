# link one object at two bases; identical text proves it is position independent
import struct,subprocess,os
def linked_text(tc,obj,symbol):
    outs=[]
    fixed=int(os.environ.get("TB_BASE","0"))
    for base in ((fixed,fixed) if fixed else (0,0x20000)):
        lds=str(obj)+f".{base}.lds"; out=str(obj)+f".{base}.elf"
        if fixed: open(lds,"w").write("SECTIONS { . = %d; .text : { *(.text .text.*) . = ALIGN(16); *(.rodata*) *(.data*) *(.bss*) *(COMMON) . = ALIGN(4); } }"%base)
        else: open(lds,"w").write("SECTIONS { . = %d; .text : { *(.text .text.*) } .bad : { *(.data*) *(.rodata*) *(.bss*) *(COMMON) } }"%base)
        subprocess.run([tc/"pi32v2/bin/ld","-T",lds,"-e",symbol,str(obj),"-o",out],check=True)
        e=open(out,"rb").read(); shoff,=struct.unpack_from("<I",e,32); st,n,_=struct.unpack_from("<HHH",e,46)
        S=[struct.unpack_from("<10I",e,shoff+i*st) for i in range(n)]
        alloc=[s for s in S if s[2]&2 and s[5]]
        if len(alloc)!=1: raise ValueError("Error extra data: "+" | ".join(str([round(x,6) for x in struct.unpack("<%df"%(s[5]//4),e[s[4]:s[4]+s[5]//4*4])][:12])+" "+e[s[4]:s[4]+min(s[5],48)].hex() for s in alloc if s is not max(alloc,key=lambda q:q[5])))
        t=alloc[0]; sym=[s for s in S if s[1]==2][0]; strs=S[sym[6]][4]; entry=None
        for at in range(sym[4],sym[4]+sym[5],sym[9]):
            nm,val=struct.unpack_from("<II",e,at)
            if e.startswith(symbol.encode()+b"\0",strs+nm): entry=val-t[3]
        outs.append((e[t[4]:t[4]+t[5]],entry))
    if outs[0]!=outs[1]: raise ValueError("code is not position independent")
    code,entry=outs[0]; return code+bytes(len(code)&1),entry
