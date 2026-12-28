'use strict';
let scale=1,gesture=null, pointers=new Set(), heldKeys=new Set(), latestClock=0;
const cached=new Map(), renderers=[overview,envView,lfoView,stepView,arpView,fxView,matrix];
// Keep native trackpad scrolling. The thin handle also works on systems
// configured to hide scrollbars until the next wheel gesture.
const rails={};
function installRail(id){
 const box=$(id),rail=document.createElement('div'),thumb=document.createElement('div');
 rail.className='rail';rail.hidden=true;
 rail.appendChild(thumb);box.parentElement.appendChild(rail);
 let span=0,limit=0,drag=null;
 function sync(){
  const h=box.clientHeight;
  limit=box.scrollHeight-h;
  rail.hidden=h===0||limit<=0;
  if(rail.hidden)return;
  rail.style.top=box.offsetTop+'px';rail.style.height=h+'px';
  const size=Math.max(26,h*h/box.scrollHeight);
  span=h-size-4;
  thumb.style.height=size+'px';
  thumb.style.transform='translateY('+(2+span*box.scrollTop/limit)+'px)';
 }
 rail.onpointerdown=e=>{
  if(e.button!==0||span<=0)return;
  e.stopPropagation();e.preventDefault();rail.setPointerCapture(e.pointerId);
  const local=e.clientY-rail.getBoundingClientRect().top-2;
  if(e.target!==thumb)box.scrollTop=clamp((local-thumb.offsetHeight/2)/span)*limit;
  drag={id:e.pointerId,y:e.clientY,top:box.scrollTop};
 };
 rail.onpointermove=e=>{if(drag?.id===e.pointerId)box.scrollTop=drag.top+(e.clientY-drag.y)*limit/span};
 rail.onlostpointercapture=()=>drag=null;
 rail.onwheel=e=>{box.scrollTop+=e.deltaY;e.preventDefault()};
 box.addEventListener('scroll',sync,{passive:true});
 new ResizeObserver(sync).observe(box);
 rails[id]=sync;
}
if(typeof ResizeObserver!=='undefined')for(const id of ['banks','items','choices'])installRail(id);
let keyboardShown=true;
function resize(){
 if(keyboardShown!==ui.keys){
  keyboardShown=ui.keys;host('keyboardSize',{show:ui.keys}).catch(report);
 }
 let H=ui.keys?1024:890;
 $('viewport').style.overflow=ui.zoom?'auto':'hidden';
 if(!ui.zoom){$('viewport').scrollLeft=0;$('viewport').scrollTop=0}
 scale=ui.zoom||Math.min((innerWidth-1)/1536,(innerHeight-1)/H);
 $('stage').style.transform='scale('+scale+')';$('stage').style.height=H+'px';
 $('size').style.width=1536*scale+'px';$('size').style.height=H*scale+'px';
 root.setAttribute('height',H);root.setAttribute('viewBox','0 0 1536 '+H);placeMenu();
}
function layer(name,html){
 if(cached.get(name)===html)return;
 cached.set(name,html);$(name).innerHTML=html;
}
let lastDraw=0;
function draw(){
 lastDraw=performance.now();
 if(frameRequest)cancelAnimationFrame(frameRequest);frameRequest=0;
 // During continuous edits only regenerate the affected layer. Keep the
 // keyboard, scopes, routes and focus alive. Full draw on gesture completion.
 if(gesture?.layer&&!ui.pop&&gesture.cmd!=='source'){
  const name=gesture.layer;
  const renderer={filters,oscillator,unison,editor:renderers[ui.page],mixer,macros,header}[name];
  if(renderer){
   layer(name,renderer());
   if(name==='filters'||name==='oscillator'||name==='editor')restoreDisplay();
   else paintNeedles();
   if(name==='header')paintLevels();
   return;
  }
 }
 const focus=document.activeElement?.dataset?.do;
 resize();currentRoutes=activeRoutes();
 layer('header',header());layer('mixer',mixer());layer('oscillator',oscillator());
 layer('unison',unison());layer('filters',filters());layer('nav',nav());
 layer('editor',renderers[ui.page]());layer('macros',macros());drawKeys();layer('popup',popup());
 $('veil').hidden=!ui.pop;
 $('library').hidden=ui.pop!=='preset';
 $('surface').toggleAttribute('inert',!!ui.pop);
 $('surface').style.pointerEvents=ui.pop?'none':'auto';
 $('surface').setAttribute('aria-hidden',String(!!ui.pop));
 if(focus&&document.activeElement===document.body)document.querySelector('[data-do="'+focus+'"]')?.focus({preventScroll:true});
 paintLevels();restoreDisplay();
}
function drawKeys(){layer('keyboard',keyboard())}
const schedule=()=>{if(!frameRequest)frameRequest=requestAnimationFrame(draw)};
let levels=[0,0],peaks=[0,0],clips=[0,0],peakUntil=[0,0];
function paintLevels(){
 const now=performance.now();
 for(let i=0;i<2;i++)for(let j=0;j<12;j++){
  const el=$('led'+i+'-'+j);if(!el)continue;
  const c=j===11&&clips[i]>now?'#ff6348':j<levels[i]||j===peaks[i]-1?(j>9?A:M):'#254a44';
  if(el.getAttribute('fill')!==c)el.setAttribute('fill',c);
 }
}
const bins=new Float32Array(384),levelsTarget=new Float32Array(bins.length);
let clockStart=-1,displayRequest=0,lastPaint=0,spectrumPath='',spectrumDirty=false;
let oscLevel=0,oscVolume=0,lastAudioTime=0;
const offsets=new Map();
function readScope(data){
 if(!data?.length)return;
 const [osc,points,motion]=data;
 if(osc===ui.osc-1&&pressed.size){
  scopeView.live=points;
  if(ui.motion&&pressed.size)paintWave();
 }
 for(const v of offsets.values())v.goal=0;
 for(let j=0;j<motion.length;j+=2){
  const id=motion[j];
  if(!offsets.has(id))offsets.set(id,{now:0});
  offsets.get(id).goal=motion[j+1];
 }
 if(offsets.size)kickDisplay();
}
function paintNeedles(){
 for(const el of root.querySelectorAll('[data-needle]')){
  const id=+el.closest('[data-param]').dataset.param;
  const delta=offsets.get(id)?.now||0,base=+el.dataset.needle;
  const angle=270*(clamp(base+delta)-base);
  if(Math.abs(angle)>.02)el.setAttribute('transform','rotate('+angle.toFixed(2)+')');
  else if(el.hasAttribute('transform'))el.removeAttribute('transform');
 }
}
function paintWave(){
 const line=$('oscLine');if(!line)return;
 const live=ui.motion&&pressed.size&&scopeView.live.length&&!flag(O('mute'))&&val(20+ui.osc)>0;
 const pts=live?scopeView.live:scopeView.reference;
 if(line.trace===pts)return;
 line.trace=pts;
 const path=pts.length?pathSamples(pts.length-1,248,370,u=>221-35*pts[Math.round(u*(pts.length-1))]/(live?4096:1)):'M248 221H618';
 if(line.getAttribute('d')!==path){
  line.setAttribute('d',path);$('oscFill').setAttribute('d',path+'V268H248Z');
 }
 line.dataset.source=live?'voice':pts.length?'reference':'none';
}
function releaseWave(){
 if(pressed.size)return;
 scopeView.live=[];requestScope();paintWave();kickDisplay();
}
function kickDisplay(){
 if(!displayRequest)displayRequest=requestAnimationFrame(animateDisplay);
}
function drawResponse(i,m){
 if(!m.path)return;
 const path=$('response'+i);
 if(path&&path.getAttribute('d')!==m.path){
  path.setAttribute('d',m.path);
  $('responseFill'+i)?.setAttribute('d',m.path+'V85H0Z');
 }
}
function drawSpectrum(){
 for(const id of ['spec0','spec1']){
  const path=$(id);
  if(path&&path.getAttribute('d')!==spectrumPath)path.setAttribute('d',spectrumPath);
 }
}
function restoreDisplay(){
 for(let i=0;i<4;i++){
  const m=measured.get(i);
  if(m?.path)drawResponse(i,m);
 }
 drawSpectrum();
 paintWave();paintNeedles();
}
function animateDisplay(){
 const now=performance.now();
 displayRequest=0;
 const dt=clamp(now-lastPaint,1,70);lastPaint=now;
 let more=false;
 for(let i=0;i<4;i++){
  const m=measured.get(i);
  if(!m?.changed)continue;
  const weight=ui.motion?1-Math.exp(-dt/32):1;
  let moving=false;
  for(let j=0;j<m.target.length;j++){
   const delta=m.target[j]-m.curve[j];
   if(Math.abs(delta)<.045||weight===1)m.curve[j]=m.target[j];
   else{m.curve[j]+=weight*delta;moving=true}
  }
  m.changed=moving;
  m.path=pathSamples(i===3?96:m.curve.length-1,i===2?270:i===3?285:0,i===2?453:i===3?424:336,x=>lerp(m.curve,x));
  drawResponse(i,m);more=more||moving;
 }
 const stale=now-lastAudioTime>145;
 if(spectrumDirty){
  let moving=false,peak=0;
  const attack=1-Math.exp(-dt/22),fall=1-Math.exp(-dt/112);
  for(let i=0;i<bins.length;i++){
   const goal=stale?0:levelsTarget[i],d=goal-bins[i];
   if(Math.abs(d)<.002||!ui.motion)bins[i]=goal;
   else{bins[i]+=d*(d>0?attack:fall);moving=true}
   peak=Math.max(peak,bins[i]);
  }
  // One continuous contour. Two neighboring samples soften corner aliasing.
  spectrumPath=peak>.003?'M0 0'+pathSamples(bins.length-1,0,335,u=>{
   const i=Math.round(u*(bins.length-1));
   return -76*(.15*bins[Math.max(0,i-1)]+.7*bins[i]+.15*bins[Math.min(i+1,bins.length-1)]);
  }).replace(/^M/,'L')+'L335 0':'';
  drawSpectrum();spectrumDirty=moving;more=more||moving;
 }
 if(offsets.size){
  for(const [id,v] of offsets){
   const goal=ui.motion&&!stale?v.goal:0;
   v.now+= (goal-v.now)*(ui.motion?1-Math.exp(-dt/20):1);
   if(Math.abs(goal-v.now)<.00025)v.now=goal;else more=true;
   if(!v.now&&!goal)offsets.delete(id);
  }
  paintNeedles();
 }
 const live=ui.motion&&pressed.size&&!stale&&scopeView.live.length&&!flag(O('mute'))&&val(20+ui.osc)>0;
 const scope=$('oscMotion');
 if(live||oscLevel){
  const goal=live?clamp(.24+Math.sqrt(oscVolume)*1.3):0;
  oscLevel=ui.motion?oscLevel+(goal-oscLevel)*(1-Math.exp(-dt/(live?23:12))):0;
  if(!live&&oscLevel<.016)oscLevel=0;
  // Only vary the vertical scale. Never warp timing or shift the pitch marker.
  if(oscLevel){
   const pulse=1+oscLevel*(.086+.043*Math.sin(now*.032)+.023*Math.sin(now*.052));
   scope?.setAttribute('transform','translate(0 221) scale(1 '+pulse.toFixed(4)+') translate(0 -221)');
   more=true;
  }else scope?.removeAttribute('transform');
 }
 if(more)kickDisplay();
}
function plot(frame,values){
 latestClock=frame;
 if(values.length||spectrumPath){
  for(let i=0;i<bins.length;i++)levelsTarget[i]=(values[i]||0)/255;
  spectrumDirty=true;
 }
 if(oscVolume>.002||spectrumDirty||oscLevel||scopeView.live.length)kickDisplay();
 if(!pressed.size&&!ui.hold)clockStart=-1;
 if(pressed.size&&clockStart<0)clockStart=frame;
 const arp=ui.page===4, el=$(arp?'arpCursor':'stepCursor');
 if(!el)return;
 if(!ui.motion||clockStart<0||arp&&!flag(650)){el.setAttribute('visibility','hidden');return}
 // Tempo guide from the real output clock. Per-voice DSP position isn't exposed.
 let div=choice(arp?652:Q('time')),speed=120/[3840,1920,960,480,240,180,160,120,90,80,60,45,40,30,22.5,20,15,11.25,10,7.5,3.75][div];
 const free=!arp&&choice(Q('mode'))===0;
 if(free)speed=lerp([0,.06,.17,.33,.83,1.25,2,2.9,5,10,30,100],val(Q('rate')));
 const dt=(frame-clockStart)/48000*speed,first=arp?0:choice(Q('start')),last=choice(arp?657:Q('stop'));
 let u=dt;
 if(!free&&div===choice(652)){
  const pair=dt%2,half=.7+.6*val(653);
  u=dt-pair+(pair<half?pair/half:1+(pair-half)/(2-half));
 }
 if(!Number.isFinite(u)||last<first||(!arp&&!flag(Q('loop'))&&u>=last+1)){el.setAttribute('visibility','hidden');return}
 if(u>=last+1)u=first+(u-last-1)%(last-first+1);
 el.setAttribute('visibility','visible');el.setAttribute('x',arp?136+57.6*Math.floor(u):30+63.6*u);
}
function meter(l,r,bad,frame,values,scope){
 const now=performance.now();
 lastAudioTime=now;oscVolume=Math.max(l,r);
 readScope(scope);plot(frame,values);
 // WebKit can pause requestAnimationFrame while a window is covered.
 // The existing native meter clock keeps pending graphics from freezing.
 if(frameRequest&&now-lastDraw>42)draw();
 if(displayRequest&&now-lastPaint>40){
  cancelAnimationFrame(displayRequest);
  animateDisplay();
 }
 [l,r].forEach((v,i)=>{
  let bars=Math.max(0,Math.ceil(12+4*Math.log10(Math.max(1e-6,v))));
  levels[i]=Math.max(bars,levels[i]-(ui.motion?1:3));
  if(v>=1)clips[i]=now+1100;
  if(bars>=peaks[i]||now>=peakUntil[i]){peaks[i]=bars;peakUntil[i]=now+480}
 });
 paintLevels();if(bad)notify('Audio callback error · use Panic to reset notes',true);
}
function note(id,n,velocity=99){
 if(pressed.get(id)===n)return;
 if(id<9000)stopPreview();
 if(pressed.has(id))off(id);
 pressed.set(id,n);host('note',{id,n,velocity});drawKeys();
}
function off(id,force=false){
 if(!pressed.delete(id))return;
 releaseWave();
 host('note',{id,velocity:0,force});drawKeys();
}
function wheel(bend,f){
 if(bend)pitch=clamp(f);else modulation=clamp(f);
 host('wheel',{bend,value:Math.round(bend?pitch*16383:modulation*127)});drawKeys();
}
function panic(){
 stopPreview();pressed.clear();pointers.clear();heldKeys.clear();ui.hold=false;pitch=.5;
 host('hold',{value:false});host('panic');releaseWave();draw();
}
function releaseScreen(){
 for(let id of [...pressed.keys()])if(id<9000)off(id,true);
 pointers.clear();heldKeys.clear();if(pitch!==.5)wheel(true,.5);
}
function external(s,a,b){
 const kind=s&240,id=10000+(s&15)*128+a;
 if(kind===144&&b){stopPreview();pressed.set(id,a)}
 if(kind===128||(kind===144&&!b))pressed.delete(id);
 if(kind===224)pitch=(a+128*b)/16383;
 if(kind===176){
  if(a===120||a===123){pressed.clear();heldKeys.clear();pointers.clear()}
  if(a===1)modulation=b/127;
  if(learnID>=0){
   ui.cc[a]=learnID;notify('CC '+a+' → '+keys[learnID]);learnID=-1;ui.learn=false;remember();draw();
  }
  if(Object.prototype.hasOwnProperty.call(ui.cc,a)&&!gesture){
   let id=ui.cc[a],list=choices(id);
   single(id,list?Math.round(b*(list.length-1)/127)/999:toggled(keys[id])?Number(b>=64):b/127);
  }
 }
 releaseWave();drawKeys();
}
const at=e=>{let b=root.getBoundingClientRect();return [(e.clientX-b.left)/scale,(e.clientY-b.top)/scale]};
function hint(e,msg){
 const h=$('hint');h.hidden=false;h.textContent=msg;
 h.style.left=clamp(e.clientX+15,3,innerWidth-h.offsetWidth-5)+'px';
 h.style.top=clamp(e.clientY-45,4,innerHeight-35)+'px';
}
function getControl(e){return document.elementFromPoint(e.clientX,e.clientY)?.closest('[data-do]')}
function updateGesture(e,first=false){
 let a=gesture;if(!a||e.pointerId!==a.pointer)return;
 const [pageX,y]=at(e),x=pageX-a.shift,dx=pageX-a.x,dy=a.y-y;
 const {cmd,id,args}=a,delta=e.shiftKey?.1:1;
 if(Math.abs(dx)+Math.abs(dy)>2)a.moved=true;
 if(cmd==='source'){
  const target=getControl(e),to=target?.dataset.do||'';
  if(to.startsWith('page:')&&a.moved){ui.page=+to.split(':')[1];draw()}
  if(a.moved)hint(e,src[id]+' → '+(target?.getAttribute('aria-label')||'Drop on control'));
  return;
 }
 if(cmd==='wheel'){wheel(!id,(953-y)/92);return}
 let entries=[],v;
 switch(cmd){
 case 'tune':{
  if(!a.moved)return;
  const target=a.tuning+Math.round(dy/(e.shiftKey?24:6));
  entries=tuneEntries(target,a.originalOct);
  if(target===a.tuning)entries=entries.map(([i])=>[i,a.v[P(i)]]);
  if(entries.every(([i,x])=>val(i)===x))return;
  break;
 }
 case 'drag':case 'value':
  if(!a.moved)return;
  v=a.start+dy*delta/155;
  if(discrete(id))v=setNum(id,Math.floor(clamp(v)*(discrete(id)[0]-.01))+discrete(id)[1]);
  break;
 case 'fader':v=(433-y)/245;break;
 case 'slide':v=(x-args[0]-6)/(args[1]-12);if(args[2])v=Math.abs(v*2-1);break;
 case 'phase':v=x<253?0:phaseRaw(clamp((x-254)/358));break;
 case 'res':v=(args[0]+76-y)/65;break;
 case 'axis':v=clamp((x-args[0])/args[1]);if(choices(id))v=Math.round(v*(choices(id).length-1))/999;break;
 case 'xy':case 'eqPoint':{
  if(cmd==='eqPoint'){ui.eq=(id-12)/3;schedule();if(!a.moved)return}
  const [other,X,Y,W,H]=args;
  entries=[[id,(x-X)/W],[other,1-(y-Y)/H]];break;
 }
 case 'envPoint':{
  if(!a.moved)return;
  const h=a.env, k=[null,'att','dec','slt',null,'rel'][id];
  entries=[[h+k,clamp(Math.cbrt(a.v[P(h+k)])+dx*delta/(args[0]*.129))**3]];
  if(id===2||id===3){let q=h+(id===2?'sus':'sll');entries.push([q,a.v[P(q)]+dy*delta/88])}
  break;
 }
 case 'bandQ':v=a.start-dx*args[0]*delta/75;break;
 case 'lfoAmp':v=a.start+dy*delta/83;break;
 case 'stepY':ui.stepIndex=args[0];v=(755-y)/68;break;
 case 'velocity':{
  const i=clamp(Math.floor((x-132)/57.6),0,15),h=clamp((791-y)/53);
  const j=a.lastStep??i;
  for(let n=Math.min(j,i);n<=Math.max(i,j);n++)entries.push([658+n,j===i?h:a.lastV+(h-a.lastV)*(n-j)/(i-j)]);
  a.lastV=h;a.lastStep=i;break;
 }
 case 'wrap':v=clamp(Math.ceil((x-132)/57.6)-1,0,15)/999;break;
 default:return;
 }
 if(v!==undefined){
  if(e.shiftKey&&['fader','slide','res','axis','stepY'].includes(cmd))v=a.start+(v-a.start)*.1;
  entries=[[id,v]];
 }
 if(entries.length){changeValues(entries);hint(e,cmd==='tune'?'Pitch  '+signedText(pitchTotal())+' st':entries.map(([k])=>labelOf(k)+'  '+display(k)).join('  ·  '))}
}
function drop(a,e){
 const ctrl=getControl(e);
 if(!a.moved)return command('source:'+a.id);
 let keysToOffer=[];
 if(ctrl?.dataset.do.startsWith('xy:')||ctrl?.dataset.do.startsWith('eqPoint:'))keysToOffer=ctrl.dataset.do.split(':').slice(1,3).map(Number);
 else if(ctrl?.closest('[data-param]'))keysToOffer=[Number(ctrl.closest('[data-param]').dataset.param)];
 const allowed=keysToOffer.filter(k=>dest(k)&&k<patch.v.length);
 if(allowed.length===1)return assign(a.id,dest(allowed[0]));
 if(allowed.length)return choose('Assign axis',allowed.map(k=>[labelOf(k),()=>assign(a.id,dest(k))]));
 notify('Drop on a modulation target or click the source to choose from a list.');
}
const pitchTotal=()=>12*num(O('oct'))+num(O('note'));
function tuneEntries(total,oct=num(O('oct'))){
 total=clamp(Math.round(total),-59,59);
 if(Math.abs(total-oct*12)>11)oct=clamp(Math.trunc(total/12),-4,4);
 return [[O('oct'),oct],[O('note'),total-oct*12]].map(([k,x])=>[k,x===num(k)?val(k):setNum(k,x)]);
}
function pitchEntry(){
 choose('Pitch · semitones',[
  ['Reset pitch',()=>{changeValues(tuneEntries(0,0));finish()}],
  ['Oscillator settings',()=>command('pop:osc')]
 ],{value:pitchTotal(),commit:x=>{changeValues(tuneEntries(x));finish()}});
}
function endGesture(cancel=false,e=null){
 const a=gesture;if(!a)return;
 gesture=null;$('hint').hidden=true;
 if(a.cmd==='wheel'&&!a.id)wheel(true,.5);
 if(cancel)return cancelEdit();
 if(a.cmd==='source')return drop(a,e);
 if(!a.moved&&a.cmd==='tune')return pitchEntry();
 if(!a.moved&&a.cmd==='value')return editNumber(a.id);
 finish();
}
const drags=new Set(['tune','value','drag','slide','fader','axis','stepY','phase','res','envPoint','eqPoint','bandQ','lfoAmp','xy','velocity','wheel','wrap','source']);
document.addEventListener('pointerdown',e=>{
 if(e.button!==0)return;
 if(e.target.closest('#surface')&&ui.pop)return;
 const control=e.target.closest('[data-do]');
 if(!$('chooser').hidden&&!e.target.closest('#chooser')){hideMenu();return}
 if(!control||e.target.closest('button,input,.sound'))return;
 e.preventDefault();anchor=at(e);anchorBox=control.getBoundingClientRect();
 const [cmd,raw,...rest]=control.dataset.do.split(':'),id=Number(raw);
 if(drags.has(cmd)||cmd==='note'){
  try{root.setPointerCapture(e.pointerId)}catch{} // synthetic test events lack a device
 }
 if(cmd==='note'){pointers.add(e.pointerId);note(e.pointerId,id,clamp(Math.round(75+(anchor[1]-857)*.35),1,127));return}
 if(gesture)return;
 const param=control.closest('[data-param]');
 if(param&&ui.learn&&cmd!=='inactive'){
  learnID=+param.dataset.param;notify('Move a CC for '+labelOf(learnID));return;
 }
 if(!drags.has(cmd)){command(control.dataset.do);return}
 if(cmd==='tune'&&e.altKey){changeValues(tuneEntries(0,0));finish();return}
 if(param&&e.altKey){single(+param.dataset.param,defaults[+param.dataset.param]);return}
 gesture={layer:control.closest('#surface > g')?.id,shift:Number(control.closest("[data-shift]")?.dataset.shift||0),pointer:e.pointerId,x:anchor[0],y:anchor[1],cmd,id,args:rest.map(Number),start:val(id),moved:false,env:E(''),slope:val(E('slt'))>0,v:patch.v.slice()};
 if(cmd==='tune'){gesture.tuning=pitchTotal();gesture.originalOct=num(O('oct'))}
 updateGesture(e,true);
});
document.addEventListener('pointermove',e=>{
 if(pointers.has(e.pointerId)){
  const s=getControl(e)?.dataset.do;
  if(s?.startsWith('note:'))note(e.pointerId,+s.split(':')[1]);else off(e.pointerId);
 }else updateGesture(e);
});
for(const evt of ['pointerup','pointercancel'])document.addEventListener(evt,e=>{
 if(pointers.delete(e.pointerId))off(e.pointerId,evt==='pointercancel');
 if(e.pointerId===gesture?.pointer)endGesture(evt==='pointercancel',e);
});
document.addEventListener('click',e=>{
 const target=e.target.closest('[data-do]');
 if(target&&(target.closest('button,.sound')||e.detail===0&&e.target.closest('svg')&&e.isTrusted===false)){
  if(!target.closest('#chooser')){anchor=at(e);anchorBox=target.getBoundingClientRect()}command(target.dataset.do)
 }
});
document.addEventListener('contextmenu',e=>{
 e.preventDefault();const node=e.target.closest('[data-param]');if(!node)return;
 let id=+node.dataset.param;anchor=at(e);anchorBox=null;
 if(id>=patch.v.length||[10,257,723,724].includes(id))return command('inactive:'+id);
 const rows=[['Edit · '+display(id),()=>editNumber(id)],['Reset to default',()=>single(id,defaults[id])],['Restore loaded value',()=>single(id,base.v[id]??defaults[id])],
 ['MIDI Learn',()=>{learnID=id;notify('Move a CC to assign '+labelOf(id))}]];
 if(dest(id))rows.push(['Assign modulation source…',()=>choose('Source',src.slice(1).map((s,i)=>[s,()=>assign(i+1,dest(id))]))]);
 choose(labelOf(id),rows);
});
const piano='awsedftgyhujkolp;';
const physical=e=>/^Key[A-Z]$/.test(e.code)?e.code[3].toLowerCase():e.code==='Semicolon'?';':e.key.toLowerCase();
document.addEventListener('keydown',e=>{
 const key=e.key.toLowerCase(),editor=e.target.closest('input');
 if(key==='escape'){
  e.preventDefault();
  if(!$('chooser').hidden)hideMenu();
  else if(gesture)endGesture(true);
  else if(ui.learn||learnID>=0){ui.learn=false;learnID=-1;notify('Learn cancelled')}
  else if(ui.pop)command('close');else{ui.page=0;panic()}
  return;
 }
 if(!$('chooser').hidden){
  if(e.target===$('entry')&&key==='enter'){
   e.preventDefault();
   if(enterValue){const fn=enterValue,s=$('entry').value.trim().replace(',','.'),v=Number(s);
    if(!s||!Number.isFinite(v))return notify('Enter a finite number',true);
    hideMenu();fn(v);
   }else if(rowActions.length)command('row:0')
  }else if(['arrowup','arrowdown'].includes(key)){
   e.preventDefault();
   const step=key==='arrowup'?-1:1;
   if(e.target===$('entry')&&enterValue)e.target.value=+e.target.value+step*(e.shiftKey?.1:1);
   else{
    const rows=Array.from($('choices').children),i=rows.indexOf(document.activeElement);
    const next=rows[i<0?(step>0?0:rows.length-1):(i+step+rows.length)%rows.length];
    next?.focus({preventScroll:true});next?.scrollIntoView({block:'nearest'});
   }
  }
  return;
 }
 if(ui.pop==='preset'&&(!e.target.closest('button')||e.target.closest('#items'))&&['arrowdown','arrowup','enter'].includes(key)){
  e.preventDefault();
  if(key==='enter')command('load');else moveSelection(key==='arrowup'?-1:1);
  return;
 }
 if(editor)return;
 if(e.metaKey||e.ctrlKey){if(physical(e)==='z'){e.preventDefault();if(!gesture)undo(e.shiftKey)}return}
 const cmd=e.target.closest('[data-do]')?.dataset.do;
 if(cmd&&!e.target.closest('button')){
  let [op,i]=cmd.split(':'),id=Number(i);anchorBox=e.target.closest('[data-do]').getBoundingClientRect();
  if(['enter',' '].includes(key)){
   e.preventDefault();
   if(op==='note'){if(!e.repeat)note(8000,id);return}
   if(op==='tune')return pitchEntry();
   if(drags.has(op)&&e.target.closest('[data-param]'))return editNumber(+e.target.closest('[data-param]').dataset.param);
   return command(cmd);
  }
  if(key.startsWith('arrow')&&e.target.closest('[data-param]')){
   e.preventDefault();id=+e.target.closest('[data-param]').dataset.param;
   let d=['arrowup','arrowright'].includes(key)?1:-1;
   if(op==='tune'){changeValues(tuneEntries(pitchTotal()+d));finish();return}
   if(op==='inactive')return;
   single(id,choices(id)?clamp(choice(id)+d,0,choices(id).length-1)/999:discrete(id)?setNum(id,num(id)+d):toggled(keys[id])?Number(d>0):val(id)+d*(e.shiftKey?.001:.01));return;
  }
 }
 if((ui.pop&&ui.pop!=='preset')||!$('chooser').hidden||gesture||e.repeat)return;
 const i=piano.indexOf(physical(e));if(i>=0){heldKeys.add(i);note(5000+i,60+ui.oct*12+i)}
});
document.addEventListener('keyup',e=>{
 const i=piano.indexOf(physical(e));if(heldKeys.delete(i))off(5000+i);
 if(e.key===' '||e.key==='Enter')off(8000);
});
function blurUI(){
 hideMenu();if(gesture)endGesture(true);stopPreview();releaseScreen();
 if(ui.hold){ui.hold=false;host('hold',{value:false});draw()}
}
window.addEventListener('blur',blurUI);
window.addEventListener('resize',resize);
async function start(){
 try{
  const config=await host('ready');test=config.check;midiCount=config.midi;
  Object.assign(ui,config.prefs,{pop:'',learn:false,hold:false});
  root.innerHTML=defs+r(0,0,1536,1024,'@bg')+'<g id="surface">'+['header','oscillator','unison','filters','mixer','nav','editor','macros','keyboard'].map(s=>'<g id="'+s+'"></g>').join('')+'</g>';
  for(const name of ['oscillator','unison','filters','mixer']){
   let dx=name==='mixer'?1301:-225;
   $(name).setAttribute('transform','translate('+dx+' 0)');$(name).dataset.shift=dx;
  }
  pluginPatch(config.patch);
  draw();
  if(config.error)notify(config.error,true);
  waveTable=await host("waves");draw();
  await banks();
  if(test)await audit(config);
 }catch(e){report(e);if(test)host('report',{text:'FAIL '+String(e)+' '+e.stack})}
}

