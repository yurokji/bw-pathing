import base64,json,struct,collections,glob,csv,math,statistics,os
W='overlay/bench-out/explain/'; b64=lambda b:base64.b64encode(bytes(b)).decode()
old=json.load(open(W+'rec.json')); S=[]
def run(k):
    U=collections.defaultdict(dict); arr={}
    for l in open(glob.glob(W+'rec2/%s/*.s1.txt'%k)[0]):
        r=l.split(); u=int(r[1]); U[u][int(r[0])]=(int(r[2]),int(r[3])); arr[u]=int(r[6])
    N=len(U); last=max(arr.values()); n=last//8+9; out=bytearray(); assert N==96 and min(arr.values())>=0
    pos=[[U[u].get(8*j) or U[u][max(U[u])] for j in range(n)] for u in range(N)]
    for v in pos:
        out+=struct.pack('<hh',*v[0])
        for a,b in zip(v,v[1:]): out+=struct.pack('bb',b[0]-a[0],b[1]-a[1])
    F=[];P=bytearray();np=0;C=[];route={}
    for l in open(W+'rec2/%s/log0.txt'%k):
        t=l.split()
        if t[0]=='F': F.append(t)
        elif t[0]=='C': C.append(list(map(int,t[1:])))
        else:
            a,b=l.split(';'); a=a.split(); u=int(a[2]); s=[tuple(map(int,q.split(','))) for q in b.split()]
            if u not in route: route[u]=[list(map(int,q.split(','))) for q in a[3:]]
            P+=struct.pack('<hhh',int(a[1]),u,len(s))+b''.join(struct.pack('<hh',*q) for q in s); np+=1
    M=[[float(l.split()[7]) for l in open(p) if l[0]=='F'] for p in sorted(glob.glob(W+'rec2/%s/log*.txt'%k))]
    D=[[b-a for a,b in zip([0]+m,m)] for m in M]; per=[statistics.median(q) for q in zip(*D)]; cum=[];s=0
    for x in per: s+=x; cum.append(s)
    work=[[int(F[min(j*8,len(F)-1)][q]) for j in range(n)] for q in (2,3,5,6)]; ms=[round(cum[min(j*8,len(cum)-1)],1) for j in range(n)]
    stuck=dist=0
    for u in range(N):
        a=arr[u]
        for f in range(8,a+1,8): dist+=math.dist(U[u][f-8],U[u][f])
        for f in range(32,a+1,8): stuck+=8*(math.dist(U[u][f-24],U[u][f])<30)
    cnt=collections.Counter(u for c in C for u in c[1:]); rounds=len({c[0] for c in C})
    st=dict(last=last,mean=round(sum(arr.values())/N,1),stuck=stuck,dist=round(dist),rounds=rounds,cmds=int(F[-1][2]),maxagain=max(cnt.values(),default=0),avgagain=round(sum(cnt.values())/N,1),finds=int(F[-1][3]),nodes=int(F[-1][4]),fields=int(F[-1][5]),locals=int(F[-1][6]),ms=round(cum[-1],1),msmax=round(max(per),2),spread=[round(m[-1],1) for m in M])
    print(k,st,'paths',np)
    return dict(every=8,n=n,d=b64(out),arr=[arr[u] for u in range(N)],again=C,work=dict(cmds=work[0],finds=[a+b+c for a,b,c in zip(*work[1:])],ms=ms),stat=st,way=b64(P) if np else '',route=[route.get(u,[]) for u in range(N)] if np else [])
A={}
for k in ('one','stuck','all'):
    A[k]=run(k); json.dump(A[k],open(W+'orig-%s.json'%k,'w'),separators=(',',':'))
f=run('flow'); f['slot']=old['flow']['slot']; f['aims']=old['flow']['aims']; f['aimn']=276
print('aims bytes',len(base64.b64decode(f['aims'])),96*276*6)
json.dump(dict(grid=old['grid'],goal=old['goal'],flow=f,stats={**{k:A[k]['stat'] for k in A},'flow':f['stat']}),open(W+'flow.json','w'),separators=(',',':'))
for p in ('flow','orig-one','orig-stuck','orig-all'): print(p,os.path.getsize(W+p+'.json'))
