"""Prints tables of dwords of the game's xbe: python -P tools/vt.py <game|videos> <addr>:<count> [...]. Several tables go side by side."""
import struct, sys
from pathlib import Path
d = (Path(__file__).resolve().parent.parent / 'assets' / {'game': 'swat.xbe', 'videos': 'default.xbe'}[sys.argv[1]]).read_bytes()
base = struct.unpack_from('<I', d, 0x104)[0]; n = struct.unpack_from('<I', d, 0x11c)[0]; sh = struct.unpack_from('<I', d, 0x120)[0] - base
secs = [struct.unpack_from('<IIIII', d, sh + i * 0x38) for i in range(n)]
def u(a):
    for _, v, vs, r, rs in secs:
        if v <= a < v + rs: return struct.unpack_from('<I', d, r + a - v)[0]
    return 0
t = [(int(a, 16), int(c)) for a, c in (x.split(':') for x in sys.argv[2:])]
for i in range(max(c for _, c in t)):
    row = [u(a + i * 4) if i < c else 0 for a, c in t]
    print(f'+{i * 4:02X} ' + ' '.join(f'{x:08X}' for x in row) + ('' if len(set(row)) == 1 else ' *'))
