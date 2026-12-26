"""Plays a test copy with a scripted pad and prints the player's health and two weapons (type:ammo/magazine) as they change.
usage: player.py <slot> <level> <script file, or its lines with ; between> <seconds> [setting=value,...]
Run test.sh with the same SLOT once after a build: it makes the copy in out/sweep/<slot>."""
import os, re, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import live
TABLES = [struct.pack('<I', v) for v in (0x28AA68, 0x2997C0, 0x299A88, 0x29B6F8)]  # the player's classes
slot, level, script, secs = sys.argv[1:5]
if os.path.exists(script): script = open(script).read()
toml = os.path.join(live.ROOT, 'out', 'sweep', slot, 'settings.toml')
text = re.sub(r'(?m)^cheat_.*\n?', '', open(toml).read()).rstrip('\n') + '\n'
open(toml, 'w').write(text + ''.join(s.replace('=', ' = ') + '\n' for s in (sys.argv[5:] or [''])[0].split(',') if s))
p = live.start(slot, level, script.replace(';', '\n'))
t = time.time(); player = 0; last = None; low = 1e9; every = float(os.environ.get('EVERY', 0.1))
u = lambda a: struct.unpack('<I', live.rd(p, a, 4))[0]
f = lambda a: struct.unpack('<f', live.rd(p, a, 4))[0]
SHOTS = (0x2DCEE8, 0x2DCFD8, 0x2DD050, 0x2DD140, 0x2DD230, 0x2DD2A8)
try:
    while time.time() - t < float(secs) and p.poll() is None:
        now = time.time() - t
        if now < 8: time.sleep(0.2); continue
        if not player or live.rd(p, player, 4) not in TABLES:
            player = 0
            for va, b in live.snap(p).items():
                for table in TABLES:
                    o = b.find(table)
                    while o >= 0:
                        if va + o > 0x300000 and not (va + o) % 4 and u(va + o + 0x544) == 0: player = va + o
                        o = b.find(table, o + 1)
            if not player: time.sleep(0.5); continue
            print(f'{now:6.1f} player at {player:X}')
        weapons = [player + 0x910 + i * 0x4C for i in range(2)]
        now_is = (round(f(player + 0x130)), live.rd(p, player + 0x724, 1)[0], ' '.join('%d:%d/%d kind %d' % (u(w), u(w + 4), u(w + 8), u(w + 0x38)) for w in weapons),
                  live.rd(p, 0x2EB904, 3).hex(), tuple(round(f(a), 4) for a in SHOTS))
        low = min(low, now_is[0])
        if now_is != last:
            print('%6.1f health %d marked %d weapons %s flags %s times %s' % (now, *now_is[:4], now_is[4] if not last or last[4] != now_is[4] else ''))
            last = now_is
        time.sleep(every)
    print('ended' if p.poll() is not None else 'still running', 'lowest health', low)
finally: p.kill()
