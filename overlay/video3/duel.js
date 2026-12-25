// A scarab that looks every frame but cannot turn faster than VS/R per frame, against a worker that reacts.
const {gap,VP}=require('./model.js');
const crit=(vs,l)=>{const m=VP/vs;return l/(Math.sqrt(1-m*m)+m*Math.asin(m)-1)};
function duel(o){const {R,vs=16,d,b,plan,trig=0,ang=90,max=720,delay=0,lead=true}=o;let s={x:Math.cos(b)*d,y:Math.sin(b)*d},w={x:0,y:0,vx:0,vy:0},h=b+Math.PI,side=0,q=[];
 for(let f=0;f<max;f++){if(gap(s,w)<=10)return f;
  let tx=w.x,ty=w.y;if(lead){const t=Math.hypot(w.x-s.x,w.y-s.y)/vs;tx+=w.vx*t;ty+=w.vy*t}
  let e=Math.atan2(ty-s.y,tx-s.x)-h;e=Math.atan2(Math.sin(e),Math.cos(e));const m=R?vs/R:9;h+=Math.max(-m,Math.min(m,e));
  // worker sees the scarab as it was `delay` frames ago
  q.push({x:s.x,y:s.y,h});const v=q[Math.max(0,q.length-1-delay)];
  const D=Math.hypot(w.x-v.x,w.y-v.y),to=Math.atan2(w.y-v.y,w.x-v.x);let off=to-v.h;off=Math.atan2(Math.sin(off),Math.cos(off));
  let dir=null;
  if(plan==='away')dir=to;
  else if(plan==='circle')dir=f*VP/64;
  else if(plan==='dodge'){ if(Math.abs(off)>1.57){side=0;dir=null} else if(D<=trig){if(!side)side=off>=0?1:-1;dir=v.h+side*ang*Math.PI/180}else{side=0;dir=null}}
  w.vx=dir==null?0:Math.cos(dir)*VP;w.vy=dir==null?0:Math.sin(dir)*VP;
  const n=3;for(let i=0;i<n;i++){s.x+=Math.cos(h)*vs/n;s.y+=Math.sin(h)*vs/n;w.x+=w.vx/n;w.y+=w.vy/n;if(i<n-1&&gap(s,w)<=10)return f}
 }return -1}
module.exports={duel,crit};
if(require.main===module){let z=3;const R=()=>(z=(z*1103515245+12345)&0x7fffffff,(z>>8)/0x7fffff);
const surv=(o,N=300)=>{z=11;let s=0;for(let i=0;i<N;i++)if(duel({...o,d:80+R()*176,b:R()*6.283})<0)s++;return Math.round(s/N*100)};
console.log('critical R speed16 l=23',crit(16,23).toFixed(0),'l=25',crit(16,25).toFixed(0));
console.log('no turn limit: away',surv({R:0,plan:'away'}),'circle',surv({R:0,plan:'circle'}),'dodge best',Math.max(...[40,80,120,200].map(t=>surv({R:0,plan:'dodge',trig:t}))));
for(const r of [100,200,300,400,480,560,650,800,1000,1500]){let best=[-1];for(const lead of [false])for(const trig of [60,80,100,120,140,160,200,260])for(const ang of [60,75,90,105,120]){const p=surv({R:r,plan:'dodge',trig,ang,lead},150);if(p>best[0])best=[p,trig,ang]}
 console.log('R',r,'deg/frame',(16/r*57.3).toFixed(2),'away',surv({R:r,plan:'away',lead:false},150),'circle',surv({R:r,plan:'circle',lead:false},150),'best dodge',best.join('/'))}
for(const delay of [0,3,6,9])console.log('R800 delay',delay,[80,100,120,140,160,200,240].map(t=>t+':'+surv({R:800,plan:'dodge',trig:t,delay,lead:false})).join(' '))
}
