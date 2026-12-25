"""Prints how many functions a DLL exports. usage: pe_exports.py <dll>"""
import struct, sys
def exports(path):
    d = open(path, 'rb').read(); pe = struct.unpack_from('<I', d, 0x3C)[0]
    ns, = struct.unpack_from('<H', d, pe + 6); so, = struct.unpack_from('<H', d, pe + 20); opt = pe + 24
    er, = struct.unpack_from('<I', d, opt + 112)
    secs = [struct.unpack_from('<IIII', d, opt + so + 40 * i + 8) for i in range(ns)]
    off = lambda r: next(r - va + ro for vs, va, rs, ro in secs if va <= r < va + max(vs, rs))
    e = off(er); nf, nn, af, an, ao = struct.unpack_from('<IIIII', d, e + 20); out = []
    for i in range(nn):
        n = off(struct.unpack_from('<I', d, off(an) + 4 * i)[0]); name = d[n:d.index(b'\0', n)].decode()
        o, = struct.unpack_from('<H', d, off(ao) + 2 * i); out.append((struct.unpack_from('<I', d, off(af) + 4 * o)[0], name))
    return sorted(out)
if __name__ == '__main__':
    x = exports(sys.argv[1]); print(len(x), x[:4])
