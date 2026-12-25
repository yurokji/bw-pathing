const {chase,VP}=require('./model.js');let z=1;const R=()=>(z=(z*1103515245+12345)&0x7fffffff,(z>>8)/0x7fffff);
const kinds={ '직진':(a)=>f=>{return{x:Math.cos(a)*VP*f,y:Math.sin(a)*VP*f,vx:Math.cos(a)*VP,vy:Math.sin(a)*VP}},
 '가만히':()=>()=>({x:0,y:0,vx:0,vy:0}),
 '도망가다 멈춤':(a)=>{const n=Math.floor(R()*20)+1;return f=>f<n?{x:Math.cos(a)*VP*f,y:Math.sin(a)*VP*f,vx:Math.cos(a)*VP,vy:Math.sin(a)*VP}:{x:Math.cos(a)*VP*n,y:Math.sin(a)*VP*n,vx:0,vy:0}},
 '계속 꺾음':()=>{const P=[];let x=0,y=0,a=R()*7,n=0;for(let f=0;f<720;f++){if(!n--){a=R()*6.283;n=15+Math.floor(R()*40)}const vx=Math.cos(a)*VP,vy=Math.sin(a)*VP;P.push({x,y,vx,vy});x+=vx;y+=vy}return f=>P[f]}};
const fixes={'원작':{},'매프레임':{eye:1},'식':{eq:1},'식+매프레임':{eye:1,eq:1},'식+매프레임+재확인':{eye:1,eq:1,unlock:1},'식+재확인':{eq:1,unlock:1}};
for(const k in kinds)for(const f in fixes){z=5;let h1=0,h5=0,h=0,N=4000,T=[];for(let i=0;i<N;i++){const a=R()*6.283,b=R()*6.283,d=80+R()*176,w=kinds[k](a);const r=chase({x:Math.cos(b)*d,y:Math.sin(b)*d},w,fixes[f],Math.floor(R()*9));if(r.hit>=0){h++;T.push(r.hit);if(r.hit<48)h1++;}}
 T.sort((p,q)=>p-q);console.log(k,'|',f,'| 30초안',(h/N*100).toFixed(1),'| 2초안',(h1/N*100).toFixed(1),'| 중앙',T[T.length>>1],'최대',T[T.length-1])}
