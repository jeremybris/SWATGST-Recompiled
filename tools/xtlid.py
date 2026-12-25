"""Names library functions through the .XTLID table (library id -> address), whose ids mean the same function in every
title: joins this image's table with the names other ports' configs give theirs.
usage: xtlid.py <xbe> <game.toml> [<other xbe> <other toml>]..."""
import re, struct, sys, collections
def table(xbe):
    d = open(xbe, 'rb').read(); base = struct.unpack_from('<I', d, 0x104)[0]
    n, off = struct.unpack_from('<II', d, 0x11C)
    for i in range(n):
        fl, va, vs, ro, rs, na = struct.unpack_from('<6I', d, off - base + i * 0x38)
        if d[na - base:].split(b'\0')[0] == b'.XTLID':
            return [struct.unpack_from('<II', d, ro + k) for k in range(0, vs - 7, 8)]
    return []
def names(toml):
    r = collections.defaultdict(list)
    for m in re.finditer(r'^(\w+)\s*=\s*(0x[0-9A-Fa-f]+)', open(toml, encoding='utf-8').read(), re.M): r[int(m[2], 16)].append(m[1])
    return r
a = sys.argv[1:]; known = collections.defaultdict(collections.Counter)
for x, t in zip(a[2::2], a[3::2]):
    nm = names(t); tb = table(x); print('#', x, len(tb), 'ids')
    for i, v in tb:
        for n in nm.get(v, ()): known[i][n] += 1
mine = names(a[1])
for i, v in table(a[0]):
    print('%08X %06X  %-48s %s' % (i, v, ','.join(mine.get(v, [])) or '-', '' if mine.get(v) else dict(known.get(i, {})) or ''))
