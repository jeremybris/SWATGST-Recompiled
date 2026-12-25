"""The game's own begin/end writes (method 0x17FC) with the code after them, to place hooks. usage: ends.py"""
import re,struct,capstone
d=open('assets/swat.xbe','rb').read(); code=d[0x11000:0x2216e0]; B=0x20760
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
for m in re.finditer(re.escape(struct.pack('<I',0x417fc)),code):
    p=m.start()
    # instruction start: mov dword [reg], imm32 = C7 /0 (2 bytes) or with disp8 (3), or mov reg,imm (1)
    for back in (2,3,6,1):
        i=next(md.disasm(code[p-back:p+20],B+p-back),None)
        if i and '0x417fc' in i.op_str and i.size==back+4: break
    out=[]
    for j in md.disasm(code[p-back:p+110],B+p-back):
        out.append(f'{j.address:X} {j.mnemonic} {j.op_str}')
        if len(out)>12 or j.mnemonic in('ret',): break
    print('\n'.join(out)); print('--')
