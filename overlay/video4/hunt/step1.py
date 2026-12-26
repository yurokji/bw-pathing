import sys; sys.path.insert(0,sys.argv[1])
from proc import Game
import random
g=Game(); rnd=random.Random(5)
regs=[r for r in g.maps("rw")]
def snap(): return b"".join(g.read(a,b-a) for a,b,_,_ in regs)
addr=[]; 
for a,b,_,n in regs: addr.append((a,b-a,n))
def where(i):
    for a,l,n in addr:
        if i<l: return a+i,n or "(anonymous)"
        i-=l
first={}; cand=None
print("writable memory:",sum(l for _,l,_ in addr),"bytes")
for t in range(14):
    if rnd.random()<.5 or t<2 and t%2: x,y=rnd.randrange(36,48),rnd.randrange(5,14)
    else: x,y=rnd.randrange(2,24),rnd.randrange(3,20)
    g.cmd(f"go {x} {y}"); g.cmd(f"run {rnd.randrange(420,560)}")
    vis=g.enemy(); s=snap()
    if cand is None: cand=range(len(s))
    if vis not in first: first[vis]=s; 
    ref=first[vis]; oth=first.get(not vis)
    cand=[i for i in cand if s[i]==ref[i] and (oth is None or s[i]!=oth[i])]
    print(f"look {t+1:2d}: enemy {'on screen' if vis else 'hidden   '}  bytes still matching: {len(cand)}")
g.cmd("go 4 12"); g.cmd("run 600"); assert not g.enemy()
print("now hidden. overwrite each survivor with its 'visible' value and look at the screen:")
import collections
miss=collections.Counter()
for i in cand:
    a,n=where(i); old=g.read(a,1); g.write(a,first[True][i:i+1]); hit=g.enemy(); g.write(a,old)
    if hit: print(f"  {a:#x} {n[-12:]:12s} hidden={first[False][i]:#04x} visible={first[True][i]:#04x}  -> ENEMY APPEARS")
    else: miss[n[-12:]]+=1
print("  no effect:",dict(miss))
g.p.kill()
