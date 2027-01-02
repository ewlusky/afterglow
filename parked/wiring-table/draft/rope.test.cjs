const{Rope}=require('./rope.js');const len=(r)=>{let s=0;for(let i=1;i<r.n;i++)s+=Math.hypot(r.x[i]-r.x[i-1],r.y[i]-r.y[i-1]);return s};const fin=(r)=>[...r.x,...r.y].every(Number.isFinite);let bad=0;const ok=(c,m)=>{console.log(c?'ok  ':'FAIL',m);if(!c)bad++};
let r=new Rope(0,0,300,0);let t=0;while(r.step(1/120)&&t<20)t+=1/120;ok(t<3,'still after '+t.toFixed(2)+' s, hangs '+(-Math.min(...r.y)).toFixed(0));
r.pluck(7,30);t=0;let mx=0;while(r.step(1/120)&&t<20){t+=1/120;mx=Math.max(mx,...r.y)}ok(t<3,'plucked: still after '+t.toFixed(2)+' s, up to '+mx.toFixed(0));
const y0=Array.from(r.y);for(let i=0;i<36000;i++)r.step(1/120);ok(y0.every((v,i)=>v===r.y[i]),'five minutes later: not moved at all');
for(let i=0;i<60;i++){r.ends(0,0,300+i*20,i*10);r.step(1/120)}ok(fin(r)&&Math.hypot(r.x[15]-1480,r.y[15]-590)<.01,'dragged 1300 away in half a second: holds, length '+len(r).toFixed(0)+' for '+Math.hypot(1480,590).toFixed(0));
r=new Rope(0,0,250,40);r.freeB=true;r.kick(-200,900);t=0;while(r.rest>6&&t<3){r.step(1/120);t+=1/120}ok(t<.6&&fin(r),'let go: reeled in after '+t.toFixed(2)+' s');
let s=Date.now();for(let k=0;k<200;k++){r=new Rope(0,0,300,k);for(let i=0;i<120;i++)r.step(1/120)}console.log('one fiber, one second:',((Date.now()-s)/200).toFixed(3),'ms');process.exit(bad?1:0)
