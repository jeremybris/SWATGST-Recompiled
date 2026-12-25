"""Prints whole functions of an xbe: python tools/fn.py <game|videos> <addr> [addr...]. Strings, floats and vtables are named."""
import struct, sys, re, bisect
from pathlib import Path
import capstone
root = Path(__file__).resolve().parent.parent
which = sys.argv[1]
d = (root / 'assets' / {'game': 'swat.xbe', 'videos': 'default.xbe'}[which]).read_bytes()
base = struct.unpack_from('<I', d, 0x104)[0]; n = struct.unpack_from('<I', d, 0x11c)[0]; sh = struct.unpack_from('<I', d, 0x120)[0] - base
secs = [struct.unpack_from('<IIIII', d, sh + i * 0x38) for i in range(n)]
starts = sorted(int(x, 16) for x in re.findall(r'\{0x(\w+)u', (root / 'generated' / which / 'x86_func_mapping.cpp').read_text()))
def off(a):
    for _, v, vs, r, rs in secs:
        if v <= a < v + rs: return r + a - v
def note(a):
    o = off(a)
    if o is None or a in S: return ''
    m = re.match(rb'[\x20-\x7e]{3,60}\0', d[o:o + 64])
    if m: return ' "%s"' % m[0][:-1].decode()
    f = struct.unpack_from('<f', d, o)[0]
    return ' =%g' % f if 1e-4 < abs(f) < 1e7 else ''
S = set(starts)
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
for a in sys.argv[2:]:
    a = int(a, 16); i = bisect.bisect_right(starts, a); s = starts[i - 1]; e = starts[i] if i < len(starts) else s + 0x400
    print(f'==== {s:06X}..{e:06X}')
    for k in md.disasm(d[off(s):off(s) + e - s], s):
        if k.mnemonic in ('int3', 'nop'): continue
        c = ''.join(note(int(x, 16)) for x in re.findall(r'0x([0-9a-f]{5,8})', k.op_str))
        if k.mnemonic == 'push' and re.fullmatch(r'0x[34c][0-9a-f]{7}', k.op_str): c = ' =%g' % struct.unpack('<f', struct.pack('<I', int(k.op_str, 16)))[0]
        print(f'{k.address:06X} {k.mnemonic} {k.op_str}{"  ;" + c if c else ""}')
