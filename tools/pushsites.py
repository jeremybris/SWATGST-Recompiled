"""Hardware command headers that game code writes itself (inlined Direct3D), grouped by method, and every place it stores the
device's push pointer. usage: pushsites.py <xbe>"""
import struct, sys, capstone, collections, re
from capstone import x86 as X
d = open(sys.argv[1], 'rb').read(); base = 0x10000; n, so = struct.unpack_from('<II', d, 0x11C); S = {}
for i in range(n):
    fl, va, vs, ro, rs, na = struct.unpack_from('<6I', d, so - base + i * 0x38); S[d[na - base:].split(b'\0')[0].decode()] = (va, vs, ro, rs)
va, vs, ro, rs = S['.text']; T = d[ro:ro + rs]
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True; md.skipdata = True
m = collections.defaultdict(list)
for i in md.disasm(T, va):
    if i.id == 0: continue
    for o in i.operands:
        if o.type == X.X86_OP_IMM: v = o.imm & 0xffffffff
        elif o.type == X.X86_OP_MEM and o.mem.base and o.mem.disp > 0x40000 : v = o.mem.disp & 0xffffffff
        else: continue
        if 0x40000 <= v < 0x80000000 and not (v & 0x2000E003) and 0x100 <= (v & 0x1ffc) and i.mnemonic in ('mov', 'lea', 'add', 'or') and (v & 0x3ffff) < 0x2000 and not (0x260000 <= v < 0x2fc000 and i.mnemonic == 'mov' and o.type == X.X86_OP_IMM and (v >> 18) == 0):
            m[v].append((i.address, i.mnemonic + ' ' + i.op_str))
for v, l in sorted(m.items(), key=lambda kv: kv[0] & 0x1fff):
    if (v & 0x1ffc) >= 0x100: print('%08X method %04X x%d: %s' % (v, v & 0x1ffc, len(l), ' | '.join('%X' % a for a, _ in l[:14])))
