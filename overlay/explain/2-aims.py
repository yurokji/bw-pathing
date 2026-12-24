import os,subprocess,re,json,struct,base64,math,time,collections
from concurrent.futures import ThreadPoolExecutor
W='overlay/bench-out/explain/'; E=os.path.abspath(W+'rec/fb.exe')
rx=re.compile(r'u=\d+ og=\d f=(\d+) .*?pos=(-?\d+),(-?\d+).*?stall=(\d+) .*?aim=(-?\d+),(-?\d+) .*?ch=(\S+?),(\S+)')
def one(i):
    p=W+'rec/all/%d.txt'%i
    if not os.path.exists(p):
        r=subprocess.run([E,'bwapi-run','bwapi-run/maps','--maps','(4)Lost Temple.scm','--scen','eight96','--seeds','2','--modes','1'],env=dict(os.environ,FLOWBENCH_SEED_ONLY='1',FLOWBENCH_DBG_UNIT=str(i),FLOWBENCH_DBG_FRAMES='8,2200'),stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,text=True,errors='replace')
        out=[]
        for l in r.stderr.splitlines():
            m=rx.match(l)
            if m and (int(m[1])-2)%8==0: out.append(' '.join(m.groups()))
        open(p,'w').write('\n'.join(out))
    return [[float(v) for v in l.split()] for l in open(p)]
t=time.time()
with ThreadPoolExecutor(5) as ex: A=list(ex.map(one,range(96)))
P=collections.defaultdict(dict)
for l in open(W+'rec/t1/_4_Lost_Temple.scm.eight96.m1.s1.txt'):
    r=list(map(int,l.split())); P[r[1]][r[0]]=(r[2],r[3])
n=276; b=bytearray(); ok=bad=0
for i,L in enumerate(A):
    row=[(-1,-1,0,0)]*n
    for f,x,y,st,ax,ay,cx,cy in L:
        k=int(f-2)//8
        if P[i].get(int(f)-2)==(x,y): ok+=1
        else: bad+=1
        if 0<=k<n: row[k]=(int(ax),int(ay),0 if cx==0 and cy==0 else 1+round(math.atan2(cy,cx)/(2*math.pi)*254)%254,1 if st>30 else 0)
    for q in row: b+=struct.pack('<hhBB',*q)
print('%.0fs'%(time.time()-t),'samples',ok,'mismatch',bad,'units without any',sum(not L for L in A))
J=json.load(open(W+'rec.json')); J['flow'].pop('aim',None); J['flow']['aims']=base64.b64encode(b).decode()
with open(W+'rec.json','w') as h: h.write('{'+',\n'.join('"%s":%s'%(k,json.dumps(v,separators=(',',':'))) for k,v in J.items())+'}')
print(os.path.getsize(W+'rec.json'))
