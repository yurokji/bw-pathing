// Chase model. Rules and constants from the engine source; flat ground, nothing in the way.
const VS=16,VP=4.92,TICK=9,LOOK=120,NEAR=256,LIFE=720;
// px between the two collision boxes (scarab 5x5, probe 23x23)
const gap=(s,w)=>{const x=Math.max(0,Math.abs(s.x-w.x)-13),y=Math.max(0,Math.abs(s.y-w.y)-13);return Math.hypot(x,y)};
function lead(s,w){ // the engine's guess
  let dx=Math.abs(w.x-s.x),dy=Math.abs(w.y-s.y);if(dx<dy)[dx,dy]=[dy,dx];
  const d=dx/4<dy?dx+dy*3/8+dy*3/64+dy*3/256:dx;const t=Math.floor(d/(2*VS));
  return{x:w.x+w.vx*t,y:w.y+w.vy*t,t}}
function meet(s,w){ // where both arrive together: |r+vt| = VS*t
  const rx=w.x-s.x,ry=w.y-s.y,b=rx*w.vx+ry*w.vy,a=VS*VS-w.vx**2-w.vy**2,t=(b+Math.sqrt(b*b+a*(rx*rx+ry*ry)))/a;
  return{x:w.x+w.vx*t,y:w.y+w.vy*t,t}}
// worker(f) -> {x,y,vx,vy}; fix: {eye:look every frame, eq:solve the meeting point, unlock:re-aim when it stops}
function chase(start,worker,fix={},phase=0,max=LIFE){
  let s={...start},aim=null,lock=LOOK;const log=[];let w=worker(0);aim={x:w.x,y:w.y,t:0};
  for(let f=0;f<max;f++){w=worker(f);if(lock)lock--;const look=fix.eye||(f+phase)%TICK===0;
    if(look){const mov=w.vx||w.vy;
      if(mov&&gap(s,w)<=NEAR)aim=(fix.eq?meet:lead)(s,w);
      else if(lock===0||fix.unlock){if(aim.x!==w.x||aim.y!==w.y){aim={x:w.x,y:w.y,t:0};lock=LOOK}}
      if(gap(s,w)<=10){log.push({s:{...s},w,aim,look,hit:true});return{log,hit:f}}}
    log.push({s:{...s},w,aim,look});
    const dx=aim.x-s.x,dy=aim.y-s.y,d=Math.hypot(dx,dy);if(d<=VS){s={x:aim.x,y:aim.y}}else s={x:s.x+dx/d*VS,y:s.y+dy/d*VS}}
  return{log,hit:-1}}
if(typeof module!=='undefined')module.exports={chase,gap,lead,meet,VP};
