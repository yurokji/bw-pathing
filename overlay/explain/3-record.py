import os,subprocess,sys,time
W=os.path.abspath('overlay/bench-out/explain/rec2'); C={'one':(0,''),'stuck':(0,'stuck:24'),'all':(0,'all:48'),'flow':(1,'')}
def go(k,rep):
    m,rc=C[k]; d='%s/%s'%(W,k); os.makedirs(d,exist_ok=True); e=dict(os.environ,FLOWBENCH_SEED_ONLY='1',FLOWBENCH_LOG='%s/log%d.txt'%(d,rep)); e.pop('FLOWBENCH_RECLICK',None)
    if rc: e['FLOWBENCH_RECLICK']=rc
    a=[W+'/fb.exe','bwapi-run','bwapi-run/maps','--maps','(4)Lost Temple.scm','--scen','eight96','--seeds','2','--modes',str(m),'--csv','%s/r%d.csv'%(d,rep)]
    if rep==0: a+=['--trace',d]
    subprocess.run(a,env=e,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
t=time.time()
for rep in range(4):
    for k in C: go(k,rep)
print('%.0fs'%(time.time()-t))
