// A home base on flat ground: a nexus, a mineral line, a gas building and the
// workers. The scarab's rules are the engine's (see model.js); way finding is
// the shortest way round the buildings. node base.js prints the survival rates.
const VS=16,VP=4.92,TICK=9,LOOK=120,NEAR=256,LIFE=720,KILL=40;
const NEX={x:0,y:0,w:57,h:40},GAS={x:20,y:-215,w:49,h:33};
const MIN=[[-196,-112],[-228,-80],[-196,-48],[-236,-16],[-204,16],[-236,48],[-196,80],[-220,112]].map(([x,y])=>({x,y,w:32,h:16}));
const WALL=[NEX,GAS,...MIN];
const dist=(a,b)=>Math.hypot(a.x-b.x,a.y-b.y);
// Gap between the two boxes (scarab 2, worker 11), whole pixels as the engine has them.
const boxGap=(s,w)=>Math.floor(Math.hypot(Math.max(0,Math.abs(s.x-w.x)-14),Math.max(0,Math.abs(s.y-w.y)-14)));
const inside=(p,o,r)=>Math.abs(p.x-o.x)<o.w+r-.01&&Math.abs(p.y-o.y)<o.h+r-.01;
function crosses(a,b,o,r){let t0=0,t1=1;for(const [p,d,c,e] of [[a.x,b.x-a.x,o.x,o.w+r-.5],[a.y,b.y-a.y,o.y,o.h+r-.5]]){if(Math.abs(d)<1e-9){if(Math.abs(p-c)>=e)return false;continue}let u=(c-e-p)/d,v=(c+e-p)/d;if(u>v)[u,v]=[v,u];t0=Math.max(t0,u);t1=Math.min(t1,v)}return t0<t1-1e-9}
const free=(p,r)=>!WALL.some(o=>inside(p,o,r));
function pushOut(p,r){for(let k=0;k<6;k++){const o=WALL.find(o=>inside(p,o,r));if(!o)return p;const l=p.x-(o.x-o.w-r),R=o.x+o.w+r-p.x,t=p.y-(o.y-o.h-r),b=o.y+o.h+r-p.y,m=Math.min(l,R,t,b);p=m===R?{x:o.x+o.w+r,y:p.y}:m===l?{x:o.x-o.w-r,y:p.y}:m===t?{x:p.x,y:o.y-o.h-r}:{x:p.x,y:o.y+o.h+r}}return p}
const nodes={};
function graph(r){if(nodes[r])return nodes[r];const n=[];for(const o of WALL)for(const i of [-1,1])for(const j of [-1,1]){const p={x:o.x+i*(o.w+r),y:o.y+j*(o.h+r)};if(free(p,r))n.push(p)}return nodes[r]=n}
const clear=(a,b,r)=>!WALL.some(o=>crosses(a,b,o,r));
// The next corner to walk to on the shortest way from a to b.
function next(a,b,r){if(clear(a,b,r))return b;const n=[...graph(r),b],D=n.map(p=>clear(a,p,r)?dist(a,p):1e9),F=n.map((_,i)=>i),done=[];
 for(;;){let k=-1;n.forEach((_,i)=>{if(!done[i]&&D[i]<1e9&&(k<0||D[i]<D[k]))k=i});if(k<0)return b;if(k===n.length-1)return n[F[k]];done[k]=1;n.forEach((p,i)=>{if(!done[i]&&D[k]+dist(n[k],p)<D[i]&&clear(n[k],p,r)){D[i]=D[k]+dist(n[k],p);F[i]=F[k]}})}}
function step(p,goal,v,r){let left=v;for(let i=0;i<4&&left>.01;i++){const q=next(p,goal,r),d=dist(p,q);if(d<1e-6)break;const m=Math.min(d,left);p={x:p.x+(q.x-p.x)/d*m,y:p.y+(q.y-p.y)/d*m};left-=m}return p}
// o: start (scarab), workers [{x,y,plan}], eye (looks every frame), hop (takes a new target when it loses one), phase.
// Plans are functions (worker, frame, world) => a place to walk to, or null to stand.
function fight(o){let s={...o.start},goal=null,timer=0,hits=[],log=[];const W=o.workers.map((w,i)=>({...w,id:i,vx:0,vy:0,in:false,dead:false}));let tgt=W[o.target||0];
 const boom=f=>{hits=W.filter(w=>!w.in&&!w.dead&&boxGap(s,w)<=KILL).map(w=>w.id);hits.forEach(i=>W[i].dead=true);return{end:f,hits,log,at:{...s},main:hits.includes(o.target||0)}};
 for(let f=0;f<LIFE;f++){
  if(tgt&&tgt.in){tgt=null;if(o.hop){const c=W.filter(w=>!w.in&&!w.dead).sort((a,b)=>dist(a,s)-dist(b,s));tgt=c[0]||null;timer=0}}
  const look=o.eye||(f+(o.phase||0))%TICK===0||f===0;
  if(look){if(tgt){if(f&&boxGap(s,tgt)<=10){log.push(snap(1));return boom(f)}
    const mv=tgt.vx||tgt.vy,d=dist(s,tgt);
    if(mv&&d<=NEAR){const t=o.eye?0:Math.floor(d/(VS*2));goal=pushOut({x:tgt.x+tgt.vx*t,y:tgt.y+tgt.vy*t},2);if(!timer)timer=LOOK}
    else if(!timer||!goal||o.eye){goal={x:tgt.x,y:tgt.y};timer=LOOK}}
   else if(dist(s,goal)<1){log.push(snap(1));return boom(f)}}
  log.push(snap(look));
  if(timer)timer--;
  s=step(s,goal,VS,2);
  for(const w of W){if(w.in||w.dead)continue;const g=w.plan&&w.plan(w,f,{s,tgt,W});const p=g?step(w,g,VP,11):w;w.vx=p.x-w.x;w.vy=p.y-w.y;w.x=p.x;w.y=p.y;if(g&&g.enter&&dist(w,g)<1)w.in=true}}
 return{end:-1,hits,log,at:s,main:false};
 function snap(look){return{s:{...s},goal:goal&&{...goal},look:!!look,tgt:tgt?tgt.id:-1,W:W.map(w=>({x:w.x,y:w.y,in:w.in,mv:!!(w.vx||w.vy),vx:w.vx,vy:w.vy}))}}}
// Laps round the nexus: `n` clicks on an oval, starting from where the worker is.
function laps(n,rx=104,ry=88){let at=-1;return w=>{const P=i=>({x:Math.cos(i/n*6.2832)*rx,y:Math.sin(i/n*6.2832)*ry});if(at<0)at=Math.ceil(Math.atan2(w.y/ry,w.x/rx)/6.2832*n+.5);if(dist(w,P(at))<8)at++;return P(at)}}
const DOOR={x:GAS.x,y:GAS.y+GAS.h+11,enter:true};
const toGas=()=>()=>DOOR;
const mine=(k)=>{const m=MIN[k%8],a={x:m.x+m.w+11,y:m.y},b={x:-NEX.w-11,y:Math.max(-30,Math.min(30,m.y*.4))};let go=k%2,rest=0;return w=>{const g=go?a:b;if(dist(w,g)<1){if(go&&rest++<75)return null;rest=0;go=1-go}return g}};
if(typeof module!=='undefined')module.exports={VS,VP,KILL,NEX,GAS,MIN,DOOR,dist,free,fight,laps,toGas,mine,step,boxGap};
if(typeof module!=='undefined'&&require.main===module){
 let z=5;const R=()=>(z=(z*1103515245+12345)&0x7fffffff,(z>>8)/0x7fffff);
 const near=(p,lo,hi)=>{for(;;){const a=R()*6.283,d=lo+R()*(hi-lo),q={x:p.x+Math.cos(a)*d,y:p.y+Math.sin(a)*d};if(free(q,16))return q}};
 const N=+process.argv[2]||150,pc=x=>Math.round(x/N*100)+'%';
 for(const eye of [0,1])for(const n of [4,6,8,12,16]){z=5;let k=0;for(let i=0;i<N;i++){const a=R()*6.283,w={x:Math.cos(a)*104,y:Math.sin(a)*88,plan:laps(n)};if(!fight({start:near(w,80,256),workers:[w],eye,phase:Math.floor(R()*9)}).main)k++}console.log('round nexus, eye',eye,'clicks',n,'survive',pc(k))}
 for(const eye of [0,1])for(const g of [30,60,90,120,160]){let k=0,n=0,ok=0;z=5;for(let i=0;i<N;i++){const a=.3+R()*2.5,w={x:DOOR.x+Math.cos(a)*g,y:DOOR.y+Math.sin(a)*g,plan:toGas()};if(!free(w,11)){continue}n++;const s=near(w,80,256),r=fight({start:s,workers:[w],eye,phase:Math.floor(R()*9)});const live=!r.main;if(live)k++;const th=(dist(s,w)-23)/(VS-VP)>g/VP;if(th===live)ok++}console.log('gas at',g,'eye',eye,'survive',Math.round(k/n*100)+'%','simple rule right',Math.round(ok/n*100)+'%')}
 const crew=(n)=>Array.from({length:n},(_,k)=>{const m=MIN[k%8];const t=R();return{x:-NEX.w-11+(m.x+m.w+11+NEX.w+11)*t,y:m.y*(.4+.6*t),plan:mine(k)}});
 for(const plan of ['mine','scatter','decoy']){z=5;let dead=0,none=0;for(let i=0;i<N;i++){const W=crew(16),t={x:DOOR.x-20+R()*40,y:DOOR.y+30,plan:toGas()},s=near({x:60,y:-120},60,200);
   const T={x:-120,y:0};let bait=-1;const all=[t,...W];
   if(plan==='scatter')W.forEach(w=>{const a=Math.atan2(w.y-T.y,w.x-T.x+1);w.plan=()=>({x:w.x+Math.cos(a)*400,y:w.y+Math.sin(a)*400})});
   if(plan==='decoy')W.forEach((w,k)=>{const m=w.plan;w.plan=(u,f,x)=>x.tgt&&x.tgt.id===k+1?{x:-330,y:-190}:m(u)});
   const r=fight({start:s,workers:all,eye:1,hop:1});dead+=r.hits.length;if(!r.hits.length)none++}console.log('hop',plan,'dead per scarab',(dead/N).toFixed(2),'none',pc(none))}
}
