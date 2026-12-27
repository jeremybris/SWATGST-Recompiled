"""An input script that walks, looks and shoots about in a level. usage: roam.py <seconds> <seed>"""
import random, sys
end = float(sys.argv[1]); r = random.Random(sys.argv[2])
print('9 9.3 START'); print('14 14.2 B')   # begins the level; B leaves the pause menu when that press opened it
t = 15.0
while t < end:
    d = r.uniform(.8, 3.5)
    print(f'{t:.2f} {t + d:.2f} LS_{r.choice(["UP"] * 5 + ["LEFT", "RIGHT", "DOWN"])}')
    if r.random() < .6: a = t + r.uniform(0, d / 2); print(f'{a:.2f} {a + r.uniform(.2, .9):.2f} RS_{r.choice(["LEFT", "RIGHT"] * 3 + ["UP", "DOWN"])}')
    if r.random() < .7: a = t + r.uniform(0, d); print(f'{a:.2f} {a + r.uniform(.2, 1.2):.2f} RT')
    if r.random() < .5: a = t + r.uniform(0, d); print(f'{a:.2f} {a + .2:.2f} {r.choice(["A", "A", "A", "X", "Y", "Y", "WHITE", "BLACK", "LT", "LT"])}')
    t += d
