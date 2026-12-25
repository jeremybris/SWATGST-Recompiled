"""Who uses these addresses: calls, jumps and pointers, in either xbe. python tools/ref.py <game|videos> <addr> [addr...]"""
import struct, sys, re, bisect
from pathlib import Path
root = Path(__file__).resolve().parent.parent
which = sys.argv[1]
d = (root / 'assets' / {'game': 'swat.xbe', 'videos': 'default.xbe'}[which]).read_bytes()
base = struct.unpack_from('<I', d, 0x104)[0]; n = struct.unpack_from('<I', d, 0x11c)[0]; sh = struct.unpack_from('<I', d, 0x120)[0] - base
secs = [struct.unpack_from('<IIIII', d, sh + i * 0x38) for i in range(n)]
starts = sorted(int(x, 16) for x in re.findall(r'\{0x(\w+)u', (root / 'generated' / which / 'x86_func_mapping.cpp').read_text()))
want = [int(a, 16) for a in sys.argv[2:]]; out = {a: [] for a in want}
fn = lambda v: 'in %X' % starts[max(0, bisect.bisect_right(starts, v) - 1)]
for fl, v, vs, r, rs in secs:
    b = d[r:r + rs]
    for i in range(len(b) - 5):
        x = struct.unpack_from('<I', b, i)[0]
        if x in out: out[x].append('pointer at %X (%s)' % (v + i, fn(v + i) if fl & 4 else 'data'))
        if b[i] in (0xE8, 0xE9):
            t = (v + i + 5 + struct.unpack_from('<i', b, i + 1)[0]) & 0xFFFFFFFF
            if t in out: out[t].append('%s at %X (%s)' % ('call' if b[i] == 0xE8 else 'jump', v + i, fn(v + i)))
for a in want: print('%X:' % a, *out[a][:40], sep='\n  ')
