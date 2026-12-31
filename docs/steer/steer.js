/* Steer, a drawing that plays: the pad as a stretched weave. Prism's own C code makes the sound, and its face shows what moves. */
(async()=>{
const W=1133,H=744,M=DATA.module,rows=M.rows,ix={};rows.forEach((r,i)=>ix[r.key]=i);const F=M.look.face;
const im={},load=f=>new Promise(k=>{const i=new Image;i.onload=()=>k(im[f]=i);i.onerror=()=>k();i.src=DATA.files[f]});await Promise.all(Object.keys(DATA.files).map(load));
/* ---- the sound */
const env={sin:Math.sin,cos:Math.cos,exp:Math.exp,exp2f:x=>2**x,expf:Math.exp,log2f:Math.log2,logf:Math.log,sinf:Math.sin,cosf:Math.cos,powf:Math.pow,fmodf:(a,b)=>a%b};let E,rate=48000;const bin=Uint8Array.from(atob(DATA.wasm),c=>c.charCodeAt(0));
const at={};rows.forEach(r=>at[r.key]=r.def);const said={};
const tell=(k,v)=>{v=Math.min(1,Math.max(0,v));if(said[k]!==v){said[k]=v;E.say(6,0,ix[k],v)}};
const boot=async r=>{rate=r;try{E=(await WebAssembly.instantiate(bin,{env})).instance.exports}catch(_){E=JSENGINE(env)}E.open(r);for(const k in said)delete said[k];rows.forEach(q=>tell(q.key,at[q.key]))};await boot(48000);
const V=()=>new Float32Array(E.memory.buffer,E.view(),128);let ac=null,node=null,chord=false,ids=1,held=[];
const CH=[[45,52,57,64],[41,53,57,60],[48,55,60,64],[43,50,59,62]];let ci=0,chT=0;
const sing=on=>{held.forEach(i=>E.say(2,i,0,.3));held=[];if(on)held=CH[ci%4].map(n=>{const i=ids++;E.say(1,i,n,.72);return i})};
const audio=()=>{if(ac){ac.resume();return}const A=window.AudioContext||window.webkitAudioContext;if(!A)return;try{ac=new A({latencyHint:'interactive'})}catch(e){return}
 boot(ac.sampleRate).then(()=>{if(chord)sing(true);node=ac.createScriptProcessor(512,0,2);node.onaudioprocess=e=>{const a=e.outputBuffer.getChannelData(0),b=e.outputBuffer.getChannelData(1);for(let i=0;i<a.length;i+=128){E.render(128);a.set(new Float32Array(E.memory.buffer,E.left(),128),i);b.set(new Float32Array(E.memory.buffer,E.right(),128),i)}};node.connect(ac.destination);ac.resume()})};
/* ---- what is tied to it: way 0 across, 1 up, 2 press; far -1 .. 1 */
let ties=[{k:'formant',way:0,far:.45},{k:'shimmer',way:0,far:-.5},{k:'stretch',way:1,far:.5},{k:'tilt',way:1,far:.35},{k:'drive',way:2,far:.6}];
const CAN=['stretch','formant','tilt','air','shimmer','odd','focus','decay','drive','vibrato','spread','level'];
const WC=['#4FD8FF','#FF6FB0','#FFD27A'],WN=['Sideways','Up and down','Press'],INK='#A78BFF',CREAM='#F3EAD9',QUIET='#8F93A8';
const steer={on:0,x0:.5,y0:.5,x:.5,y:.5,z:0,a:0,u:0,p:0,from:[0,0]},lane=[0,0,0];let hold=false,face='steer',choose=null,pick=0;
const sway=[0,0,0,0];      /* the weave's own swing: place and speed, sideways and up */
const P={x:26,y:78,s:548},A={x:600,y:78,w:508},L={x:604,y:436,s:236};
const kept=()=>!steer.on&&(steer.a!==0||steer.u!==0);
const way=(p,p0,s)=>{const d=p-p0,room=Math.max(.15,d<0?p0:1-p0);return s+d/room*(d<0?1+s:1-s)};
function land(x,y,z){steer.on=1;steer.x0=steer.x=x;steer.y0=steer.y=y;steer.from=hold?[steer.a,steer.u]:[0,0];move(x,y,z)}
function move(x,y,z){steer.x=x;steer.y=y;steer.z=z;const c=v=>Math.max(-1,Math.min(1,v));steer.a=c(way(x,steer.x0,steer.from[0]));steer.u=c(way(1-y,1-steer.y0,steer.from[1]));steer.p=z}
function lift(){steer.on=0;steer.p=0;if(!hold)steer.a=steer.u=0}
function letgo(){steer.a=steer.u=0;if(!steer.on)steer.p=0}
/* ---- time */
let T=0;function step(dt){T+=dt;const go=1-Math.exp(-dt/.03),to=[steer.a,steer.u,steer.p];for(let i=0;i<3;i++){lane[i]+=(to[i]-lane[i])*go;if(Math.abs(lane[i]-to[i])<.001)lane[i]=to[i]}
 const v={};rows.forEach(r=>v[r.key]=at[r.key]);for(const t of ties)v[t.k]+=t.far*lane[t.way];for(const k in v)tell(k,v[k]);now=v;
 const n4=Math.max(1,Math.ceil(dt/.004));for(let q=0;q<n4;q++){const h=dt/n4;for(const i of[0,1]){const t=i?steer.u:steer.a,w=steer.on?26:15,d=steer.on?.62:.10;sway[2+i]+=h*(w*w*(t-sway[i])-2*d*w*sway[2+i]);sway[i]+=h*sway[2+i]}}
 if(chord){chT+=dt;if(chT>5){chT=0;ci++;sing(true)}}
 if(!node)for(let n=Math.min(.05,dt)*rate;n>0;n-=128)E.render(128)}
let now={...at};const val=k=>Math.min(1,Math.max(0,now[k]));
/* ---- drawing */
const cv=document.getElementById('c'),q=cv.getContext('2d');let S=1,D=1;const fit=()=>{D=Math.min(2.5,devicePixelRatio||1);const w=Math.min(innerWidth,innerHeight*W/H);S=w/W;cv.style.width=w+'px';cv.style.height=H*S+'px';cv.width=Math.round(w*D);cv.height=Math.round(H*S*D)};fit();addEventListener('resize',fit);
const txt=(s,x,y,z,c=CREAM,al='left',w=600)=>{q.font=`${w} ${z}px "Instrument Sans",ui-rounded,"SF Pro Rounded",system-ui,sans-serif`;q.textAlign=al;q.textBaseline='middle';q.fillStyle=c;q.fillText(s,x,y);return q.measureText(s).width};
const box=(x,y,w,h,r)=>{q.beginPath();q.roundRect(x,y,w,h,r)};const hex=(h,a)=>h+Math.round(255*Math.min(1,Math.max(0,a))).toString(16).padStart(2,'0');
const mixc=(a,b,t)=>'#'+[1,3,5].map(i=>Math.round(parseInt(a.slice(i,i+2),16)*(1-t)+parseInt(b.slice(i,i+2),16)*t).toString(16).padStart(2,'0')).join('');
const name=k=>rows[ix[k]].name;
function button(x,y,w,h,s,on,c=INK){box(x,y,w,h,h/2);const g=q.createLinearGradient(0,y,0,y+h);on?(g.addColorStop(0,mixc(c,'#ffffff',.18)),g.addColorStop(1,mixc(c,'#000000',.18))):(g.addColorStop(0,'#2A2B3A'),g.addColorStop(1,'#1B1C28'));q.fillStyle=g;q.fill();q.strokeStyle=on?mixc(c,'#ffffff',.5):'#40425A';q.lineWidth=1.2;q.stroke();txt(s,x+w/2,y+h/2+1,17,on?'#14101F':CREAM,'center',650)}
/* where a point of the weave stands: the frame holds its edges, a finger drags it along, and pressing draws it in */
function bent(u,v,out){const hx=Math.sin(Math.PI*u),hy=Math.sin(Math.PI*v),pin=Math.pow(hx*hy,.75),X=steer.on||kept()||Math.abs(sway[0])+Math.abs(sway[1])>.001,cx=steer.on?steer.x0:.5,cy=steer.on?steer.y0:.5;let dx=0,dy=0,near=0;
 if(X){const gx=sway[0]*(sway[0]>0?1-cx:cx),gy=-sway[1]*(sway[1]>0?cy:1-cy);const r=Math.hypot(u-cx,v-cy),edge=Math.pow(Math.sin(Math.PI*cx)*Math.sin(Math.PI*cy),.75)||1,k=Math.min(1,Math.exp(-r*r/.15)*pin/Math.max(.25,edge));dx=gx*k;dy=gy*k;near=k*k*Math.min(1,1.6*Math.hypot(gx,gy)+(steer.on?.25:0))}
 const fx=steer.on?steer.x:.5+sway[0]*.5,fy=steer.on?steer.y:.5-sway[1]*.5,ux=u+dx-fx,uy=v+dy-fy,rr=ux*ux+uy*uy,pull=(steer.on?.16:0)+lane[2]*.62;if(pull>.01){const k=Math.exp(-rr/(.012+.03*lane[2]))*pull;dx-=ux*k;dy-=uy*k;near=Math.max(near,k)}
 const idle=.0022*Math.sin(T*1.1+u*7+v*5)*pin;out[0]=u+dx+idle;out[1]=v+dy+idle*.8;out[2]=near;return out}
function weave(){const{x,y,s}=P,N=19,K=44,o=[0,0,0];q.save();box(x,y,s,s,30);q.clip();
 const g=q.createRadialGradient(x+s*.5,y+s*.45,20,x+s*.5,y+s*.5,s*.8);g.addColorStop(0,'#1A1530');g.addColorStop(.6,'#0E0C1B');g.addColorStop(1,'#07060E');q.fillStyle=g;q.fillRect(x,y,s,s);
 /* the side it leans to fills with that way's light */
 for(const[a,c,x0,y0,x1,y1]of[[sway[0],WC[0],0,0,1,0],[-sway[0],WC[0],1,0,0,0],[sway[1],WC[1],0,1,0,0],[-sway[1],WC[1],0,0,0,1]])if(a>.01){const h=q.createLinearGradient(x+x0*s,y+y0*s,x+x1*s,y+y1*s);h.addColorStop(.35,hex(c,0));h.addColorStop(1,hex(c,.34*Math.min(1,a)));q.fillStyle=h;q.fillRect(x,y,s,s)}
 q.lineCap='round';q.lineJoin='round';const m=8;
 for(const dir of[0,1])for(let i=0;i<N;i++){const f=(i+.5)/N,pts=[];let hot=0;for(let j=0;j<=K;j++){const t=j/K;dir?bent(f,t,o):bent(t,f,o);pts.push([x+m+o[0]*(s-2*m),y+m+o[1]*(s-2*m),o[2]]);hot=Math.max(hot,o[2])}
  const lean=Math.min(1,Math.abs(sway[dir])),c=WC[dir],b=.34+.26*lean+.42*hot;
  const line=(w,a,col)=>{q.beginPath();pts.forEach((p,j)=>q[j?'lineTo':'moveTo'](p[0],p[1]));q.lineWidth=w;q.globalAlpha=a;q.strokeStyle=col;q.stroke()};
  q.globalCompositeOperation='lighter';if(hot>.05||lean>.03)line(7,.10*b+.10*hot,c);line(1.5,Math.min(.95,b),mixc(c,'#6B63A8',.55*(1-Math.max(lean,hot))));
  if(hot>.15){for(let j=1;j<pts.length;j++){const h=Math.max(0,pts[j][2]-.1);if(h<=0)continue;q.beginPath();q.moveTo(pts[j-1][0],pts[j-1][1]);q.lineTo(pts[j][0],pts[j][1]);q.lineWidth=1.5+1.6*h;q.globalAlpha=Math.min(1,h*1.1);q.strokeStyle=mixc(c,'#ffffff',.55*h);q.stroke()}}}
 q.globalAlpha=1;
 if(steer.on||kept()){const fx=x+(steer.on?steer.x:.5+sway[0]*.5)*s,fy=y+(steer.on?steer.y:.5-sway[1]*.5)*s,r=54+110*lane[2],h=q.createRadialGradient(fx,fy,0,fx,fy,r);h.addColorStop(0,hex(mixc('#CFC4FF',WC[2],lane[2]),.50+.45*lane[2]));h.addColorStop(.35,hex(mixc(INK,WC[2],lane[2]),.22+.25*lane[2]));h.addColorStop(1,hex(INK,0));q.fillStyle=h;q.fillRect(x,y,s,s);
  if(!steer.on){q.globalCompositeOperation='source-over';const p=q.createRadialGradient(fx-4,fy-5,1,fx,fy,15);p.addColorStop(0,'#FFF3D0');p.addColorStop(.4,'#F0B64A');p.addColorStop(1,'#7A4A10');q.shadowColor='#000';q.shadowBlur=14;q.shadowOffsetY=6*D;q.fillStyle=p;q.beginPath();q.arc(fx,fy,14,0,7);q.fill();q.shadowColor='transparent';q.shadowOffsetY=0;q.shadowBlur=0}}
 q.globalCompositeOperation='source-over';q.restore();
 /* the frame wears the player's colour; held, its corners are pinned */
 box(x+1,y+1,s-2,s-2,29);q.lineWidth=2.5;q.strokeStyle=hex(INK,steer.on?1:.7);q.stroke();
 if(hold)for(const[a,b]of[[0,0],[1,0],[0,1],[1,1]]){const cx=x+22+a*(s-44),cy=y+22+b*(s-44),p=q.createRadialGradient(cx-2,cy-3,1,cx,cy,9);p.addColorStop(0,'#FFF3D0');p.addColorStop(.45,'#F0B64A');p.addColorStop(1,'#7A4A10');q.fillStyle=p;q.beginPath();q.arc(cx,cy,8,0,7);q.fill()}
 plaques()}
/* the names stand on the side that turns them up, each with its knob's own travel */
function plaques(){const{x,y,s}=P,side=[[],[],[],[],[]];for(const t of ties)side[t.way===2?4:t.way*2+(t.far<0?1:0)].push(t);
 const one=(t,cx,cy,al)=>{const c=WC[t.way],w=104,h=40,X=al==='right'?cx-w:al==='left'?cx:cx-w/2,Y=cy-h/2,a=Math.abs(lane[t.way]);box(X,Y,w,h,11);q.fillStyle='rgba(9,8,18,.80)';q.fill();q.strokeStyle=hex(c,.30+.7*a);q.lineWidth=1.3;q.stroke();txt(name(t.k),X+w/2,Y+14,15,mixc(CREAM,c,.25*a),'center',650);
  const bx=X+12,bw=w-24,by=Y+29;q.lineCap='round';q.lineWidth=4;q.strokeStyle='#34324A';q.beginPath();q.moveTo(bx,by);q.lineTo(bx+bw,by);q.stroke();const p0=at[t.k],p1=val(t.k);q.strokeStyle=c;q.beginPath();q.moveTo(bx+bw*Math.min(p0,p1),by);q.lineTo(bx+bw*Math.max(p0,p1)+.01,by);q.stroke();q.fillStyle='#fff';q.beginPath();q.arc(bx+bw*p1,by,4.2,0,7);q.fill()};
 const col=(L,cx,al)=>L.forEach((t,i)=>one(t,cx,y+s/2+(i-(L.length-1)/2)*48,al)),row=(L,cy)=>L.forEach((t,i)=>one(t,x+s/2+(i-(L.length-1)/2)*112,cy,'mid'));
 col(side[0],x+s-10,'right');col(side[1],x+10,'left');row(side[2],y+30);row(side[3],y+s-30);if(side[4].length&&!(steer.on&&steer.z<.05&&0)){const L=side[4];L.forEach((t,i)=>one(t,x+s/2+(i-(L.length-1)/2)*112,y+s-(side[3].length?78:30),'mid'));if(!steer.on&&!kept())txt('press',x+s/2,y+s-(side[3].length?110:62),13,hex(WC[2],.9),'center',600)}
 if(!ties.length){txt('Nothing hangs on it yet',x+s/2,y+s/2-20,20,CREAM,'center');txt('Tap “Choose knobs”',x+s/2,y+s/2+10,16,QUIET,'center',500)}}
/* the notes side, plain: the pad as it plays */
function notes(){const{x,y,s}=P;const n=5,g=8,c=(s-g*(n-1))/n,SC=[0,2,4,5,7,9,11];for(let r=0;r<n;r++)for(let i=0;i<n;i++){const k=(n-1-r)*3+i,root=k%7===0,X=x+i*(c+g),Y=y+r*(c+g),h=q.createLinearGradient(X,Y,X+c*.3,Y+c),b=root?'#E9C46A':INK;h.addColorStop(0,mixc(b,'#ffffff',.12));h.addColorStop(1,mixc(b,'#0B0916',.55));q.fillStyle=h;box(X,Y,c,c,20);q.globalAlpha=.8;q.fill();q.globalAlpha=1;q.strokeStyle=hex('#ffffff',.25);q.lineWidth=1.2;q.stroke();txt(['C','D','E','F','G','A','B'][k%7],X+14,Y+c-18,15,hex('#ffffff',.8))}}
/* ---- Prism's own face, small */
function prism(){const v=V(),k=A.w/1000,h=F.height*k;q.save();box(A.x,A.y,A.w,h,18);q.clip();q.translate(A.x,A.y);q.scale(k,k);q.drawImage(im[F.art],0,0,1000,F.height);
 for(const i of F.items){if(i.as==='picture'){const p=i.row?val(i.row):v[i.by],o=i.move==='show'?i.to*p:i.move==='fade'?1+(i.to-1)*p:1;if(o<=.004)continue;q.globalAlpha=Math.min(1,o);q.globalCompositeOperation=i.blend==='add'?'lighter':'source-over';q.drawImage(im[i.file],i.x+(i.move==='right'?i.to*p:0),i.y-(i.move==='up'?i.to*p:0),i.w,i.h)}else if(i.as==='value'){q.globalAlpha=1;q.globalCompositeOperation='source-over';txt(String(Math.round(val(i.row)*100)),i.x+i.w/2,i.y+i.h/2,24,i.color,'center')}}
 q.restore();q.globalAlpha=1;q.globalCompositeOperation='source-over';box(A.x,A.y,A.w,h,18);q.strokeStyle='#3A3C52';q.lineWidth=1.2;q.stroke()}
/* ---- the Lightpad's 25 lights. The same sum goes to the real one */
const rgb=h=>[1,3,5].map(i=>parseInt(h.slice(i,i+2),16)/255);
function lights(){const out=[],A0=rgb(WC[0]),B0=rgb(WC[1]),G=rgb(WC[2]),I=rgb(INK),used=[0,0,0,0];for(const t of ties)if(t.way<2)used[t.way*2]=used[t.way*2+1]=1;const press=ties.some(t=>t.way===2),live=steer.on||kept(),a=lane[0],u=lane[1],fx=steer.on?steer.x*5-.5:2+2*a,fy=steer.on?steer.y*5-.5:2-2*u;
 for(let i=0;i<25;i++){const c=i%5,r=i/5|0,X=(c-2)/2,Y=(2-r)/2;let o=[0,0,0];const add=(k,w)=>{for(let j=0;j<3;j++)o[j]+=k[j]*w};
  if(face==='notes'){const k=(4-r)*3+c;add(k%7===0?rgb('#E9C46A'):I,k%7===0?.9:.35)}
  else if(!live&&Math.abs(a)+Math.abs(u)<.02){const b=.5+.5*Math.sin(T*1.9);if(c===2&&r===2)add(press?G:I,.16+.34*b);if(r===2&&(c===4||c===0)&&used[0])add(A0,c===4?.62:.24);if(c===2&&(r===0||r===4)&&used[2])add(B0,r===0?.62:.24)}
  else{const ta=Math.max(0,X*a),tu=Math.max(0,Y*u);add(A0,.03+.85*ta*Math.abs(a)+.25*ta);add(B0,.03+.85*tu*Math.abs(u)+.25*tu);const d=Math.hypot(c-fx,r-fy),n=Math.max(0,1-d/(1.25+.75*lane[2]));add(I,.55*n);add([1,1,1],n*n*(.45+.55*lane[2]));if(lane[2]>.02)add(G,.8*lane[2]*n)}
  if(face!=='notes'&&hold&&(c%4===0)&&(r%4===0))add(rgb('#F0A030'),.75*(.8+.2*Math.sin(T*2.4)));out.push(o.map(v=>Math.min(1,v)))}return out}
function lightpad(){const{x,y,s}=L,g=6,c=(s-34-g*4)/5;q.fillStyle='#000';q.shadowColor='#000';q.shadowBlur=22;box(x,y,s,s,16);const b=q.createLinearGradient(x,y,x+s,y+s);b.addColorStop(0,'#2B2C33');b.addColorStop(.5,'#15161B');b.addColorStop(1,'#0C0D11');q.fillStyle=b;q.fill();q.shadowBlur=0;q.shadowColor='transparent';q.strokeStyle='#4A4C57';q.lineWidth=1.2;q.stroke();
 lights().forEach((o,i)=>{const X=x+17+(i%5)*(c+g),Y=y+17+(i/5|0)*(c+g),e=o.map(v=>Math.round(255*(.05+.95*Math.pow(v,.72)))),C=`rgb(${e})`,m=Math.max(...o);q.fillStyle='#17181E';box(X,Y,c,c,6);q.fill();const h=q.createRadialGradient(X+c/2,Y+c/2,2,X+c/2,Y+c/2,c*.78);h.addColorStop(0,C);h.addColorStop(1,`rgba(${e},.35)`);q.fillStyle=h;box(X,Y,c,c,6);q.fill();if(m>.3){q.globalCompositeOperation='lighter';const w=q.createRadialGradient(X+c/2,Y+c/2,c*.3,X+c/2,Y+c/2,c*1.2);w.addColorStop(0,`rgba(${e},${.3*m})`);w.addColorStop(1,`rgba(${e},0)`);q.fillStyle=w;q.fillRect(X-c,Y-c,c*3,c*3);q.globalCompositeOperation='source-over'}});
 txt('What the Lightpad shows',x+s/2,y+s+20,14,QUIET,'center',500)}
/* ---- choosing: a way first, then the knobs that hang on it. A knob shows where it stands, and how far this way takes it */
const CX=A.x,CY=140,CW=A.w,KW=CW/4,KH=136,dial=i=>[CX+KW*(i%4)+KW/2,CY+66+KH*(i/4|0)+56];
function chooser(){txt('What this pad moves',CX,96,21);for(let i=0;i<3;i++){const w=[150,176,150][i],x=CX+[0,162,350][i];const on=pick===i;box(x,CY-22,w,44,22);q.fillStyle=on?WC[i]:'#1C1D2A';q.fill();q.strokeStyle=hex(WC[i],on?1:.55);q.lineWidth=1.4;q.stroke();txt(WN[i],x+w/2,CY+1,17,on?'#100E1A':CREAM,'center',650)}
 CAN.forEach((k,i)=>{const[cx,cy]=dial(i),t=ties.filter(t=>t.k===k),mine=t.find(t=>t.way===pick),R=33,a0=Math.PI*.75,sw=Math.PI*1.5,p=at[k];if(mine){q.fillStyle=hex(WC[pick],.10);box(cx-KW/2+5,cy-50,KW-10,KH-10,18);q.fill();q.strokeStyle=hex(WC[pick],.7);q.lineWidth=1.3;q.stroke()}
  const body=q.createRadialGradient(cx-9,cy-12,3,cx,cy,R);body.addColorStop(0,'#4A4C60');body.addColorStop(.7,'#24252F');body.addColorStop(1,'#14151C');q.fillStyle=body;q.beginPath();q.arc(cx,cy,R-8,0,7);q.fill();q.lineCap='round';q.lineWidth=5;q.strokeStyle='#30313F';q.beginPath();q.arc(cx,cy,R,a0,a0+sw);q.stroke();
  t.forEach(t=>{const r=R+(t.way===pick?0:7),to=Math.min(1,Math.max(0,p+t.far)),lo=t.way<2?Math.min(1,Math.max(0,p-t.far)):p;q.strokeStyle=hex(WC[t.way],t.way===pick?1:.5);q.lineWidth=t.way===pick?6:2.5;q.beginPath();q.arc(cx,cy,r,a0+sw*Math.min(p,to),a0+sw*Math.max(p,to)+.001);q.stroke();if(t.way<2){q.strokeStyle=hex(WC[t.way],.30);q.beginPath();q.arc(cx,cy,r,a0+sw*Math.min(p,lo),a0+sw*Math.max(p,lo)+.001);q.stroke()}});
  const a=a0+sw*val(k);q.strokeStyle='#fff';q.lineWidth=3;q.beginPath();q.moveTo(cx+Math.cos(a)*11,cy+Math.sin(a)*11);q.lineTo(cx+Math.cos(a)*22,cy+Math.sin(a)*22);q.stroke();txt(name(k),cx,cy+49,16,t.length?CREAM:QUIET,'center',600);if(mine)txt((mine.far>0?'+':'−')+Math.round(Math.abs(mine.far)*100)+' %',cx,cy+68,14,WC[pick],'center',650)});
 txt('Tap a knob to hang it on this way. Drag up or down on it to say how far.',CX,CY+66+KH*3+30,15,QUIET,'left',500)}
function draw(){q.setTransform(S*D,0,0,S*D,0,0);const g=q.createLinearGradient(0,0,0,H);g.addColorStop(0,'#141522');g.addColorStop(1,'#0A0A12');q.fillStyle=g;q.fillRect(0,0,W,H);
 txt('Atelier',28,36,20);q.fillStyle=INK;q.beginPath();q.arc(P.x+8,60,0,0,7);q.fill();
 if(kept()||(hold&&steer.on))button(440,16,180,40,'Left pad holds',true,'#F0B64A');button(956,16,152,40,chord?'Chords on':'Chords off',chord,'#7DDC9A');
 face==='steer'?weave():notes();button(26,642,128,48,'Notes',face==='notes');button(164,642,128,48,'Steer',face==='steer');button(302,642,110,48,'Hold',hold,'#F0B64A');button(422,642,152,48,choose?'Done':'Choose knobs',choose);
 if(choose)chooser();else{prism();lightpad();const x=L.x+L.s+28;txt('Prism, played by the right pad',x,452,17);txt(['Slide on the pad: its knobs follow.','Lift, and they glide back.','With Hold they stay.'][0],x,482,15,QUIET,'left',500);txt('Lift, and they glide back.',x,504,15,QUIET,'left',500);txt('With Hold they stay.',x,526,15,QUIET,'left',500);txt('On a mouse: hold Shift to press.',x,560,14,hex(QUIET,.75),'left',500)}}
/* ---- hands */
const pos=e=>{const b=cv.getBoundingClientRect();return[(e.clientX-b.left)/S,(e.clientY-b.top)/S]},inb=(x,y,X,Y,w,h)=>x>=X&&x<=X+w&&y>=Y&&y<=Y+h;let lead=null,drag=null;const plays=new Map;let shift=false;
const press=(e,d)=>e.pointerType==='pen'&&e.pressure?e.pressure:shift?1:e.pointerType==='touch'?Math.min(1,Math.max(0,((Math.max(e.width,e.height)/S||0)-34)/46)):0;
cv.addEventListener('pointerdown',e=>{e.preventDefault();audio();const[x,y]=pos(e);try{cv.setPointerCapture(e.pointerId)}catch(_){}
 if(inb(x,y,956,10,152,52)){chord=!chord;chT=0;sing(chord);return}if((kept()||hold)&&inb(x,y,440,10,180,52)){letgo();hold=false;return}
 if(inb(x,y,26,636,128,60)){face='notes';lift();if(!hold)letgo();lead=null;return}if(inb(x,y,164,636,128,60)){face='steer';return}if(inb(x,y,302,636,110,60)){hold=!hold;if(!hold&&!steer.on)letgo();return}if(inb(x,y,422,636,152,60)){choose=!choose;return}
 if(inb(x,y,P.x,P.y,P.s,P.s)){if(face==='steer'){if(lead===null){lead=e.pointerId;land((x-P.x)/P.s,(y-P.y)/P.s,press(e))}}else{const c=Math.min(4,(x-P.x)/P.s*5|0),r=Math.min(4,(y-P.y)/P.s*5|0),k=(4-r)*3+c,i=ids++;E.say(1,i,60+[0,2,4,5,7,9,11][k%7]+12*(k/7|0),.8);plays.set(e.pointerId,i)}return}
 if(choose){for(let i=0;i<3;i++)if(inb(x,y,CX+[0,162,350][i],CY-24,[150,176,150][i],48)){pick=i;return}CAN.forEach((k,i)=>{const[cx,cy]=dial(i);if(inb(x,y,cx-KW/2,cy-52,KW,KH-6))drag={id:e.pointerId,k,y,moved:false,was:ties.find(t=>t.k===k&&t.way===pick)}})}});
cv.addEventListener('pointermove',e=>{const[x,y]=pos(e);if(e.pointerId===lead){const c=v=>Math.min(1,Math.max(0,v));move(c((x-P.x)/P.s),c((y-P.y)/P.s),press(e))}else if(drag&&drag.id===e.pointerId){const d=drag.y-y;if(Math.abs(d)>6||drag.moved){if(!drag.moved){drag.moved=true;if(!drag.was){drag.was={k:drag.k,way:pick,far:0};ties.push(drag.was)}drag.from=drag.was.far;drag.y=y;return}drag.was.far=Math.max(-1,Math.min(1,drag.from+d/130));if(Math.abs(drag.was.far)<.03)drag.was.far=.0}}});
const up=e=>{if(e.pointerId===lead){lead=null;lift()}if(plays.has(e.pointerId)){E.say(2,plays.get(e.pointerId),0,.5);plays.delete(e.pointerId)}if(drag&&drag.id===e.pointerId){if(!drag.moved){if(drag.was)ties=ties.filter(t=>t!==drag.was);else ties.push({k:drag.k,way:pick,far:.4})}else if(Math.abs(drag.was.far)<.03)ties=ties.filter(t=>t!==drag.was);drag=null}};cv.addEventListener('pointerup',up);cv.addEventListener('pointercancel',up);
addEventListener('keydown',e=>{if(e.key==='Shift'){shift=true;if(steer.on)steer.p=steer.z=1}});addEventListener('keyup',e=>{if(e.key==='Shift'){shift=false;if(steer.on)steer.p=steer.z=0}});
window.STEER={step,draw,land,move,lift,letgo,steer,lane,at,val,lights,V,get ties(){return ties},set ties(v){ties=v},get hold(){return hold},set hold(v){hold=v;if(!v&&!steer.on)letgo()},get face(){return face},get choose(){return choose},set choose(v){choose=v},set pick(v){pick=v},sing(b){chord=b;sing(b)},get chord(){return chord},sway};
let last=0;const go=t=>{if(!window.HOLDSTILL){step(Math.min(.05,(t-last)/1000));draw()}last=t;requestAnimationFrame(go)};requestAnimationFrame(go);window.READY=1;
})();
