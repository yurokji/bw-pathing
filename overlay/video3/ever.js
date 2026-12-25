const {chase,VP}=require('./model.js');const N=1500;let z=9;const R=()=>(z=(z*1103515245+12345)&0x7fffffff,(z>>8)/0x7fffff);
const pct=(mk)=>{let s=0,T=[];for(let i=0;i<N;i++){const b=R()*6.283,d=80+R()*176;const r=chase({x:Math.cos(b)*d,y:Math.sin(b)*d},mk(b),{},Math.floor(R()*9));if(r.hit<0)s++;else T.push(r.hit)}T.sort((a,b)=>a-b);return (s/N*100).toFixed(0)+'% survive 30s; hit median '+T[T.length>>1]+' max '+T[T.length-1]};
const line=a=>f=>({x:Math.cos(a)*VP*f,y:Math.sin(a)*VP*f,vx:Math.cos(a)*VP,vy:Math.sin(a)*VP});
console.log('run px',720*VP,'tiles',720*VP/32);
for(const g of [0,30,60,90,120,150,180])console.log('straight, angle from directly away',g,pct(b=>line(b+Math.PI+g*Math.PI/180)));
for(const ax of [0,45,90])console.log('fixed heading',ax,pct(()=>line(ax*Math.PI/180)));
const circ=(rad,a0,dir)=>f=>{const w=dir*VP/rad,a=a0+w*f;return{x:rad*dir*(Math.sin(a)-Math.sin(a0)),y:-rad*dir*(Math.cos(a)-Math.cos(a0)),vx:Math.cos(a)*VP,vy:Math.sin(a)*VP}};
for(const r of [32,48,64,80,96,128,160,224,320])console.log('circle radius',r,'('+(r/32)+' tiles)',pct(b=>circ(r,b+Math.PI,1)));
// square laps, starting away from the scarab along an axis
const sq=(side,a0)=>{const P=[];let x=0,y=0,a=a0;const n=Math.round(side/VP);for(let f=0;f<720;f++){if(f&&f%n===0)a+=Math.PI/2;const vx=Math.cos(a)*VP,vy=Math.sin(a)*VP;P.push({x,y,vx,vy});x+=vx;y+=vy}return f=>P[f]};
for(const s of [64,96,128,192,256,384,640])console.log('square side',s/32,'tiles',pct(b=>sq(s,Math.round((b+Math.PI)/(Math.PI/2))*Math.PI/2)));
