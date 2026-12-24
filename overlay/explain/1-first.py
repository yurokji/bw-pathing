import base64,json,re,struct,collections
W='overlay/bench-out/explain/'; K=int(open(W+'rec/k.txt').read())
def load(m):
    U=collections.defaultdict(list)
    for l in open(W+'rec/t%d/_4_Lost_Temple.scm.eight96.m%d.s1.txt'%(m,m)):
        r=list(map(int,l.split())); U[r[1]].append(r)
    return [U[i] for i in range(len(U))]
b64=lambda b:base64.b64encode(bytes(b)).decode()
def track(U,every,end):
    out=bytearray(); n=0
    for v in U:
        s=[(r[2],r[3]) for r in v if r[0]%every==0 and r[0]<=end]; n=len(s); out+=struct.pack('<hh',*s[0])
        for a,b in zip(s,s[1:]):
            dx,dy=b[0]-a[0],b[1]-a[1]; assert abs(dx)<128 and abs(dy)<128,(dx,dy); out+=struct.pack('bb',dx,dy)
    return {'every':every,'n':n,'d':b64(out)}
A,B=load(0),load(1)
last=max(v[-1][6] for v in A); end=(last//16+2)*16
o=track(A,16,end); o['arr']=[v[-1][6] for v in A]
f=track(B,8,2200); f['arr']=[v[-1][6] for v in B]
f['slot']=[]
for v in B:
    e=[];p=(-1,-1)
    for r in v:
        s=(r[10],r[11])
        if s!=p: e.append([r[0],*s]); p=s
    f['slot'].append(e)
# the followed unit: aim and chosen direction, every 4th frame
pos={r[0]:(r[2],r[3]) for r in B[K]}
D=[]
for l in open(W+'rec/dbg.txt'):
    m=re.match(r'u=\d+ og=\d f=(\d+) .*?pos=(-?\d+),(-?\d+).*?ph=(-?\d+) stall=(\d+) .*?aim=(-?\d+),(-?\d+) .*?ch=(\S+?),(\S+)',l)
    if m: D.append([int(m[1]),int(m[2]),int(m[3]),int(m[4]),int(m[5]),int(m[6]),int(m[7]),float(m[8]),float(m[9])])
best=max(range(-4,12),key=lambda off:sum(pos.get(d[0]-off)==(d[1],d[2]) for d in D)); hit=sum(pos.get(d[0]-best)==(d[1],d[2]) for d in D); tot=sum((d[0]-best) in pos for d in D)
print('offset',best,'match',hit,'of',tot,'phases',collections.Counter(d[3] for d in D))
f['pick']=K; f['aim']=[[d[0]-best,d[5],d[6],round(d[7],2),round(d[8],2),d[4]] for d in D if (d[0]-best)%4==0]
print('aim samples',len(f['aim']),f['aim'][0],f['aim'][-1])
# the ground: what a dragoon can stand on (cells hidden by a unit in one picture are read from the other)
S=[];cur=None
for l in open(W+'rec/snap.txt',errors='replace'):
    l=l.rstrip('\n')
    if l.startswith('snap frame'): cur=[]; S.append(cur)
    elif cur is not None and len(l)==512 and len(cur)<512: cur.append(l)
print([len(s) for s in S])
bits=bytearray(512*512//8); unk=0
for y in range(512):
    for x in range(512):
        c=[s[y][x] for s in S]; st='.' in c
        if not st and '#' not in c: st=True; unk+=1
        if st: bits[(y*512+x)>>3]|=1<<(x&7)
print('unknown cells',unk,'open',sum(bin(b).count('1') for b in bits))
xs=[r[2] for v in A+B for r in v if r[0]<=end]; ys=[r[3] for v in A+B for r in v if r[0]<=end]; print('range',min(xs),max(xs),min(ys),max(ys))
J={'grid':b64(bits),'goal':[3808,912],'orig':o,'flow':f}
with open(W+'rec.json','w') as h: h.write('{'+',\n'.join('"%s":%s'%(k,json.dumps(v,separators=(',',':'))) for k,v in J.items())+'}')
import os; print(os.path.getsize(W+'rec.json'),'orig last',last,'flow last',max(f['arr']),'arrived',sum(a>=0 for a in o['arr']),sum(a>=0 for a in f['arr']))
ev=[r[0] for r in B[K] if r[9]>10]; print('stalls of the followed unit',ev[:3],ev[-3:])
for t in range(100,2100,100): print(t,'flow arrived',sum(0<=a<=t for a in f['arr']),'orig',sum(0<=a<=t for a in o['arr']),end=' | ')
