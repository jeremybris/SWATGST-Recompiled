"""Call sites of functions with the instructions that set up their arguments. usage: callsites.py <xbe> <n sites> <hex function>..."""
import struct, sys, capstone, re
d = open(sys.argv[1], 'rb').read(); base = 0x10000; n, so = struct.unpack_from('<II', d, 0x11C); S = {}
for i in range(n):
    fl, va, vs, ro, rs, na = struct.unpack_from('<6I', d, so - base + i * 0x38); S[d[na - base:].split(b'\0')[0].decode()] = (va, vs, ro, rs)
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
va, vs, ro, rs = S['.text']; T = d[ro:ro + rs]; sites = {}
for i in range(len(T) - 5):
    if T[i] in (0xE8, 0xE9): sites.setdefault((va + i + 5 + struct.unpack_from('<i', T, i + 1)[0]) & 0xffffffff, []).append(va + i)
def before(a, want=14):  # the longest decode that lands on a
    for back in range(60, 5, -1):
        ins = list(md.disasm(T[a - va - back:a - va], a - back))
        if ins and ins[-1].address + ins[-1].size == a and len(ins) >= want: return ins[-want:]
    return ins
for f in sys.argv[3:]:
    s = sites.get(int(f, 16), []); print('=== %s: %d sites' % (f, len(s)))
    for a in s[:int(sys.argv[2])]:
        print('  -- %X' % a); [print('    %X %s %s' % (i.address, i.mnemonic, i.op_str)) for i in before(a)]
        for i in list(md.disasm(T[a - va:a - va + 24], a))[:4]: print('    %X %s %s' % (i.address, i.mnemonic, i.op_str))
