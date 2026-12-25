// The vertical cut (1080x1920). As in scenes.js every frame is a function of the time alone: render(t).
//   G  the game itself, three recordings from the order to the last arrival: nothing on it but the three names
//   A  one dragoon, the one that turns back most in Original, next to the same dragoon in Flow
//   B  all 96 from the order to the last arrival
//   C  the winners' stand
// Nothing here explains: A, B and C are the dragoons of the explaining page (overlay/explain/index.html) with faces.
// Where they walk, get stuck, turn back and arrive is the recording; faces, words and jumps are only for fun.
// G needs the game's own pictures (bench-out/video/shot, see shot.py) and is left out without them.
const W=1080,H=1920,N=96,Q=512,MS=4096,FPS=23.81;
const CO='#ff9d2e',CR='#b98cff',CF='#35e6bd',INK='#fff',KEY='#ffe14d',BG='#0d1016',DARK='#12141c';
const DO='"Do Hyeon"',PX='"IBM Plex Sans KR"',DX=[1,-1,0,0,1,1,-1,-1],DY=[0,0,1,-1,1,-1,1,-1];
const cv=document.getElementById('v'),g=cv.getContext('2d');
// PICK: of the dragoons that Flow takes there smoothly, the one that goes back farthest in Original. FA: just after it has arrived in Flow
const PICK=31,FA=1405,BACK=60,GATE=1000; // how many pixels farther from the goal count as turned back; x of the exit (facts.py)
const SG=8*FPS,SA=6*FPS,SB=10*FPS,GLEAD=.4,GHOLD=.6,A0=.45,A1=12.3,BLEAD=.5,BHOLD=1.5,CLEN=3.6; // game frames per second in G, A and B, and the times
const bytes=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));
const cl01=k=>k<0?0:k>1?1:k,ease=k=>(k=cl01(k),k*k*(3-2*k)),lerp=(a,b,k)=>a+(b-a)*k;
const upto=(a,f,h=e=>e)=>{let l=0,r=a.length;while(l<r){const m=l+r>>1;h(a[m])<=f?l=m+1:r=m}return l};
const rgb=(r,g,b,a=255)=>(a<<24|b<<16|g<<8|r)>>>0;
const sheet=n=>{const c=document.createElement('canvas');c.width=c.height=n;const q=c.getContext('2d'),m=q.createImageData(n,n);return{c,p:new Uint32Array(m.data.buffer),put(){q.putImageData(m,0,0)}}};
let LN,goal,F0,ground,spr,SP,GAME=false,plain,back,END,GE=0,B0,C0; // GE: the end of G; the times of A, B and C count from there

// ---- a recording: positions every 8 frames (explain/4-pack.py), or every frame when the game's own record is there
const load=t=>{const v=new DataView(bytes(t.d).buffer),x=[],y=[],n=t.n;let p=0;
  for(let i=0;i<N;i++){const X=new Int16Array(n),Y=new Int16Array(n);X[0]=v.getInt16(p,true);Y[0]=v.getInt16(p+2,true);p+=4;for(let k=1;k<n;k++){X[k]=X[k-1]+v.getInt8(p++);Y[k]=Y[k-1]+v.getInt8(p++)}x.push(X);y.push(Y)}
  // stuck: in the last 24 frames not a quarter of what it could have walked
  const stk=[],ns=new Uint8Array(n);for(let i=0;i<N;i++){const S=new Uint8Array(n);for(let k=4;k<n&&k*8<=t.arr[i];k++)if(Math.hypot(x[i][k]-x[i][k-3],y[i][k]-y[i][k-3])<30){S[k]=1;ns[k]++}stk.push(S)}
  const ag=Array.from({length:N},()=>[]),rounds=[];for(const c of t.again){if(rounds.at(-1)!==c[0])rounds.push(c[0]);for(let j=1;j<c.length;j++)ag[c[j]].push(c[0])}
  return{...t,u:null,x,y,stk,ns,ag,rounds,order:[...t.arr].sort((a,b)=>a-b),last:t.stat.last}};
const at=(t,i,f)=>{if(t.u){const n=t.u.length/768-1;f=Math.max(0,Math.min(n,f));const a=f|0,b=Math.min(n,a+1),m=f-a,p=(a*96+i)*8,q=(b*96+i)*8;return[lerp(t.u[p],t.u[q],m),lerp(t.u[p+1],t.u[q+1],m)]}
  const k=Math.max(0,Math.min(t.n-1.001,f/8)),a=k|0,m=k-a;return[lerp(t.x[i][a],t.x[i][a+1],m),lerp(t.y[i][a],t.y[i][a+1],m)]};
const face=(t,i,f)=>{for(let k=Math.min(t.n-2,f/8|0),n=0;k>=0&&n<40;k--,n++){const dx=t.x[i][k+1]-t.x[i][k],dy=t.y[i][k+1]-t.y[i][k];if(Math.abs(dx)+Math.abs(dy)>3)return Math.atan2(dy,dx)}return -.8};
// ---- walking distance left to the goal, in pixels
const field=(st,cl,g0)=>{const F=new Int32Array(Q*Q).fill(1e9),B=[[g0]];F[g0]=0;
  for(let d=0;d<B.length;d++){const b=B[d];if(!b)continue;for(const c of b){if(F[c]!==d)continue;const x=c%Q,y=c/Q|0;for(let k=0;k<8;k++){const X=x+DX[k],Y=y+DY[k];if(X<0||Y<0||X>=Q||Y>=Q)continue;const n=Y*Q+X;if(!st[n]||(k>3&&(!st[y*Q+X]||!st[Y*Q+x])))continue;const v=d+(k>3?14:10)+(cl?[0,6,3,1][cl[n]]||0:0);if(v<F[n]){F[n]=v;(B[v]||(B[v]=[])).push(n)}}}}return F};
const left=(x,y)=>{const c=x>>3,r=y>>3;let v=F0[r*Q+c];if(v<1e9)return v*.8;for(let j=-3;j<=3;j++)for(let i=-3;i<=3;i++){const q=(r+j)*Q+c+i;if(q>=0&&q<Q*Q&&F0[q]<v)v=F0[q]}return v*.8};
// the frames at which a dragoon has come BACK pixels farther from the goal than it had been, once for each time it turned round
const turnsOf=(t,i)=>{const T=[],n=t.arr[i]/8|0;let e=left(t.x[i][0],t.y[i][0]),on=true;for(let k=0;k<=n;k++){const v=left(t.x[i][k],t.y[i][k]);if(on){if(v<=e)e=v;else if(v-e>=BACK){T.push(k*8);on=false;e=v}}else if(v>=e)e=v;else if(e-v>=BACK){on=true;e=v}}return T};

// ---- drawing
const text=(s,x,y,z,o={})=>{g.font=`${o.w||(o.f===DO?400:600)} ${z}px ${o.f||PX},"Malgun Gothic",sans-serif`;g.textAlign=o.a||'left';g.globalAlpha=o.o??1;if(o.edge){g.strokeStyle=o.edge;g.lineWidth=z*.2;g.lineJoin='round';g.strokeText(s,x,y)}g.fillStyle=o.c||INK;g.fillText(s,x,y);const w=g.measureText(s).width;g.globalAlpha=1;g.textAlign='left';return w};
const hash=(i,k=0)=>{const v=Math.sin(i*127.1+k*311.7)*43758.5453;return v-Math.floor(v)};
const flag=(X,Y,z)=>{for(const[c,w]of[['#fff',.46],['#1c1a26',.18]]){g.strokeStyle=c;g.lineWidth=z*w;g.lineJoin='round';g.beginPath();g.moveTo(X,Y);g.lineTo(X,Y-z*2.4);g.lineTo(X+z*1.7,Y-z*1.8);g.lineTo(X,Y-z*1.2);g.stroke()}g.fillStyle='#1c1a26';g.fill()};
// a dragoon of the explaining page: four legs, a body, one eye. m is its mood: go, look (about), dizzy, happy, sleep
const bug=(x,y,z,a,c,dk,w,m='go',s=0)=>{if(m==='dizzy')a+=Math.sin(s*22)*.4;if(m==='look')x+=Math.sin(s*47)*z*.05;
  g.save();g.translate(x,y);g.save();g.rotate(a);g.scale(z,z);g.strokeStyle=dk;g.lineCap='round';g.lineWidth=.3;g.beginPath();for(const[sx,sy]of[[1,1],[1,-1],[-1,1],[-1,-1]]){g.moveTo(.3*sx,.3*sy);g.lineTo((.88+w*sx*sy)*sx,.88*sy)}g.stroke();g.fillStyle=c;g.beginPath();g.ellipse(0,0,.78,.6,0,0,7);g.fill();g.lineWidth=.13;g.stroke();g.restore();
  g.translate(Math.cos(a)*.24*z,Math.sin(a)*.14*z);g.scale(z,z);g.lineCap='round';
  if(z>20){g.fillStyle='rgba(255,70,110,.5)';for(const q of[-1,1]){g.beginPath();g.ellipse(.44*q,.26,.13,.08,0,0,7);g.fill()}}
  if(m==='happy'||m==='sleep'){g.strokeStyle=DARK;g.lineWidth=.13;g.beginPath();m==='happy'?g.arc(0,.12,.24,Math.PI*1.08,Math.PI*1.92):g.arc(0,-.08,.24,Math.PI*.1,Math.PI*.9);g.stroke()}
  else{g.fillStyle='#fff';g.strokeStyle=dk;g.lineWidth=.07;g.beginPath();g.arc(0,0,.36,0,7);g.fill();g.stroke();
    if(m==='dizzy'){g.strokeStyle='#2450a4';g.lineWidth=.075;g.beginPath();for(let q=0;q<15;q+=.35)g.lineTo(Math.cos(q-s*14)*q*.02,Math.sin(q-s*14)*q*.02);g.stroke()}
    else{const L=m==='look',p=L?Math.sin(s*6)*.17:Math.cos(a)*.11,v=L?-.03:Math.sin(a)*.11;g.fillStyle='#2450a4';g.beginPath();g.arc(p,v,.2,0,7);g.fill();g.fillStyle='#fff';g.beginPath();g.arc(p+.07,v-.08,.06,0,7);g.fill()}}
  g.restore()};
// little things over their heads; u runs from 0 to 1
const pop=(s,x,y,z,u,c)=>text(s,x,y-z*.7*u,z*(.6+.4*cl01(u/.15)),{f:DO,a:'center',c,edge:DARK,o:cl01(u/.1)*cl01((1-u)/.25)});
const shape=(x,y,z,c,o,f)=>{g.save();g.globalAlpha=o;g.translate(x,y);g.scale(z,z);g.beginPath();f();g.closePath();g.lineJoin='round';g.strokeStyle=DARK;g.lineWidth=.3;g.stroke();g.fillStyle=c;g.fill();g.restore()};
const heart=(x,y,z,o=1)=>shape(x,y,z,'#ff5c8a',o,()=>{g.moveTo(0,.8);g.bezierCurveTo(-1.5,-.3,-.7,-1.2,0,-.4);g.bezierCurveTo(.7,-1.2,1.5,-.3,0,.8)});
const drop=(x,y,z,o=1)=>shape(x,y,z,'#8fdcff',o,()=>{g.moveTo(0,-1);g.quadraticCurveTo(.9,.2,.5,.65);g.quadraticCurveTo(0,1.05,-.5,.65);g.quadraticCurveTo(-.9,.2,0,-1)});
const star=(x,y,z,o=1)=>shape(x,y,z,KEY,o,()=>{for(let j=0;j<10;j++){const a=j*Math.PI/5-Math.PI/2,r=j%2?.45:1;g.lineTo(Math.cos(a)*r,Math.sin(a)*r)}});
const paper=(R,s,n=70)=>{if(s<0)return;g.save();g.beginPath();g.rect(...R);g.clip();for(let j=0;j<n;j++){const y=-.15+s*(.55+.5*hash(j,1))-.5*hash(j,4);if(y>1.05)continue;g.save();g.translate(R[0]+R[2]*hash(j)+Math.sin(s*5+j)*18,R[1]+R[3]*y);g.rotate(j+s*7*(hash(j,2)-.5));g.scale(1,Math.cos(s*9+j));g.fillStyle=['#ff5c8a',KEY,CF,'#fff',CR][j%5];g.fillRect(-11,-7,22,14);g.restore()}g.restore()};
// a word slapped on the picture
const slap=(str,x,y,z,s,d,c=KEY,r=-.05,shake=0)=>{const o=cl01((d-s)/.12);if(s<0||o<=0)return;const u=cl01(s/.24),k=1+2.7*(u-1)**3+1.7*(u-1)**2,q=Math.floor(s*30);g.save();g.font=`400 ${z}px ${DO}`;z=Math.min(z,z*980/g.measureText(str).width);g.font=`400 ${z}px ${DO}`;g.translate(x+shake*(hash(q)-.5),y+shake*(hash(q,1)-.5));g.rotate(r+Math.sin(s*6)*.02);g.scale(k,k);g.globalAlpha=o;g.textAlign='center';g.lineJoin='round';g.strokeStyle=DARK;g.lineWidth=z*.32;g.strokeText(str,0,z*.35);g.fillStyle=c;g.fillText(str,0,z*.35);g.restore();g.globalAlpha=1;g.textAlign='left'};
const mouse=(x,y,z,down)=>{g.save();g.translate(x,y);g.scale(z,z);if(down>0){g.strokeStyle='#8dff6a';g.lineWidth=.16*down;for(const q of[.6,1.1]){g.beginPath();g.ellipse(0,0,q*(1.5-down*.6),q*(1.5-down*.6)*.7,0,0,7);g.stroke()}}g.scale(1-.14*down,1-.14*down);g.beginPath();for(const[a,b]of[[0,0],[0,1.7],[.4,1.32],[.68,2],[.98,1.88],[.7,1.22],[1.22,1.2]])g.lineTo(a,b);g.closePath();g.lineJoin='round';g.strokeStyle=DARK;g.lineWidth=.3;g.stroke();g.fillStyle='#fff';g.fill();g.restore()};
const iris=(x,y,k)=>{if(k>=1)return;g.fillStyle=DARK;g.beginPath();g.rect(0,0,W,H);g.arc(x,y,Math.max(0,k*k*2100),0,7);g.fill('evenodd')};
const tag=(L,y)=>text(L.name,24,y+54,44,{f:DO,edge:'rgba(8,10,16,.9)'});
const balloon=(R,X,Y,str,s,d,z=58)=>{const o=cl01(s/.08)*cl01((d-s)/.14);if(o<=0)return;const u=cl01(s/.24),k=1+2.2*(u-1)**3+1.2*(u-1)**2;g.font=`400 ${z}px ${DO}`;const w=g.measureText(str).width+z*1.1,h=z*1.62;let x=Math.max(R[0]+14,Math.min(R[0]+R[2]-14-w,X-w*.3))-X,y=-h-z*.7;if(Y+y<R[1]+8)y=R[1]+8-Y;g.save();g.translate(X,Y);g.scale(k,k);g.globalAlpha=o;g.beginPath();const tx=Math.max(x+z*.7,Math.min(x+w-z*1.3,-z*.1));g.roundRect(x,y,w,h,z*.42);g.moveTo(tx,y+h-3);g.lineTo(0,-2);g.lineTo(tx+z*.62,y+h-3);g.lineJoin='round';g.strokeStyle='#0b0f16';g.lineWidth=z*.2;g.stroke();g.fillStyle='#fff';g.fill();g.fillStyle='#10141c';g.textAlign='left';g.fillText(str,x+z*.55,y+h*.69);g.restore();g.globalAlpha=1};
const inMap=(c,R)=>{const h=c[2]*R[3]/R[2],lim=(v,s)=>s>MS?MS/2:Math.max(s/2,Math.min(MS-s/2,v));return[lim(c[0],c[2]),lim(c[1],h),c[2]]};
// one window on the map: the game's picture with nothing drawn on it, or the explaining page's.
// o: s (seconds, for what moves on its own), mood(i, arrived, stuck), pick (its dragoon is white, with a trail), hop(i)
const view=(R,L,f,cam,o,game)=>{const t=L.t,flow=L.id==='flow',[x0,y0,w0,h0]=R,k=w0/cam[2],X=x=>x0+(x-cam[0])*k+w0/2,Y=y=>y0+(y-cam[1])*k+h0/2,kk=Math.max(0,Math.min(t.n-1,f/8|0)),kn=Math.min(t.n-1,kk+1);
  g.fillStyle=game?BG:'#10131b';g.fillRect(x0,y0,w0,h0);
  if(game){const vx=Math.max(0,cam[0]-w0/k/2),vy=Math.max(0,cam[1]-h0/k/2),vw=Math.min(MS-vx,w0/k+2),vh=Math.min(MS-vy,h0/k+2);g.imageSmoothingEnabled=true;g.imageSmoothingQuality='high';g.drawImage(ground,vx,vy,vw,vh,X(vx),Y(vy),vw*k,vh*k)}
  else{g.imageSmoothingEnabled=false;g.drawImage((flow?back:plain).c,X(0),Y(0),MS*k,MS*k);g.imageSmoothingEnabled=true}
  const P=Array.from({length:N},(_,i)=>at(t,i,f));
  if(o.pick!=null){const n=60,st=9;g.lineCap='round';let a=P[o.pick];for(let j=1;j<=n&&f-j*st>=0;j++){const b=at(t,o.pick,f-j*st);g.beginPath();g.moveTo(X(a[0]),Y(a[1]));g.lineTo(X(b[0]),Y(b[1]));for(const[c,w,o]of[[DARK,11,.5],[KEY,5.5,.95]]){g.globalAlpha=(1-j/n)*o;g.strokeStyle=c;g.lineWidth=w*k;g.stroke()}a=b}g.globalAlpha=1}
  const od=[...Array(N).keys()].filter(i=>{const x=X(P[i][0]),y=Y(P[i][1]),z=60*k+20;return x>x0-z&&y>y0-z&&x<x0+w0+z&&y<y0+h0+z}).sort((a,b)=>(a===o.pick)-(b===o.pick)||P[a][1]-P[b][1]);
  // far away a dragoon is drawn up to twice its size around where it stands, or it is a dot on a phone
  if(game){const n=t.u.length/768-1,F1=Math.max(0,Math.min(n,f))|0,z=Math.max(1,Math.min(2.1,.55/k)),kz=k*z;for(const pass of[1,0])for(const i of od){const o8=(F1*96+i)*8,b=o8+(pass?5:2),fr=t.u[b+2];if(fr<0)continue;const m=SP[pass][fr&0x3fff],x=X(P[i][0])+(t.u[b]-t.u[o8])*kz,y=Y(P[i][1])+(t.u[b+1]-t.u[o8+1])*kz;g.globalAlpha=pass?.46:1;if(fr&0x4000){g.save();g.translate(x+m[2]*kz,y);g.scale(-1,1);g.drawImage(spr[L.spr],m[0],m[1],m[2],m[3],0,0,m[2]*kz,m[3]*kz);g.restore()}else g.drawImage(spr[L.spr],m[0],m[1],m[2],m[3],x,y,m[2]*kz,m[3]*kz)}g.globalAlpha=1;return}
  flag(X(goal[0]),Y(goal[1]),Math.max(16,30*k));const s=o.s,M=[];
  for(const i of od){const me=i===o.pick,z=Math.max(7,18*k*(me?1.3:1)),done=t.arr[i]<=f,stuck=!done&&t.stk[i][kk]===1,go=t.x[i][kn]!==t.x[i][kk]||t.y[i][kn]!==t.y[i][kk],m=o.mood?.(i,done,stuck)||(stuck?'look':'go'),q=s+i*.37,x=X(P[i][0]);let y=Y(P[i][1])-(o.hop?.(i)||0)*z*.55;
    if(m==='happy')y-=Math.abs(Math.sin(q*8))*z*.75;bug(x,y,z,face(t,i,f),me?'#fff':L.c,L.dk,go&&m!=='sleep'?Math.sin(s*34+i)*.26:0,m,q);M.push([i,x,y,z,m,me])}
  for(const[i,x,y,z,m,me]of M){if(z<11)continue;const top=y-z*1.05;
    if(m==='look'){const q=s/1.5+hash(i),c=Math.floor(q),u=(q-c)*1.7,v=hash(i,c);if(u<1&&!me){if(flow){if(v<.22)pop('...',x,top,z*1.2,u,INK)}else if(v<.36)pop('?',x,top,z*1.7,u,KEY);else if(v<.46)pop('!',x,top,z*1.7,u,'#ff6b5e');else if(v<.62)drop(x+z*.8,top+z*(.2+u*.5),z*.32,cl01((1-u)*3))}}
    else if(m==='sleep'){if(hash(i,3)<.4){const u=(s/1.9+hash(i,5))%1;pop('Z',x+z*(.5+u*.7),top-z*.6*u,z*(1+u),u,INK)}}
    else if(m==='happy'){if(hash(i,7)<.35||me){const u=(s/1.1+hash(i,8))%1;heart(x+Math.sin(u*7+i)*z*.5,top-z*1.3*u,z*.42,cl01((1-u)*2.5))}}
    else if(m==='dizzy')for(let j=0;j<4;j++){const a=s*7+j*Math.PI/2;star(x+Math.cos(a)*z*1.15,top-z*.25+Math.sin(a)*z*.34,z*.27)}}
  return{X,Y,k,P}};
const pane=(R,L,f,cam,o={},game=false)=>{cam=inMap(cam,R);g.save();g.beginPath();g.rect(...R);g.clip();const M=view(R,L,f,cam,o,game);g.restore();return M};
// ---- G: the game
const CAMG=[[-1e9,-1e9,[560,2780,1120]],[60,460,[560,2130,1120]],[960,1280,[2048,1610,4096]],[1480,1740,[3430,1040,1330]],[2110,2400,[2048,1610,4096]],[2900,3200,[3430,1040,1330]]];
const sceneG=s=>{const f=Math.max(0,(s-GLEAD)*SG),c=camOf(CAMG,f);['one','stuck','flow'].forEach((id,j)=>{const y=96+j*576,L=LN[id];pane([0,y,W,568],L,f,c,{},true);tag(L,y)});const o=Math.max(1-ease(s/.25),ease((s-GE+.3)/.28));if(o>0){g.fillStyle=`rgba(8,10,16,${o})`;g.fillRect(0,0,W,H)}};

// ---- A: one dragoon in two worlds
// what it says, and what one says watching it: [frame, seconds, words]
const SAY={one:[[105,.8,'어?'],[262,.6,'저긴가?'],[352,.7,'막혔네'],[640,.8,'이쪽!'],[874,.8,'아니네'],[1165,.9,'또 막혔어!']],flow:[[18,.7,'출발~'],[250,.9,'룰루~'],[540,.8,'나간다!'],[FA-34,9,'도착!']]};
const HA={one:[[455,1.2,'어디 가ㅋㅋㅋ'],[1000,1.1,'바보ㅋㅋㅋ'],[FA,9,'아직도 여기ㅋㅋ']],flow:[[760,1.4,'쪼르르~'],[FA-20,9,'와~!!']]};
const fA=s=>{const f=Math.max(0,s-A0)*SA;return f<FA?f:FA+(f-FA)*.06};
// the camera follows the middle of its way, not every step, but never lets it near the edge
const follow=(L,w,h,who=PICK)=>{const t=L.t,n=2300,X=new Float32Array(n),Y=new Float32Array(n),blur=(A,r)=>{const S=new Float64Array(n+1);for(let i=0;i<n;i++)S[i+1]=S[i]+A[i];return A.map((_,i)=>{const a=Math.max(0,i-r),b=Math.min(n,i+r+1);return(S[b]-S[a])/(b-a)})};let P=[];for(let f=0;f<n;f++){P.push(at(t,who,f));[X[f],Y[f]]=P[f]}
  let x=blur(blur(X,110),110),y=blur(blur(Y,110),110);for(let f=0;f<n;f++){x[f]=Math.max(P[f][0]-w*.3,Math.min(P[f][0]+w*.3,x[f]));y[f]=Math.max(P[f][1]-h*.24,Math.min(P[f][1]+h*.2,y[f]))}x=blur(x,26);y=blur(y,26);return f=>{f=Math.min(n-2,f);const a=f|0,m=f-a;return[lerp(x[a],x[a+1],m),lerp(y[a],y[a+1],m),w]}};
const sceneA=s=>{const f=fA(s);let c;[LN.one,LN.flow].forEach((L,j)=>{const y=96+j*868,R=[0,y,W,860],n=upto(L.turns,f),l=(f-(L.turns[n-1]??-1e9))/SA,late=f>=FA,home=L.t.arr[PICK]<=f;
    const M=pane(R,L,f,L.cam(f),{s,pick:PICK,mood:(i,done)=>i!==PICK?done&&'happy':home?'happy':l<.75||(late&&L.id==='one')?'dizzy':0}),p=M.P[PICK],X=M.X(p[0]),Y=M.Y(p[1]);if(!j)c=[X,Y];
    tag(L,y);text(PICK+'번',X,Y+100,44,{f:DO,a:'center',edge:DARK});
    const z=s-A0,since=a=>z-a/SA;for(const[a,d,w]of SAY[L.id])if(since(a)>0&&since(a)<d)balloon(R,X,Y-74,w,since(a),d,66);
    for(const[a,d,w]of HA[L.id]){const q=Math.min(FA,a+d*SA/2),up=at(L.t,PICK,q)[1]-L.cam(q)[1]>-20;slap(w,W/2-20,y+(up?190:748),d>5?150:128,since(a),d,j?'#fff':KEY,j?.04:-.05)}if(j&&home)paper(R,since(FA-34))});
  iris(...c,Math.min(cl01(s/.35),cl01((A1-s)/.4)))};

// ---- B: all of them, from the order to the last arrival
const CAM=[[-1e9,-1e9,[560,2760,1000]],[40,330,[560,2160,900]]],GOAL=[3616,990,960],CAMO=[...CAM,[2060,2280,[2000,1950,1400]],[2620,2900,GOAL]];
// Flow: along with one of them from the exit to the flag
const camF=f=>{const a=camOf(CAM,f),k=ease((f-760)/220),q=ease((f-1330)/240),b=LN.flow.walk(Math.max(0,f));return[0,1,2].map(j=>lerp(lerp(a[j],b[j],k),GOAL[j],q))};
const camOf=(K,f)=>{let c=K[0][2];for(const[a,b,d]of K.slice(1)){const k=ease((f-a)/(b-a));if(k<=0)break;const w=c[2]*(d[2]/c[2])**k,m=Math.abs(c[2]-d[2])<1?k:(w-c[2])/(d[2]-c[2]);c=[lerp(c[0],d[0],m),lerp(c[1],d[1],m),w]}return c};
let HAB;const sceneB=s=>{const f=(s-BLEAD)*SB,fr=Math.max(0,f),O=LN.one.t.last,F=LN.flow.t.last;
  ['one','stuck','flow'].forEach((id,j)=>{const L=LN[id],t=L.t,y=96+j*576,R=[0,y,W,568],flow=id==='flow',n=upto(t.rounds,fr),hit=n?1-(fr-t.rounds[n-1])/22:0;
    pane(R,L,fr,flow?camF(f):camOf(CAMO,f),{s,mood:(i,done)=>!done?0:flow&&fr>=F?(fr>F+430&&fr<O?'sleep':'happy'):fr-t.arr[i]<170||fr>=t.last?'happy':0,hop:n&&hit>0?i=>{const m=upto(t.ag[i],fr),d=m?(fr-t.ag[i][m-1])/22:1;return d<1?Math.sin(Math.PI*d):0}:null});tag(L,y);
    if(id==='stuck'&&n&&fr<t.rounds.at(-1)+40)mouse(850+150*(hash(n)-.5),y+190+110*(hash(n,2)-.5),74,cl01(hit));
    if(flow)paper(R,(fr-F)/SB);for(const[a,d,w,c,q]of HAB[id])slap(w,W/2-20,y+478,q?104:116,(f-a)/SB,d,c||KEY,j%2?.04:-.04,q||0)});
  iris(W/2,H/2,Math.min(cl01(s/.35),cl01((C0-B0-s)/.3)))};

// ---- C: the winners' stand
const sceneC=s=>{const x0=W/2,y0=900;g.fillStyle='#ffd23e';g.fillRect(0,0,W,H);g.fillStyle='#ffe887';for(let j=0;j<14;j++){const a=j*Math.PI/7+s*.35;g.beginPath();g.moveTo(x0,y0);g.arc(x0,y0,1700,a,a+Math.PI/14);g.fill()}
  [['stuck',44,470,.25,['무식한 드라군','연타 강제 이동']],['one',704,330,.05,['무식한 드라군']],['flow',374,720,.5,['유체역학 드라군']]].forEach(([id,x,h,d,nm])=>{const L=LN[id],u=cl01((s-d)/.3),k=1+2.7*(u-1)**3+1.7*(u-1)**2,H1=h*k,b=1560,y=b-H1,first=id==='flow',cx=x+166;if(u<=0)return;
    g.fillStyle=L.c;g.strokeStyle=DARK;g.lineWidth=10;g.beginPath();g.rect(x,y,332,H1+400);g.fill();g.stroke();g.save();g.beginPath();g.rect(x,y,332,H1+400);g.clip();text(Math.round(L.t.last/FPS)+'초',cx,y+150,first?142:122,{f:DO,a:'center',c:DARK});nm.forEach((w,j)=>text(w,cx,y+218+j*52,44,{f:DO,a:'center',c:DARK}));g.restore();
    const z=first?118:96,by=y-z*.98-(first?Math.abs(Math.sin(s*7))*60:0),m=first?'happy':id==='one'?'dizzy':'look';bug(cx,by,z,first?-Math.PI/2+.0:-Math.PI/2+Math.sin(s*3)*.15,L.c,L.dk,Math.sin(s*20)*.12,m,s);
    if(first){shape(cx,by-z*1.12,z*.5,KEY,1,()=>{for(const[a,b]of[[-1,.6],[-1.1,-.7],[-.45,0],[0,-1],[.45,0],[1.1,-.7],[1,.6]])g.lineTo(a,b)})}else if(id==='stuck')drop(cx+z*.95,by-z*.5+((s*1.6)%1)*50,30,1-(s*1.6)%1);else for(let j=0;j<4;j++){const a=s*6+j*Math.PI/2;star(cx+Math.cos(a)*z*1.1,by-z*1.05+Math.sin(a)*z*.3,24)}
    if(id==='one'&&s>1.35)balloon([0,0,W,H],cx,by-z*1.5,'3등이다~!',s-1.35,9,60)});
  paper([0,0,W,H],s-.6,110);iris(W/2,H/2,cl01(s/.3));slap('유체역학 승!!',W/2,300,170,s-.75,9,'#fff');text('개인 연구이며 Blizzard Entertainment와 관련이 없습니다',W/2,70,26,{a:'center',c:DARK,w:600})};

window.render=t=>{g.globalAlpha=1;g.fillStyle=BG;g.fillRect(0,0,W,H);if(t<GE)return sceneG(t);t-=GE;if(t<A1)sceneA(t);else if(t<C0)sceneB(t-B0);else sceneC(t-C0)};
// what the sound follows (shorts.py): [seconds, kind, lane, number]
window.cues=()=>{const E=[],tG=f=>GLEAD+f/SG,tA=f=>GE+A0+f/SA,tB=f=>GE+B0+BLEAD+f/SB;E.push([tA(0),'go','flow',0]);for(const f of LN.one.turns)if(f<FA)E.push([tA(f),'turn','one',0]);for(const T of[SAY,HA])for(const k in T)for(const e of T[k])E.push([tA(e[0]),T===HA?'slap':'say',k,0]);for(const k in HAB)for(const e of HAB[k])E.push([tB(e[0]),'slap',k,0]);for(let f=LN.flow.t.last+480;f<LN.one.t.last-150;f+=260)E.push([tB(f),'snore','flow',0]);
  E.push([tA(LN.flow.t.arr[PICK]),'home','flow',0],[tB(0),'go','all',0]);if(GE)E.push([tG(0),'go','all',0]);for(const T of GE?[tG,tB]:[tB]){for(const id of['one','stuck','flow']){const t=LN[id].t;t.order.forEach((f,n)=>E.push([T(f),'arrive',id,n]));E.push([T(t.last),'all',id,0])}LN.stuck.t.rounds.forEach((f,n)=>E.push([T(f),T===tB?'click':'again','stuck',n]))}E.push([GE+C0,'result','all',0]);return{end:END,A:[GE,GE+A1],C:GE+C0,cues:E.sort((a,b)=>a[0]-b[0])}};
// the numbers on the screen, for the check in shorts.py
window.facts=()=>Object.fromEntries(Object.entries(LN).map(([k,L])=>[k,{last:L.t.last,sec:L.t.last/FPS,turns:L.turns,pick:L.t.arr[PICK],out:Math.max(...Array.from({length:N},(_,i)=>{let q=0;while(L.t.x[i][q]<=GATE)q++;return q*8})),most:Array.from({length:N},(_,i)=>turnsOf(L.t,i).length).map((n,i)=>[n,i]).sort((a,b)=>b[0]-a[0]).slice(0,3)}]));

// the game's pictures are dark next to the animation: made brighter once, when they are loaded
const lit=(im,f)=>{const c=new OffscreenCanvas(im.width,im.height),x=c.getContext('2d');x.filter=f;x.drawImage(im,0,0);return c};
const get=async p=>{const r=await fetch(p);if(!r.ok)throw Error(p+' '+r.status);return r.json()},pic=async p=>createImageBitmap(await(await fetch(p)).blob());
window.ready=(async()=>{const E='/bench-out/explain/',V='/bench-out/video/shot/',[J,a,b]=await Promise.all(['flow','orig-one','orig-stuck'].map(p=>get(E+p+'.json')));goal=J.goal;
  const bits=bytes(J.grid),st=new Uint8Array(Q*Q),cl=new Uint8Array(Q*Q).fill(9);for(let i=0;i<Q*Q;i++)st[i]=bits[i>>3]>>(i&7)&1;{const q=[];for(let i=0;i<Q*Q;i++)if(!st[i]){cl[i]=0;q.push(i)}for(let h=0;h<q.length;h++){const c=q[h];if(cl[c]>3)continue;const x=c%Q,y=c/Q|0;for(let k=0;k<8;k++){const X=x+DX[k],Y=y+DY[k];if(X<0||Y<0||X>=Q||Y>=Q)continue;const n=Y*Q+X;if(cl[n]>cl[c]+1){cl[n]=cl[c]+1;q.push(n)}}}}
  const g0=(goal[1]>>3)*Q+(goal[0]>>3),F=field(st,cl,g0);F0=field(st,null,g0);let Fm=0;for(const v of F)if(v<1e9&&v>Fm)Fm=v;
  // the map of the explaining page: grey for Original, the distance left in colors for Flow (yellow near, navy far)
  const S=[[247,234,134],[126,208,176],[52,146,186],[38,84,166],[31,47,111]],col=f=>{f=Math.min(.999,Math.floor(f*26)/25)*4;const i=f|0,k=f-i;return S[i].map((v,j)=>Math.round(lerp(v,S[Math.min(4,i+1)][j],k)))};
  plain=sheet(Q);back=sheet(Q);for(let i=0;i<Q*Q;i++){plain.p[i]=st[i]?rgb(74,82,112):rgb(42,34,56);back.p[i]=st[i]&&F[i]<1e9?rgb(...col(F[i]/Fm)):st[i]?rgb(74,82,112):rgb(42,34,56)}plain.put();back.put();
  LN={one:{id:'one',t:load(a),name:'무식한 드라군',c:CO,dk:'#4d1f08',spr:4},stuck:{id:'stuck',t:load(b),name:'무식한 드라군 연타 강제 이동',c:CR,dk:'#2a1450',spr:3},flow:{id:'flow',t:load(J.flow),name:'유체역학 드라군',c:CF,dk:'#0b2a26',spr:2}};
  // the game's own pictures live only on the computer that has the game
  try{SP=await get(V+'sprites.json');ground=lit(await pic(V+'ground.jpg'),'brightness(1.5) saturate(1.1)');spr={};for(const k of['one','stuck','flow']){const L=LN[k],r=await fetch(V+k+'.bin');if(!r.ok)throw Error(k);L.t.u=new Int16Array(await r.arrayBuffer());spr[L.spr]=lit(await pic(V+`sprites-${L.spr}.png`),'brightness(1.6) saturate(1.2)')}GAME=true}catch(e){for(const k in LN)LN[k].t.u=null}
  for(const k in LN){const L=LN[k],t=L.t;L.turns=turnsOf(t,PICK);L.cam=follow(L,470,470*860/1080)}{const t=LN.flow.t;LN.flow.walk=follow(LN.flow,1000,526,t.arr.indexOf(t.order[44]))}
  const O=LN.one.t,R=LN.stuck.t,Fl=LN.flow.t;
  HAB={one:[[330,1.6,'꽉 막힘ㅋㅋㅋ'],[1230,1.5,'아직도...?'],[2230,1.4,'바보들ㅋㅋ'],[O.last,9,'드디어 왔다!']],stuck:[[300,2.3,'딸깍딸깍딸깍!',INK,16],[1560,1.8,'연타해도 별 차이 없네ㅋㅋ'],[R.last,1.1,'헥헥...']],flow:[[800,1.3,'오? 빠진다!'],[1330,1.4,'쪼르르~',INK],[Fl.last,1.6,'와~!! 다 왔다!'],[Fl.last+470,3,'쿨쿨...',INK],[O.last,9,'이제 왔어?ㅋㅋ']]};
  GE=GAME?GLEAD+O.last/SG+GHOLD:0;B0=A1;C0=B0+BLEAD+O.last/SB+BHOLD;END=GE+C0+CLEN;const all=await(await fetch('shorts.js')).text();await Promise.all([`400 60px ${DO}`,`600 40px ${PX}`,`700 40px ${PX}`].map(q=>document.fonts.load(q,all)));return{end:END,ge:GE,game:GAME}})();
