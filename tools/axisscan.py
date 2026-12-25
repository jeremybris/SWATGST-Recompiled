"""Places that load an array pointer from +14h and read floats at +8 or +Ch (the right stick) from it. usage: axisscan.py"""
import capstone,re
d=open('assets/swat.xbe','rb').read(); code=d[0x11000:0x2216e0]; B=0x20760
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); md.skipdata=True
src={}; hits=[]
for a,sz,m,o in md.disasm_lite(code,B):
    if m in('ret','int3','.byte'): src.clear(); continue
    if m=='mov' and (r:=re.match(r'(e..), dword ptr \[(e..) \+ 0x14\]$',o)) and r[2] not in('esp','ebp'): src[r[1]]=a; continue
    if m in('movss','fld','comiss','mulss','addss','subss','fmul','fcomp','ucomiss') and (r:=re.search(r'dword ptr \[(e..) \+ (8|0xc)\]$',o)) and r[1] in src: hits.append((a,src[r[1]],m,o))
    if (r:=re.match(r'(e..)\b',o)) and m not in('cmp','test','push'): src.pop(r[1],None)
    if m=='call':
        for x in('eax','ecx','edx'): src.pop(x,None)
for h in hits: print(hex(h[0]),'array',hex(h[1]),h[2],h[3])
