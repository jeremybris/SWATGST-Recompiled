# How even the frames came on screen in runs with XBE_PERF=1: python -P tools/frametimes.py analysis/a.log ... [--from 9] [--to 38]
import re, statistics, sys
args = sys.argv[1:]
opt = lambda n, d: float(args[args.index(n) + 1]) if n in args else d
lo, hi = opt('--from', 9), opt('--to', 38)
for path in [a for a in args if a.endswith('.log')]:
    ms, late, title, held = [], 0, 0, 0
    for line in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'\[ *([\d.]+)\]', line)
        if not m or not lo <= float(m[1]) <= hi: continue
        late += 'late frame:' in line; title += 'late title' in line; held += 'NOT SHOWN' in line
        if 'on screen for' in line:
            for a, n in re.findall(r'(\d+)ms x(\d+)', line): ms += [int(a)] * int(n)
    if not ms: print(path, 'no frames'); continue
    ms.sort(); jump = statistics.median(ms)
    print(f'{path}: {len(ms)} frames, mean {statistics.mean(ms):.1f} ms, spread {statistics.pstdev(ms):.2f}, '
          f'within 2 ms of the median {100 * sum(abs(x - jump) <= 2 for x in ms) / len(ms):.0f}%, over 1.4x {sum(x > 1.4 * jump for x in ms)}, '
          f'late renders {late}, late title {title}, not shown {held}')
