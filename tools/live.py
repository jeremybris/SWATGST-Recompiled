"""Watches guest memory in a test copy of the port that this script starts and closes itself.
Run tools/capture.ps1 -Slot n (or test.sh with SLOT=n) once first: it makes the copy in out/sweep/n.

live.py look <slot> <level>                  floats that follow turning (yaw) and looking up (pitch)
live.py write <slot> <level> <va,va> <script> <secs>   guest functions that write (or with GE_RW=1 read) an address, by
                                             hardware breakpoint, over <secs> seconds from 12 s after the start
"""
import array, collections, ctypes as C, ctypes.wintypes as W, os, struct, subprocess, sys, time, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe_exports import exports
K = C.WinDLL('kernel32', use_last_error=True)
K.OpenThread.restype = K.OpenProcess.restype = W.HANDLE
K.ReadProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]
K.VirtualQueryEx.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t]
K.GetThreadContext.argtypes = K.SetThreadContext.argtypes = [W.HANDLE, C.c_void_p]
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = 0x100000000

class MBI(C.Structure):
    _fields_ = [('Base', C.c_uint64), ('Alloc', C.c_uint64), ('AP', W.DWORD), ('p', W.DWORD), ('Size', C.c_uint64),
                ('State', W.DWORD), ('Protect', W.DWORD), ('Type', W.DWORD), ('p2', W.DWORD)]

def start(slot, level, script_text):
    d = os.path.join(ROOT, 'out', 'sweep', slot); s = os.path.join(ROOT, 'analysis', f'live{slot}.txt')
    open(s, 'w').write(script_text)
    env = dict(os.environ, SWAT_LEVEL=level, GE_NO_MOVIES='1', SWAT_INPUT_SCRIPT=s, SWAT_INPUT_T0=str(int(time.time() * 1000)))
    return subprocess.Popen([os.path.join(d, 'SWATGST.exe')], cwd=d, env=env)

def snap(p):
    out = {}; a = BASE; m = MBI(); h = int(p._handle)
    while a < BASE + 0x84000000 and K.VirtualQueryEx(h, a, C.byref(m), C.sizeof(m)):
        if m.State == 0x1000 and not m.Protect & 0x101:
            for o in range(m.Base, min(m.Base + m.Size, BASE + 0x84000000), 0x10000):
                n = min(0x10000, m.Base + m.Size - o); b = C.create_string_buffer(n)
                if K.ReadProcessMemory(h, o, b, n, None): out[o - BASE] = b.raw
        a = m.Base + m.Size
    return out

def rd(p, va, n):
    b = C.create_string_buffer(n); K.ReadProcessMemory(int(p._handle), BASE + va, b, n, None); return b.raw

def look(slot, level):
    p = start(slot, level, '14 14.4 RS_RIGHT\n18 18.4 RS_UP\n')
    t = time.time()
    try:
        s = []
        for at in (12.5, 16.5, 20.5):
            time.sleep(max(0, t + at - time.time())); s.append(snap(p))
        n = [0, 0]
        for va in sorted(s[0]):
            a, b, c = (x.get(va) for x in s)
            if not b or not c or (a == b == c) or not len(a) == len(b) == len(c): continue
            for i in range(0, len(a), 4):
                x, y, z = a[i:i+4], b[i:i+4], c[i:i+4]
                kind = 'yaw' if x != y and y == z else 'pitch' if x == y and y != z else None
                if not kind: continue
                fx, fy, fz = (struct.unpack('<f', q)[0] for q in (x, y, z))
                if any(q != 0 and not 1e-3 < abs(q) < 400 for q in (fx, fy, fz)): continue
                n[kind == 'pitch'] += 1; print(f'{kind:5} {va + i:08X} {fx:11.5f} {fy:11.5f} {fz:11.5f}')
        print('yaw', n[0], 'pitch', n[1])
    finally: p.kill()

class DE(C.Structure): _fields_ = [('code', W.DWORD), ('pid', W.DWORD), ('tid', W.DWORD), ('pad', W.DWORD), ('u', C.c_ubyte * 160)]

def write(slot, level, vas, script, secs):
    vas = [int(v, 16) for v in vas.split(',')]; rw = 3 if os.environ.get('GE_RW') else 1
    p = start(slot, level, open(script).read() if os.path.exists(script) else script.replace(';', '\n'))
    hits = collections.Counter(); dll = 0; threads = {}
    ex = exports(os.path.join(ROOT, 'out', 'build', 'release', 'SWATGST.dll')); rv = [e[0] for e in ex]
    buf = C.create_string_buffer(1232 + 16); ctx = (C.addressof(buf) + 15) & ~15
    def arm(h, on=True):
        C.memset(ctx, 0, 1232); C.c_uint32.from_address(ctx + 0x30).value = 0x100010
        K.GetThreadContext(h, ctx); dr7 = 0
        for i, va in enumerate(vas):
            C.c_uint64.from_address(ctx + 0x48 + 8 * i).value = BASE + va if on else 0
            if on: dr7 |= 1 << (2 * i) | (rw | 3 << 2) << (16 + 4 * i)
        C.c_uint64.from_address(ctx + 0x68).value = 0; C.c_uint64.from_address(ctx + 0x70).value = dr7
        return K.SetThreadContext(h, ctx)
    try:
        time.sleep(12)
        if not K.DebugActiveProcess(p.pid): raise OSError(C.get_last_error())
        end = time.time() + secs; ev = DE()
        while time.time() < end:
            if not K.WaitForDebugEvent(C.byref(ev), 200): continue
            u = bytes(ev.u); cont = 0x10002
            if ev.code in (2, 3):   # thread, process created
                h = struct.unpack_from('<Q', u, 0 if ev.code == 2 else 16)[0]; threads[ev.tid] = h; arm(h)
            elif ev.code == 6:
                n = C.create_unicode_buffer(300); f = struct.unpack_from('<Q', u, 0)[0]
                K.GetFinalPathNameByHandleW(W.HANDLE(f), n, 300, 0)
                if n.value.lower().endswith('swatgstra.dll'): dll = struct.unpack_from('<Q', u, 8)[0]
            elif ev.code == 1:
                code = struct.unpack_from('<I', u, 0)[0]; cont = 0x80010001
                if code == 0x80000004:
                    h = threads[ev.tid]; C.memset(ctx, 0, 1232); C.c_uint32.from_address(ctx + 0x30).value = 0x10001F
                    K.GetThreadContext(h, ctx); rip = C.c_uint64.from_address(ctx + 0xF8).value; d6 = C.c_uint64.from_address(ctx + 0x68).value
                    i = bisect.bisect_right(rv, rip - dll) - 1
                    name = ex[i][1] if dll and 0 <= rip - dll < rv[-1] + 0x10000 else f'host {rip:X}'
                    for k, va in enumerate(vas):
                        if d6 >> k & 1: hits[f'{va:08X}', name, rip - ex[i][0] - dll if dll else 0] += 1
                    C.c_uint64.from_address(ctx + 0x68).value = 0; C.c_uint32.from_address(ctx + 0x30).value = 0x100010; K.SetThreadContext(h, ctx); cont = 0x10002
                elif code == 0x80000003: cont = 0x10002
            K.ContinueDebugEvent(ev.pid, ev.tid, cont)
        for (va, name, o), n in hits.most_common(60): print(f'{va} {name} +{o:X}  x{n}')
        if not hits: print('no hits; threads', len(threads), 'dll', hex(dll))
    finally: p.kill()

if __name__ == '__main__':
    if sys.argv[1] == 'look': look(*sys.argv[2:4])
    else: write(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], float(sys.argv[6]))
