"""Input script that starts a level from the game's level list (SWAT_ANY_LEVEL=1), then plays: 9 steps a play action.
usage: level_script.py <row in the list, 0 first> <out file> [play: walk|idle]"""
import sys
row,out,play=int(sys.argv[1]),sys.argv[2],(sys.argv+['walk'])[3]
s=['6 6.3 START']+[f'{t} {t+.3:.1f} A' for t in range(9,28,3)]          # menus, a new profile, the first mission: the list at 28 s
t=31.0
for i in range(row): s.append(f'{t:.1f} {t+.15:.2f} DOWN'); t+=.4
s.append(f'{t:.1f} {t+.3:.1f} A'); t+=4
for i in range(4): s.append(f'{t:.1f} {t+.3:.1f} START' if i==0 else f'{t:.1f} {t+.3:.1f} A'); t+=1.5
if play=='walk':
    t=49.0
    for a,d in (('LS_UP',2.5),('RS_LEFT',.5),('RT',1.0),('RS_RIGHT',1.0),('LS_UP',2),('RT',1.0),('Y',.3),('RT',1),('LS_UP',2)): s.append(f'{t:.1f} {t+d:.1f} {a}'); t+=d+.4
open(out,'w').write('\n'.join(s)+'\n')
