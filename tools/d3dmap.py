"""Every function of a library section: start, size, callers per section, registers read before written, bytes popped,
its name in the config, and the push buffer methods it writes. usage: d3dmap.py <xbe> <toml> <section>"""
import struct, sys, re, capstone, collections
from capstone import x86 as X
xbe, toml, sec = sys.argv[1:4]
d = open(xbe, 'rb').read(); base = 0x10000
n, so = struct.unpack_from('<II', d, 0x11C); S = {}
for i in range(n):
    fl, va, vs, ro, rs, na = struct.unpack_from('<6I', d, so - base + i * 0x38); S[d[na - base:].split(b'\0')[0].decode()] = (va, vs, ro, rs)
names = {int(m[2], 16): m[1] for m in re.finditer(r'^(\w+)\s*=\s*(0x[0-9A-Fa-f]+)', open(toml).read(), re.M)}
code = [s for s in ('.text', 'D3D', 'D3DX', 'XGRPH', 'DSOUND', 'XPP', 'XMV', 'XONLINE', 'XNET') if s in S]
callers = collections.defaultdict(collections.Counter)
for s in code:
    va, vs, ro, rs = S[s]; b = d[ro:ro + rs]
    for i in range(len(b) - 5):
        if b[i] in (0xE8, 0xE9): callers[(va + i + 5 + struct.unpack_from('<i', b, i + 1)[0]) & 0xffffffff][(s, 'call' if b[i] == 0xE8 else 'jmp')] += 1
va, vs, ro, rs = S[sec]; b = d[ro:ro + rs]
# starts: call targets, and the first byte after int3 padding or 16-aligned after a ret
st = {t for t, c in callers.items() if va <= t < va + rs and any(k[1] == 'call' for k in c)} | {a for a in names if va <= a < va + rs}
for m in re.finditer(rb'(?:\xcc+|\xc3|\xc2..)(?=[^\xcc])', b, re.S):
    a = va + m.end()
    if a % 16 == 0: st.add(a)
st = sorted(st); md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True
full = {'al':'eax','ah':'eax','ax':'eax','eax':'eax','bl':'ebx','bh':'ebx','bx':'ebx','ebx':'ebx','cl':'ecx','ch':'ecx','cx':'ecx','ecx':'ecx','dl':'edx','dh':'edx','dx':'edx','edx':'edx','si':'esi','esi':'esi','di':'edi','edi':'edi','ebp':'ebp'}
for i, a in enumerate(st):
    e = st[i + 1] if i + 1 < len(st) else va + rs
    seen, reads, pops, meth, args = set(), [], set(), [], set(); depth = 0; first = True
    for ins in md.disasm(b[a - va:e - va], a):
        r, w = ins.regs_access(); r = [full.get(ins.reg_name(x)) for x in r]; w = [full.get(ins.reg_name(x)) for x in w]
        ops = ins.operands
        selfx = ins.mnemonic in ('xor', 'sub', 'sbb') and len(ops) == 2 and ops[0].type == ops[1].type == X.X86_OP_REG and ops[0].reg == ops[1].reg
        if ins.mnemonic != 'push' and not selfx:
            for x in r:
                if x and x not in seen and x not in reads: reads.append(x)
        for x in w:
            if x: seen.add(x)
        if ins.mnemonic == 'ret': pops.add(ops[0].imm if ops else 0)
        for o in ops:
            if o.type == X.X86_OP_IMM and 0x40000 <= (o.imm & 0xffffffff) < 0x20000000 and (o.imm & 0x3) == 0 and ins.mnemonic == 'mov' and (o.imm & 0xE003) == 0 and (o.imm & 0x1ffc) >= 0x100: meth.append('%X' % (o.imm & 0xffffffff))
        if ins.mnemonic == 'int3': break
    c = callers.get(a, {})
    print('%06X %4X  %-14s ret%-6s %-34s %s %s' % (a, e - a, ' '.join('%s%s:%d' % (k[0].strip('.')[:4], '' if k[1] == 'call' else 'j', v) for k, v in c.items()), '/'.join('%d' % p for p in sorted(pops)), names.get(a, '-'), ','.join(reads), ' '.join(meth[:7])))
