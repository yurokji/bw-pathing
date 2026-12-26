# toy model, not the game: does "private vision arrives late + rollback" give the same battle as lockstep?
import random, copy
SIGHT=8; CD=12
def step(own, foes, f, orders):
    """own units move by orders; every foe in reach hits the nearest own unit; own hits nearest seen foe"""
    for i,u in enumerate(own):
        if (f,i) in orders: u[2],u[3]=orders[(f,i)]
        if u[4]<=0: continue
        near=[g for g in foes if g[2]>0 and dist(u,g)<=4]
        if near: u[5]+=1                      # stands and fights, as an attack-move does
        elif f%3==0:
            u[0]+=(u[2]>u[0])-(u[2]<u[0]); u[1]+=(u[3]>u[1])-(u[3]<u[1])
    for g in foes:
        if g[2]>0 and (f+g[4])%CD==0:
            alive=[u for u in own if u[4]>0 and dist(u,g)<=g[3]]
            if alive: min(alive,key=lambda u:(dist(u,g),u[0],u[1]))[4]-=10
def dist(a,b): return max(abs(a[0]-b[0]),abs(a[1]-b[1]))
def foes_at(seed,rng_,f):                     # foes walk scripted patrols: [x,y,hp,range,phase]
    r=random.Random(seed); out=[]
    for k in range(6):
        cx,cy,p,q=r.randrange(10,54),r.randrange(10,54),r.randrange(4,14),r.randrange(60,200)
        t=(f+k*17)%q; t=min(t,q-t)*2/q
        out.append([cx+int(p*t),cy,100,rng_[k],k])
    return out
def game(seed,rtt,mode,ranges,ask_attackers=False,T=1500):
    r=random.Random(seed*7+1)
    own=[[r.randrange(4,20),r.randrange(4,60),0,0,200,0] for _ in range(6)]
    for u in own:u[2],u[3]=u[0],u[1]
    orders={(f,i):(r.randrange(2,62),r.randrange(2,62)) for f in range(5,T,90) for i in range(6)}
    F=[foes_at(seed,ranges,f) for f in range(T)]
    truth=[copy.deepcopy(own)]
    for f in range(T):
        s=copy.deepcopy(truth[-1]); step(s,F[f],f,orders); truth.append(s)
    def seen(state,f): return [g for g in F[f] if any(u[4]>0 and (dist(u,g)<=SIGHT or ask_attackers and dist(u,g)<=g[3]) for u in state)]
    mine=[copy.deepcopy(own)]; used=[]; rolls=0; resim=0; deepest=0
    for f in range(T):
        a=f-rtt                                # the answer about frame a has just come back
        if a>=0:
            real=seen(mine[a],a)
            if mode=="rollback" and real!=used[a]:
                rolls+=1; used[a]=real; deepest=max(deepest,f-a)
                for k in range(a,f):
                    if k>a: used[k]=[F[a][g[4]][:] for g in real]  # guess: they stay as last seen
                    s=copy.deepcopy(mine[k]); step(s,used[k],k,orders); mine[k+1]=s; resim+=1
            guess=[g[:] for g in real]
        else: guess=[]
        used.append(guess); s=copy.deepcopy(mine[-1]); step(s,guess,f,orders); mine.append(s)
    n=T-rtt
    bad=next((k for k in range(n) if mine[k]!=truth[k]),None)
    return bad,rolls,resim/T,deepest
near=[4]*6; tank=[4,4,4,4,12,12]
for name,mode,ranges,ask in (("late answers, no rollback","late",near,False),("rollback","rollback",near,False),("rollback, 2 siege tanks (range 12 > sight 8)","rollback",tank,False),("rollback, tanks, shooters also revealed","rollback",tank,True)):
    for rtt in ((2,5,10) if ranges is near else (5,)):
        res=[game(s,rtt,mode,ranges,ask) for s in range(12)]
        same=sum(x[0] is None for x in res)
        print(f"{name:46s} round trip {rtt:2d} frames: same battle {same}/12, rollbacks/game {sum(x[1] for x in res)/12:.0f}, extra frames computed per frame {sum(x[2] for x in res)/12:.2f}")
