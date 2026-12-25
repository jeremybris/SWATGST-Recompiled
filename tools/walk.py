# Compares runs with SWAT_TRACE_LOOK=1 and XBE_PERF=1 on analysis/rate.txt: distances walked and the frame rate
import re, sys
for n in sys.argv[1:]:
    rows, fps = [], []
    for l in open(f'analysis/{n}.log', errors='replace'):
        m = re.match(r'\[ *([\d.]+)\].*look: turn (\S+) .* dt (\S+) .*at (\S+) (\S+) (\S+) heading', l)
        if m: rows.append([float(x) for x in m.groups()])
        m = re.match(r'\[ *([\d.]+)\].*perf: ([\d.]+) fps', l)
        if m and 10 < float(m[1]) < 17: fps.append(float(m[2]))
    at = lambda t: min(rows, key=lambda r: abs(r[0] - t))
    d = lambda a, b: sum((x - y) ** 2 for x, y in zip(at(a)[3:], at(b)[3:])) ** .5
    print(n, f'fps {min(fps)}-{max(fps)}', f'walk 2 s {d(9.8, 12.9):.0f}', f'strafe 1 s {d(19.8, 22):.0f}')
