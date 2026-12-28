// A worker in a narrow lane, left and right only: does it live if it knows the scarab's beat?
const {gap,lead}=require('./model.js');const VS=16,VP=4.92;let z=5;const R=()=>(z=(z*1103515245+12345)&0x7fffffff,(z>>8)/0x7fffff);
// frame-by-frame game: worker policy(f, x, info)-> -1,0,1 ; intervals from beat()
function game(pol,H,o={}){const b=o.side?(R()<.5?0:Math.PI)+(R()-.5)*.6:R()*6.283,d=o.d||80+R()*176;let s={x:Math.cos(b)*d,y:Math.sin(b)*d},w={x:0,y:0,vx:0,vy:0},aim={x:0,y:0},lock=15,n=o.phase||1+Math.floor(R()*9),since=0;
 for(let f=0;f<90;f++){if(n===0){if(gap(s,w)<=10)return f;if(w.vx&&gap(s,w)<=256)aim=lead(s,w);else if(lock<=0){aim={x:w.x,y:w.y};lock=15}n=o.hide?5+Math.floor(R()*9):9;since=0}
  const m=pol(f,w,{n,since,s,aim,lock})||0;const nx=Math.max(-H,Math.min(H,w.x+m*VP));w={x:nx,y:0,vx:nx-w.x,vy:0};
  const dx=aim.x-s.x,dy=aim.y-s.y,q=Math.hypot(dx,dy);s=q<=VS?{x:aim.x,y:aim.y}:{x:s.x+dx/q*VS,y:s.y+dy/q*VS};n--;since++;lock--}return -1}
const N=1500,run=(mk,H,o)=>{z=7;let k=0;for(let i=0;i<N;i++)if(game(mk(),H,o)<0)k++;return Math.round(k/N*100)};
// on the beat: cross to the other end each beat, turning right after a look
const beat=()=>{let dir=0;return(f,w,i)=>{if(!dir||i.since===0)dir=w.x>0||(w.x===0&&i.s.x>0)?-1:1;return dir}};
const off=(k)=>()=>{let dir=0;return(f,w,i)=>{if(!dir||i.since===k)dir=dir?-dir:(i.s.x>0?-1:1);return dir}};
const free=per=>()=>{let ph=Math.floor(R()*per*2);return f=>Math.floor((f+ph)/per)%2?1:-1};
const wall=()=>{let dir=0;return(f,w,i)=>{if(!dir)dir=i.s.x>0?-1:1;return dir}};
const rnd=()=>{let d=1,t=0;return()=>{if(--t<0){d=R()<.5?-1:1;t=4+Math.floor(R()*10)}return d}};
for(const H of [18,22,26,32,40,56])console.log('half length',H,'| turn on the look',run(beat,H),'| late 1,2,3,4 frames',[1,2,3,4].map(k=>run(off(k),H)).join(','),'| own rhythm, best of 5..16 frames',Math.max(...Array.from({length:12},(_,i)=>run(free(i+5),H))),'| random',run(rnd,H),'| run to the end and stay',run(wall,H),'| beat hidden',run(beat,H,{hide:1}));
for(const H of [22,26,32])console.log('from the side, H',H,'beat',run(beat,H,{side:1}),'late',[1,2,3,4].map(k=>run(off(k),H,{side:1})).join(','),'own',Array.from({length:12},(_,i)=>run(free(i+5),H,{side:1})).join(','));
