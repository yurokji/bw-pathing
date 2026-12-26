import sys,re,subprocess,threading,time; sys.path.insert(0,sys.argv[1])
from proc import Game
def find(g,seed=5):
    """step 1 without the printing: returns the address of the one byte that switches the enemy on"""
    import random; rnd=random.Random(seed); regs=g.maps("rw"); first={}; cand=None
    snap=lambda: b"".join(g.read(a,b-a) for a,b,_,_ in regs)
    for t in range(14):
        near=(rnd.random()<.5) if t>1 else t==1
        g.cmd(f"go {rnd.randrange(36,48) if near else rnd.randrange(2,24)} {rnd.randrange(5,14)}"); g.cmd(f"run {rnd.randrange(420,560)}")
        v=g.enemy(); s=snap(); cand=cand or range(len(s)); first.setdefault(v,s); o=first.get(not v)
        cand=[i for i in cand if s[i]==first[v][i] and (o is None or s[i]!=o[i])]
    g.cmd("go 4 12"); g.cmd("run 600"); assert not g.enemy()
    for i in cand:
        j=i
        for a,b,_,_ in regs:
            if j<b-a: a+=j; break
            j-=b-a
        old=g.read(a,1); g.write(a,first[True][i:i+1]); hit=g.enemy(); g.write(a,old)
        if hit: return a
if __name__=="__main__":
    g=Game(); a=find(g); base=g.base(); print(f"switch byte {a:#x}, program loaded at {base:#x}")
    gdb=subprocess.Popen(["gdb","-q","-nx","-batch","-p",str(g.pid),"-ex",f"rwatch *(unsigned char*){a:#x}","-ex","continue","-ex","info registers rip","-ex","x/12i $rip-24","-ex","delete","-ex","detach"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    time.sleep(3); g.cmd("look")                       # the player simply looks at the screen
    out=gdb.communicate(timeout=40)[0]
    print("\n".join(l for l in out.splitlines() if re.search(r"watchpoint|Value|rip|=>|0x.*:\t",l)))
    m=re.search(r"rip\s+(0x[0-9a-f]+)",out)
    if m: print("offset in file image:",hex(int(m[1],16)-base))
    g.p.kill()
