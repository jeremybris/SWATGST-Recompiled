"""Lists the stutters of runs with XBE_PERF=1: frames held back for a shader, and frames that came late.
usage: python -P tools/stutters.py analysis/a.log ... [--from 6] [--over 42]   (seconds, ms)"""
import re, sys
args = sys.argv[1:]
opt = lambda n, d: float(args[args.index(n) + 1]) if n in args else d
lo, over = opt('--from', 6), opt('--over', 42)
for path in [a for a in args if a.endswith('.log')]:
    held, spans, late, title, total, frames = [], [], [], [], 0, 0
    for line in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'\[ *([\d.]+)\].*?(late frame|late title frame): ([\d.]+) ms(.*)', line)
        if not m or float(m[1]) < lo: continue
        t, ms = float(m[1]), float(m[3])
        if m[2] == 'late title frame':
            if ms > over: title.append((t, ms, m[4].strip(' |')))
            continue
        if 'NOT SHOWN' in line:
            if held and t - held[-1][0] < 0.2: held.append((t, ms))
            else: held = [(t, ms)]; spans.append(held)
        else:
            held = []
            if ms > over: late.append((t, ms, m[4].strip(' |')))
    print(f'== {path}: {len(spans)} freezes for shaders, {sum(len(s) for s in spans)} frames, longest {max([sum(x[1] for x in s) for s in spans] or [0]):.0f} ms; '
          f'{len(late)} late renders, {len(title)} late title frames over {over:.0f} ms')
    for s in spans: print(f'  {s[0][0]:7.2f} s  frozen {len(s)} frames, {sum(x[1] for x in s):.0f} ms more')
    for t, ms, rest in late: print(f'  {t:7.2f} s  render {ms:.0f} ms  {rest[:230]}')
    for t, ms, rest in title: print(f'  {t:7.2f} s  title  {ms:.0f} ms  {rest[:120]}')
