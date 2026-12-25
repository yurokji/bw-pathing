// The vertical cut (1080x1920). As in scenes.js every frame is a function of the time alone: render(t).
//   A  one dragoon, the one that turns back most in Original, next to the same dragoon in Flow (8x)
//   B  all 96 in three recordings from the order to the last arrival: one take, one camera, always 4x
//   C  the result
// The dragoons are the ones of the explaining page (overlay/explain/index.html). With the game's own pictures
// (bench-out/video/shot, see shot.py) the windows change over to the game and back while the same recording runs on.
const W=1080,H=1920,N=96,Q=512,MS=4096,FPS=23.81;
const CO='#ff9d2e',CR='#b98cff',CF='#35e6bd',STK='#ff4fc0',INK='#fff',SOFT='#c3cad6',KEY='#ffe14d',BG='#0d1016',PANEL='#171b26',SLOT='#262c38';
const DO='"Do Hyeon"',PX='"IBM Plex Sans KR"',DX=[1,-1,0,0,1,1,-1,-1],DY=[0,0,1,-1,1,-1,1,-1];
const cv=document.getElementById('v'),g=cv.getContext('2d');
const PICK=36,BACK=60,GATE=1000; // the dragoon; how many pixels farther from the goal count as turned back; x of the exit (facts.py)
const SA=8*FPS,SB=4*FPS,A0=.45,A1=12.9,BLEAD=1.1,BHOLD=.9,CLEN=4.6; // game frames per second in A and B, and the times
const bytes=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0)),fmt=n=>Math.round(n).toLocaleString('ko-KR');
const cl01=k=>k<0?0:k>1?1:k,ease=k=>(k=cl01(k),k*k*(3-2*k)),lerp=(a,b,k)=>a+(b-a)*k;
const upto=(a,f,h=e=>e)=>{let l=0,r=a.length;while(l<r){const m=l+r>>1;h(a[m])<=f?l=m+1:r=m}return l};
const rgb=(r,g,b,a=255)=>(a<<24|b<<16|g<<8|r)>>>0;
const sheet=n=>{const c=document.createElement('canvas');c.width=c.height=n;const q=c.getContext('2d'),m=q.createImageData(n,n);return{c,p:new Uint32Array(m.data.buffer),put(){q.putImageData(m,0,0)}}};
let LN,goal,F0,ground,spr,SP,GAME=false,plain,back,aims,AN,END,B0,C0;

// ---- a recording: positions every 8 frames (explain/4-pack.py), or every frame when the game's own record is there
const load=t=>{const v=new DataView(bytes(t.d).buffer),x=[],y=[],n=t.n;let p=0;
  for(let i=0;i<N;i++){const X=new Int16Array(n),Y=new Int16Array(n);X[0]=v.getInt16(p,true);Y[0]=v.getInt16(p+2,true);p+=4;for(let k=1;k<n;k++){X[k]=X[k-1]+v.getInt8(p++);Y[k]=Y[k-1]+v.getInt8(p++)}x.push(X);y.push(Y)}
  // stuck: in the last 24 frames not a quarter of what it could have walked
  const stk=[],ns=new Uint8Array(n);for(let i=0;i<N;i++){const S=new Uint8Array(n);for(let k=4;k<n&&k*8<=t.arr[i];k++)if(Math.hypot(x[i][k]-x[i][k-3],y[i][k]-y[i][k-3])<30){S[k]=1;ns[k]++}stk.push(S)}
  const ag=Array.from({length:N},()=>[]),rounds=[];for(const c of t.again){if(rounds.at(-1)!==c[0])rounds.push(c[0]);for(let j=1;j<c.length;j++)ag[c[j]].push(c[0])}
  const ways=Array.from({length:N},()=>[]);if(t.way){const w=new DataView(bytes(t.way).buffer);for(let q=0;q<w.byteLength;){const f=w.getInt16(q,true),u=w.getInt16(q+2,true),m=w.getInt16(q+4,true),a=[];q+=6;for(let j=0;j<m;j++,q+=4)a.push(w.getInt16(q,true),w.getInt16(q+2,true));ways[u].push([f,a])}}
  return{...t,u:null,x,y,stk,ns,ag,rounds,ways,order:[...t.arr].sort((a,b)=>a-b),last:t.stat.last}};
const at=(t,i,f)=>{if(t.u){const n=t.u.length/768-1;f=Math.max(0,Math.min(n,f));const a=f|0,b=Math.min(n,a+1),m=f-a,p=(a*96+i)*8,q=(b*96+i)*8;return[lerp(t.u[p],t.u[q],m),lerp(t.u[p+1],t.u[q+1],m)]}
  const k=Math.max(0,Math.min(t.n-1.001,f/8)),a=k|0,m=k-a;return[lerp(t.x[i][a],t.x[i][a+1],m),lerp(t.y[i][a],t.y[i][a+1],m)]};
const face=(t,i,f)=>{for(let k=Math.min(t.n-2,f/8|0),n=0;k>=0&&n<40;k--,n++){const dx=t.x[i][k+1]-t.x[i][k],dy=t.y[i][k+1]-t.y[i][k];if(Math.abs(dx)+Math.abs(dy)>3)return Math.atan2(dy,dx)}return -.8};
const arrived=(t,f)=>upto(t.order,f);
const inside=(t,f)=>{let n=0;for(let i=0;i<N;i++)if(at(t,i,f)[0]<=GATE)n++;return n};
const aimAt=(i,f)=>{const k=f/8|0;if(k<0||k>=AN)return null;const o=(i*AN+k)*6,x=aims.getInt16(o,true);return x<0?null:[x,aims.getInt16(o+2,true)]};
// ---- walking distance left to the goal, in pixels
const field=(st,cl,g0)=>{const F=new Int32Array(Q*Q).fill(1e9),B=[[g0]];F[g0]=0;
  for(let d=0;d<B.length;d++){const b=B[d];if(!b)continue;for(const c of b){if(F[c]!==d)continue;const x=c%Q,y=c/Q|0;for(let k=0;k<8;k++){const X=x+DX[k],Y=y+DY[k];if(X<0||Y<0||X>=Q||Y>=Q)continue;const n=Y*Q+X;if(!st[n]||(k>3&&(!st[y*Q+X]||!st[Y*Q+x])))continue;const v=d+(k>3?14:10)+(cl?[0,6,3,1][cl[n]]||0:0);if(v<F[n]){F[n]=v;(B[v]||(B[v]=[])).push(n)}}}}return F};
const left=(x,y)=>{const c=x>>3,r=y>>3;let v=F0[r*Q+c];if(v<1e9)return v*.8;for(let j=-3;j<=3;j++)for(let i=-3;i<=3;i++){const q=(r+j)*Q+c+i;if(q>=0&&q<Q*Q&&F0[q]<v)v=F0[q]}return v*.8};
// the frames at which a dragoon has come BACK pixels farther from the goal than it had been, once for each time it turned round
const turnsOf=(t,i)=>{const T=[],n=t.arr[i]/8|0;let e=left(t.x[i][0],t.y[i][0]),on=true;for(let k=0;k<=n;k++){const v=left(t.x[i][k],t.y[i][k]);if(on){if(v<=e)e=v;else if(v-e>=BACK){T.push(k*8);on=false;e=v}}else if(v>=e)e=v;else if(e-v>=BACK){on=true;e=v}}return T};

// ---- drawing
const text=(s,x,y,z,o={})=>{g.font=`${o.w||(o.f===DO?400:600)} ${z}px ${o.f||PX},"Malgun Gothic",sans-serif`;g.textAlign=o.a||'left';g.globalAlpha=o.o??1;if(o.edge){g.strokeStyle=o.edge;g.lineWidth=z*.2;g.lineJoin='round';g.strokeText(s,x,y)}g.fillStyle=o.c||INK;g.fillText(s,x,y);const w=g.measureText(s).width;g.globalAlpha=1;g.textAlign='left';return w};
const flag=(X,Y,z)=>{for(const[c,w]of[['#fff',.46],['#1c1a26',.18]]){g.strokeStyle=c;g.lineWidth=z*w;g.lineJoin='round';g.beginPath();g.moveTo(X,Y);g.lineTo(X,Y-z*2.4);g.lineTo(X+z*1.7,Y-z*1.8);g.lineTo(X,Y-z*1.2);g.stroke()}g.fillStyle='#1c1a26';g.fill()};
// a dragoon of the explaining page: four legs, a body and one blue eye that looks where it walks
const bug=(x,y,z,a,c,dk,w)=>{g.save();g.translate(x,y);g.rotate(a);g.scale(z,z);g.strokeStyle=dk;g.lineCap='round';g.lineWidth=.3;g.beginPath();for(const[sx,sy]of[[1,1],[1,-1],[-1,1],[-1,-1]]){g.moveTo(.3*sx,.3*sy);g.lineTo((.88+w*sx*sy)*sx,.88*sy)}g.stroke();g.fillStyle=c;g.beginPath();g.ellipse(0,0,.78,.6,0,0,7);g.fill();g.lineWidth=.13;g.stroke();g.fillStyle='#2450a4';g.beginPath();g.arc(.26,0,.24,0,7);g.fill();g.restore()};
const balloon=(R,X,Y,str,s,d,z=58)=>{const o=cl01(s/.08)*cl01((d-s)/.14);if(o<=0)return;const u=cl01(s/.24),k=1+2.2*(u-1)**3+1.2*(u-1)**2;g.font=`400 ${z}px ${DO}`;const w=g.measureText(str).width+z*1.1,h=z*1.62;let x=Math.max(R[0]+14,Math.min(R[0]+R[2]-14-w,X-w*.3))-X,y=-h-z*.7;if(Y+y<R[1]+8)y=R[1]+8-Y;g.save();g.translate(X,Y);g.scale(k,k);g.globalAlpha=o;g.beginPath();const tx=Math.max(x+z*.7,Math.min(x+w-z*1.3,-z*.1));g.roundRect(x,y,w,h,z*.42);g.moveTo(tx,y+h-3);g.lineTo(0,-2);g.lineTo(tx+z*.62,y+h-3);g.lineJoin='round';g.strokeStyle='#0b0f16';g.lineWidth=z*.2;g.stroke();g.fillStyle='#fff';g.fill();g.fillStyle='#10141c';g.textAlign='left';g.fillText(str,x+z*.55,y+h*.69);g.restore();g.globalAlpha=1};
const inMap=(c,R)=>{const h=c[2]*R[3]/R[2],lim=(v,s)=>s>MS?MS/2:Math.max(s/2,Math.min(MS-s/2,v));return[lim(c[0],c[2]),lim(c[1],h),c[2]]};
// one window on the map. o: pick (its dragoon is white and named), way (the paths found), num (orders given again), trail
const view=(R,L,f,cam,o,game)=>{const t=L.t,flow=L.id==='flow',[x0,y0,w0,h0]=R,k=w0/cam[2],X=x=>x0+(x-cam[0])*k+w0/2,Y=y=>y0+(y-cam[1])*k+h0/2,kk=Math.max(0,Math.min(t.n-1,f/8|0)),kn=Math.min(t.n-1,kk+1);
  g.fillStyle=game?BG:'#10131b';g.fillRect(x0,y0,w0,h0);
  if(game){const vx=Math.max(0,cam[0]-w0/k/2),vy=Math.max(0,cam[1]-h0/k/2),vw=Math.min(MS-vx,w0/k+2),vh=Math.min(MS-vy,h0/k+2);g.imageSmoothingEnabled=true;g.imageSmoothingQuality='high';g.drawImage(ground,vx,vy,vw,vh,X(vx),Y(vy),vw*k,vh*k)}
  else{g.imageSmoothingEnabled=false;g.drawImage((flow?back:plain).c,X(0),Y(0),MS*k,MS*k);g.imageSmoothingEnabled=true}
  const P=Array.from({length:N},(_,i)=>at(t,i,f)),far=!game&&18*k<11;
  if(o.way){const line=(i,c,w)=>{const p=P[i];if(t.arr[i]<=f)return;g.strokeStyle=c;g.lineWidth=w;g.lineJoin='round';g.beginPath();g.moveTo(X(p[0]),Y(p[1]));if(flow){const a=aimAt(i,f);if(!a)return;g.lineTo(X(a[0]),Y(a[1]));g.stroke();if(i===o.pick){g.beginPath();g.arc(X(a[0]),Y(a[1]),11*k,0,7);g.stroke()}return}
      const a=t.ways[i],n=upto(a,f,e=>e[0]);if(!n)return;const q=a[n-1][1];let b=0,d=1e9;for(let j=0;j<q.length;j+=2){const e=Math.hypot(q[j]-p[0],q[j+1]-p[1]);if(e<d){d=e;b=j}}for(let j=b;j<q.length;j+=2)g.lineTo(X(q[j]),Y(q[j+1]));g.stroke()};
    for(let i=0;i<N;i++)if(i!==o.pick)line(i,flow?'rgba(255,255,255,.28)':'rgba(255,215,140,.34)',Math.max(1.5,1.7*k));if(o.pick!=null)line(o.pick,'#fff',Math.max(3,3*k))}
  if(o.trail){const n=52,st=9;g.lineCap='round';let a=P[o.pick];for(let j=1;j<=n&&f-j*st>=0;j++){const b=at(t,o.pick,f-j*st);g.beginPath();g.moveTo(X(a[0]),Y(a[1]));g.lineTo(X(b[0]),Y(b[1]));for(const[c,w,o]of[['#12141c',12,.5],[KEY,6,.95]]){g.globalAlpha=(1-j/n)*o;g.strokeStyle=c;g.lineWidth=Math.max(4,w*k);g.stroke()}a=b}g.globalAlpha=1}
  const od=[...Array(N).keys()].filter(i=>{const x=X(P[i][0]),y=Y(P[i][1]),z=60*k+20;return x>x0-z&&y>y0-z&&x<x0+w0+z&&y<y0+h0+z}).sort((a,b)=>(a===o.pick)-(b===o.pick)||P[a][1]-P[b][1]),isStk=i=>t.stk[i][kk]&&t.arr[i]>f;
  if(game){for(const i of od){const s=isStk(i),me=i===o.pick;g.strokeStyle=me?'#fff':s?STK:L.c;g.lineWidth=(s||me?3.4:1.9)*Math.max(k,.7);g.beginPath();g.ellipse(X(P[i][0]),Y(P[i][1]+8),19*k,12*k,0,0,7);if(s){g.globalAlpha=.32;g.fillStyle=STK;g.fill();g.globalAlpha=1}g.stroke()}
    const n=t.u.length/768-1,F1=Math.max(0,Math.min(n,f))|0;for(const pass of[1,0])for(const i of od){const o8=(F1*96+i)*8,b=o8+(pass?5:2),fr=t.u[b+2];if(fr<0)continue;const m=SP[pass][fr&0x3fff],x=X(t.u[b]+P[i][0]-t.u[o8]),y=Y(t.u[b+1]+P[i][1]-t.u[o8+1]);g.globalAlpha=pass?.46:1;if(fr&0x4000){g.save();g.translate(x+m[2]*k,y);g.scale(-1,1);g.drawImage(spr[L.spr],m[0],m[1],m[2],m[3],0,0,m[2]*k,m[3]*k);g.restore()}else g.drawImage(spr[L.spr],m[0],m[1],m[2],m[3],x,y,m[2]*k,m[3]*k)}g.globalAlpha=1}
  const nums=[];for(const i of od){const x=X(P[i][0]),y=Y(P[i][1]),z=Math.max(far?8:11,18*k),me=i===o.pick;
    if(!game){const s=isStk(i),go=t.x[i][kn]!==t.x[i][kk]||t.y[i][kn]!==t.y[i][kk],w=go?Math.sin(f*.5+i)*.14:0;if(s){g.strokeStyle=STK;g.lineWidth=Math.max(2.5,4*k);g.beginPath();g.arc(x,y,z*1.22,0,7);g.stroke()}bug(x,y,me&&far?z*1.7:z,face(t,i,f),me?'#fff':L.c,L.dk,w)}
    if(o.num){const n=upto(t.ag[i],f);if(n){const d=f-t.ag[i][n-1];if(d<20&&!far){g.strokeStyle=`rgba(255,255,255,${1-d/20})`;g.lineWidth=3;g.beginPath();g.arc(x,y,Math.max(8,z)*(1.2+d/12),0,7);g.stroke()}if(!far&&t.arr[i]>f&&!me)nums.push([x,y-z*.95,n])}}}
  for(const[x,y,n]of nums)text(n,x,y,Math.max(20,Math.min(34,17*k)),{a:'center',w:700,edge:'#1c1a26',c:n<4?'#fff26b':n<10?'#ffb45a':'#ff8f80'});
  if(o.pick!=null){const x=X(P[o.pick][0]),y=Y(P[o.pick][1]),z=Math.max(14,18*k);if(o.ring){g.strokeStyle='#fff';g.lineWidth=Math.max(3,3*k);g.beginPath();g.arc(x,y,z*1.5,0,7);g.stroke()}if(!o.quiet)text(o.pick,x,y-z*(o.ring?1.75:1.3),Math.max(32,Math.min(46,20*k)),{f:DO,a:'center',edge:'#12141c'})}
  flag(X(goal[0]),Y(goal[1]),Math.max(16,30*k));return{X,Y,k,P}};
// the game's own picture comes in from the left at frame a and goes out to the right at frame b (sk: [[a, b], ..])
const pane=(R,L,f,cam,o,sk)=>{cam=inMap(cam,R);g.save();g.beginPath();g.rect(...R);g.clip();let M=view(R,L,f,cam,o,false);
  if(GAME)for(const[a,b]of sk){const w=R[2]*.045*(SB/60),e0=cl01((f-a)/w/1.4),e1=cl01((f-b)/w/1.4);if(e0<=0||e1>=1)continue;const x0=R[0]+R[2]*ease(e1),x1=R[0]+R[2]*ease(e0);g.save();g.beginPath();g.rect(x0,R[1],x1-x0,R[3]);g.clip();M=view(R,L,f,cam,o,true);g.restore();g.fillStyle=KEY;for(const[e,x]of[[e0,x1],[e1,x0]])if(e>0&&e<1)g.fillRect(x-3,R[1],6,R[3]);if(e0>=1&&e1<=0)text('실제 게임 화면',R[0]+R[2]-22,R[1]+R[3]-20,28,{a:'right',w:700,edge:'rgba(8,10,16,.9)'})}
  g.restore();return M};
// what is left of the way as a line from the start to the flag
const line=(y,h)=>{g.fillStyle=SLOT;g.fillRect(30,y+h/2-2,950,4);flag(996,y+h*.86,h*.3)};
const spot=p=>30+950*cl01(p);

// ---- A: one dragoon in two worlds
const SAY={one:[[150,.95,'막혔네?'],[420,.95,'저쪽인가?'],[960,1.05,'이쪽인가?'],[1262,.95,'아니네'],[1470,1.05,'아까 거긴가?'],[1740,1,'또 막혔다'],[2046,9,'이제 출구예요']],flow:[[18,.8,'출발!'],[2016,9,'먼저 왔어요']]};
const SKA=[[1090,1700]],SKB=[[590,1130],[1730,2150]];
const fA=s=>{const f=Math.max(0,s-A0)*SA;return f<2050?f:2050+(f-2050)*.06};
// the camera follows the middle of its way, not every step, but never lets it near the edge
const follow=(L,w,h)=>{const t=L.t,n=2300,X=new Float32Array(n),Y=new Float32Array(n),blur=(A,r)=>{const S=new Float64Array(n+1);for(let i=0;i<n;i++)S[i+1]=S[i]+A[i];return A.map((_,i)=>{const a=Math.max(0,i-r),b=Math.min(n,i+r+1);return(S[b]-S[a])/(b-a)})};let P=[];for(let f=0;f<n;f++){P.push(at(t,PICK,f));[X[f],Y[f]]=P[f]}
  let x=blur(blur(X,110),110),y=blur(blur(Y,110),110);for(let f=0;f<n;f++){x[f]=Math.max(P[f][0]-w*.3,Math.min(P[f][0]+w*.3,x[f]));y[f]=Math.max(P[f][1]-h*.24,Math.min(P[f][1]+h*.2,y[f]))}x=blur(x,26);y=blur(y,26);return f=>{f=Math.min(n-2,f);const a=f|0,m=f-a;return[lerp(x[a],x[a+1],m),lerp(y[a],y[a+1],m),w]}};
const sceneA=s=>{const f=fA(s),hw=620;
  text(`길 막힌 ${PICK}번 드라군`,W/2,168,98,{f:DO,a:'center',c:KEY});text('출발도 목적지도 같고, 길찾기만 다릅니다',W/2,232,38,{a:'center',c:SOFT,w:600});
  [LN.one,LN.flow].forEach((L,j)=>{const y=268+j*716,n=upto(L.turns,f),R=[0,y+76,W,hw-46],l=L.turns[n-1]??-1e9,hot=Math.max(0,1-(f-l)/90),done=L.t.arr[PICK]<=f;g.fillStyle=PANEL;g.fillRect(0,y,W,hw+82);
    g.fillStyle=L.c;g.fillRect(0,y,12,76);text(L.name,34,y+56,56,{f:DO,c:L.c});text('되돌아선 횟수',470,y+51,34,{c:SOFT,w:600});text(n+'번',704,y+58,64+22*hot,{f:DO,c:n?STK:INK});
    const M=pane(R,L,f,L.cam(f),{pick:PICK,way:1,trail:1},SKA),p=M.P[PICK],X=M.X(p[0]),Y=M.Y(p[1]);
    for(const[a,d,w]of SAY[L.id]){const u=(f-a)/SA,v=a>2000?(s-A0-a/SA):u;if(v>0&&v<d)balloon(R,X,Y-84,w,v,d,L.id==='flow'&&a>2000?66:58)}
    const ty=y+hw+34,q=1-left(...p)/L.max;line(ty,44);const x=spot(done?1:q);g.fillStyle=L.c;g.fillRect(30,ty+20,x-30,4);bug(x,ty+22,20,hot>0?Math.PI:0,'#fff',L.dk,Math.sin(f*.3)*.14)});
  text('되돌아섬: 목적지까지 남은 길이 60픽셀 넘게 다시 늘어난 것',W/2,1740,30,{a:'center',c:SOFT,w:600});text('8배속, OpenBW 엔진의 실제 이동 기록',W/2,1786,30,{a:'center',c:SOFT,w:600});
  const o=ease((s-A1+.32)/.3);if(o>0){g.fillStyle=`rgba(8,10,16,${o})`;g.fillRect(0,0,W,H)}};

// ---- B: all of them, from the order to the last arrival
const CAM=[[-1e9,-1e9,[620,2790,1250]],[60,420,[625,2085,1250]],[960,1240,[2048,1590,4500]],[1480,1700,[3340,1005,1500]],[2110,2330,[625,2060,1250]],[2560,2800,[2900,1330,2390]],[2900,3060,[3340,1005,1500]]];
const camB=f=>{let c=CAM[0][2];for(const[a,b,d]of CAM.slice(1)){const k=ease((f-a)/(b-a));if(k<=0)break;const w=c[2]*(d[2]/c[2])**k,m=Math.abs(c[2]-d[2])<1?k:(w-c[2])/(d[2]-c[2]);c=[lerp(c[0],d[0],m),lerp(c[1],d[1],m),w]}return c};
let SAYB;const sceneB=s=>{const f=(s-BLEAD)*SB,fr=Math.max(0,f),c=camB(f),far=c[2]>3000;
  const q=SAYB.filter(e=>e[0]<=f).at(-1)||SAYB[0],o=ease((f-q[0])/14+.15);text(q[1](fr),W/2,142,q[2]||74,{f:DO,a:'center',c:KEY,o});
  text(`4배속 고정, 자른 곳 없음      ${fmt(Math.min(fr,LN.one.t.last))}프레임, ${Math.floor(Math.min(fr,LN.one.t.last)/FPS)}초`,W/2,198,32,{a:'center',c:SOFT,w:600});
  ['one','stuck','flow'].forEach((id,j)=>{const L=LN[id],t=L.t,y=226+j*476,R=[0,y+66,W,358],n=arrived(t,fr),fin=fr>=t.last;g.fillStyle=PANEL;g.fillRect(0,y,W,470);
    g.fillStyle=L.c;g.fillRect(0,y,12,66);text(L.name,30,y+49,46,{f:DO,c:L.c});text(n,470,y+54,62,{f:DO,a:'right',c:INK});text('/96 도착',478,y+52,32,{c:SOFT,w:600});text(L.sub,W-24,y+45,27,{a:'right',c:SOFT,w:600});
    pane(R,L,fr,c,{pick:PICK,ring:far,num:id==='stuck'},SKB);
    if(fin){const u=(fr-t.last)/SB,k=1+.5*(1-ease(u/.18));g.font=`400 60px ${DO}`;const str=`전원 도착, ${Math.round(t.last/FPS)}초`,b=g.measureText(str).width+64;g.save();g.translate(32+b/2,R[1]+R[3]-84);g.scale(k,k);g.globalAlpha=cl01(u/.1);g.fillStyle=L.c;g.strokeStyle='#12141c';g.lineWidth=8;g.beginPath();g.roundRect(-b/2,-54,b,108,16);g.stroke();g.fill();g.globalAlpha=1;text(str,0,21,60,{f:DO,a:'center',c:'#12141c',o:cl01(u/.1)});g.restore()}
    const ty=y+424,kk=fr/8;line(ty,44);const a=Math.min(t.n-2,kk|0),m=Math.min(1,kk-a);for(let i=0;i<N;i++)if(i!==PICK){const p=t.arr[i]<=fr?1:lerp(L.prog[i][a],L.prog[i][a+1],m);g.globalAlpha=.8;g.fillStyle=L.c;g.beginPath();g.arc(spot(p),ty+5+34*((i*.618)%1),4.6,0,7);g.fill()}g.globalAlpha=1;const p=t.arr[PICK]<=fr?1:lerp(L.prog[PICK][a],L.prog[PICK][a+1],m);g.fillStyle='#fff';g.strokeStyle='#12141c';g.lineWidth=3;g.beginPath();g.arc(spot(p),ty+22,9,0,7);g.fill();g.stroke()});
  curves(fr);const e=1-ease(s/.3);if(e>0){g.fillStyle=`rgba(8,10,16,${e})`;g.fillRect(0,0,W,H)}};
// how many have arrived by now
const curves=f=>{const x=96,y=1692,w=884,h=168,fx=q=>x+w*q/3600,fy=n=>y+h-h*n/96;text('도착한 드라군',x,y-14,28,{c:SOFT,w:600});g.fillStyle='#2a313e';for(const n of[0,48,96]){g.fillRect(x,fy(n),w,n?1:2);text(n,x-14,fy(n)+9,26,{a:'right',c:SOFT,w:600})}
  for(const id of['one','stuck','flow']){const L=LN[id],e=Math.min(f,L.t.last);g.strokeStyle=L.c;g.lineWidth=5;g.lineJoin=g.lineCap='round';g.beginPath();g.moveTo(fx(0),fy(0));for(let q=0;q<e;q+=12)g.lineTo(fx(q),fy(arrived(L.t,q)));g.lineTo(fx(e),fy(arrived(L.t,e)));g.stroke();g.fillStyle=L.c;g.beginPath();g.arc(fx(e),fy(arrived(L.t,e)),8,0,7);g.fill()}};

// ---- C: the result
const sceneC=s=>{text('96기가 전부 도착하기까지',W/2,320,84,{f:DO,a:'center',c:KEY,o:ease(s*4)});text('게임 시간 기준, 짧을수록 빠름',W/2,384,34,{a:'center',c:SOFT,w:600,o:ease(s*4)});
  ['one','stuck','flow'].forEach((id,i)=>{const L=LN[id],y=450+i*250,v=L.t.last/FPS,k=ease((s-.15-i*.22)/.7),w=(W-120)*v/LN.one.t.last*FPS*k;text(L.name,60,y+44,54,{f:DO,o:ease(s*4)});text(L.sub,60+(g.font=`400 54px ${DO}`,g.measureText(L.name).width)+20,y+42,30,{c:SOFT,w:600,o:ease(s*4)});g.fillStyle=SLOT;g.fillRect(60,y+68,W-120,96);g.fillStyle=L.c;g.beginPath();g.roundRect(60,y+68,Math.max(1,w),96,[0,10,10,0]);g.fill();text(Math.round(v*k)+'초',60+w-22,y+142,76,{f:DO,a:'right',c:'#12141c',o:cl01(k*3)})});
  const o=ease((s-1.25)/.35),y=1240;g.globalAlpha=o;g.fillStyle=PANEL;g.beginPath();g.roundRect(60,y,W-120,262,20);g.fill();bug(168,y+132,64,-.5+.25*Math.sin(s*3),'#fff','#a8571c',Math.sin(s*12)*.12);g.globalAlpha=1;
  text(`${PICK}번 드라군이 되돌아선 횟수`,276,y+76,42,{c:SOFT,w:600,o});const a=text('오리지널',276,y+190,48,{f:DO,o});text(LN.one.turns.length+'번',276+a+18,y+198,104,{f:DO,c:STK,o});const b=text('Flow',690,y+190,48,{f:DO,o});text(LN.flow.turns.length+'번',690+b+18,y+198,104,{f:DO,c:CF,o});
  text('몸도 걸음도 그대로, 길찾기만 바꿨습니다',W/2,1590,46,{a:'center',w:700,o:ease((s-1.9)/.35)});text('개인 연구이며 Blizzard Entertainment와 관련이 없습니다',W/2,1660,28,{a:'center',c:SOFT,w:600,o:ease((s-1.9)/.35)});const e=1-ease(s/.25);if(e>0){g.fillStyle=`rgba(8,10,16,${e})`;g.fillRect(0,0,W,H)}};

window.render=t=>{g.globalAlpha=1;g.fillStyle=BG;g.fillRect(0,0,W,H);if(t<A1)sceneA(t);else if(t<C0)sceneB(t-B0);else sceneC(t-C0)};
// what the sound follows (shorts.py): [seconds, kind, lane, number]
window.cues=()=>{const E=[],tA=f=>A0+f/SA,tB=f=>B0+BLEAD+f/SB;E.push([tA(0),'go','flow',0]);for(const f of LN.one.turns)if(f<2040)E.push([tA(f),'turn','one',0]);E.push([tA(LN.flow.t.arr[PICK]),'home','flow',0],[B0+BLEAD,'go','all',0]);for(const id of['one','stuck','flow']){const t=LN[id].t;t.order.forEach((f,n)=>E.push([tB(f),'arrive',id,n]));E.push([tB(t.last),'all',id,0])}LN.stuck.t.rounds.forEach((f,n)=>E.push([tB(f),'again','stuck',n]));E.push([C0,'result','all',0]);return{end:END,A1,B0,C0,cues:E.sort((a,b)=>a[0]-b[0])}};
// the numbers on the screen, for the check in shorts.py
window.facts=()=>Object.fromEntries(Object.entries(LN).map(([k,L])=>[k,{last:L.t.last,sec:L.t.last/FPS,turns:L.turns,pick:L.t.arr[PICK],out:Math.max(...Array.from({length:N},(_,i)=>{let q=0;while(L.t.x[i][q]<=GATE)q++;return q*8})),most:Array.from({length:N},(_,i)=>turnsOf(L.t,i).length).map((n,i)=>[n,i]).sort((a,b)=>b[0]-a[0]).slice(0,3)}]));

const get=async p=>{const r=await fetch(p);if(!r.ok)throw Error(p+' '+r.status);return r.json()},pic=async p=>createImageBitmap(await(await fetch(p)).blob());
window.ready=(async()=>{const E='/bench-out/explain/',V='/bench-out/video/shot/',[J,a,b]=await Promise.all(['flow','orig-one','orig-stuck'].map(p=>get(E+p+'.json')));goal=J.goal;aims=new DataView(bytes(J.flow.aims).buffer);AN=J.flow.aimn;
  const bits=bytes(J.grid),st=new Uint8Array(Q*Q),cl=new Uint8Array(Q*Q).fill(9);for(let i=0;i<Q*Q;i++)st[i]=bits[i>>3]>>(i&7)&1;{const q=[];for(let i=0;i<Q*Q;i++)if(!st[i]){cl[i]=0;q.push(i)}for(let h=0;h<q.length;h++){const c=q[h];if(cl[c]>3)continue;const x=c%Q,y=c/Q|0;for(let k=0;k<8;k++){const X=x+DX[k],Y=y+DY[k];if(X<0||Y<0||X>=Q||Y>=Q)continue;const n=Y*Q+X;if(cl[n]>cl[c]+1){cl[n]=cl[c]+1;q.push(n)}}}}
  const g0=(goal[1]>>3)*Q+(goal[0]>>3),F=field(st,cl,g0);F0=field(st,null,g0);let Fm=0;for(const v of F)if(v<1e9&&v>Fm)Fm=v;
  // the map of the explaining page: grey for Original, the distance left in colors for Flow (yellow near, navy far)
  const S=[[247,234,134],[126,208,176],[52,146,186],[38,84,166],[31,47,111]],col=f=>{f=Math.min(.999,Math.floor(f*26)/25)*4;const i=f|0,k=f-i;return S[i].map((v,j)=>Math.round(lerp(v,S[Math.min(4,i+1)][j],k)))};
  plain=sheet(Q);back=sheet(Q);for(let i=0;i<Q*Q;i++){plain.p[i]=st[i]?rgb(74,82,112):rgb(42,34,56);back.p[i]=st[i]&&F[i]<1e9?rgb(...col(F[i]/Fm)):st[i]?rgb(74,82,112):rgb(42,34,56)}plain.put();back.put();
  LN={one:{id:'one',t:load(a),name:'오리지널',sub:'처음 한 번만 명령',c:CO,dk:'#4d1f08',spr:4},stuck:{id:'stuck',t:load(b),name:'오리지널+재지정',sub:'막히면 1초마다 다시 찍기',c:CR,dk:'#2a1450',spr:3},flow:{id:'flow',t:load(J.flow),name:'Flow',sub:'처음 한 번만 명령',c:CF,dk:'#0b2a26',spr:2}};
  // the game's own pictures live only on the computer that has the game
  try{SP=await get(V+'sprites.json');ground=await pic(V+'ground.jpg');spr={};for(const k of['one','stuck','flow']){const L=LN[k],r=await fetch(V+k+'.bin');if(!r.ok)throw Error(k);L.t.u=new Int16Array(await r.arrayBuffer());spr[L.spr]=await pic(V+`sprites-${L.spr}.png`)}GAME=true}catch(e){for(const k in LN)LN[k].t.u=null}
  let max=0;for(const k in LN)for(let i=0;i<N;i++)max=Math.max(max,left(LN[k].t.x[i][0],LN[k].t.y[i][0]));
  for(const k in LN){const L=LN[k],t=L.t;L.turns=turnsOf(t,PICK);L.max=max;L.cam=follow(L,620,620*574/1080);L.prog=Array.from({length:N},(_,i)=>Float32Array.from({length:t.n},(_,j)=>1-left(t.x[i][j],t.y[i][j])/max))}
  const O=LN.one.t,R=LN.stuck.t,Fl=LN.flow.t,out=facts().flow.out,half=O.order[47];
  SAYB=[[-1e9,()=>'이번엔 96기 전부'],[250,()=>'출구 하나로 몰립니다'],[600,()=>'분홍 테두리 = 막힌 드라군'],[1010,f=>`출구를 나간 수, ${N-inside(O,f)} 대 ${N-inside(Fl,f)}`],[out,()=>'Flow는 전원 출구 통과'],[out+215,f=>`오리지널은 아직 ${inside(O,f)}기가 출구 안`],[Fl.last,()=>'Flow 전원 도착'],[Fl.last+190,f=>`오리지널은 이제 ${arrived(O,f)}기 도착`],[2480,f=>`목적지를 ${upto(R.rounds,f)}번 다시 찍어도`],[2800,()=>'크게 달라지지 않습니다'],[R.last,()=>`재지정은 Flow보다 ${Math.round((R.last-Fl.last)/FPS)}초 늦음`],[O.last,()=>`오리지널은 Flow보다 ${Math.round((O.last-Fl.last)/FPS)}초 늦음`]];
  B0=A1;C0=B0+BLEAD+O.last/SB+BHOLD;END=C0+CLEN;const all=await(await fetch('shorts.js')).text();await Promise.all([`400 60px ${DO}`,`600 40px ${PX}`,`700 40px ${PX}`].map(q=>document.fonts.load(q,all)));return{end:END,game:GAME}})();
