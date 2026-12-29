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
  let h=box.clientHeight;
  // Leave the spare pixels below the list. At both ends of a scroll,
  // the first and last rows must fit in full, even at non-default sizes.
  if(h&&id!=='choices'){
   const unit=id==='banks'?26:rowHeight;
   const inset=parseInt(box.style.marginBottom,10)||0;
   const spare=h+inset>=unit?(h+inset)%unit:0;
   if(spare!==inset){
    box.style.marginBottom=spare+'px';
    h=box.clientHeight;
   }
  }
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
 // The snap margin can change the observed height. Commit outside of
 // ResizeObserver delivery so WebKit doesn't start a synchronous loop.
 let scheduled=false;
 new ResizeObserver(()=>{
  if(scheduled)return;
  scheduled=true;
  requestAnimationFrame(()=>{
   scheduled=false;sync();
   if(id==='items'&&ui.pop==='preset')visibleRows();
  });
 }).observe(box);
 rails[id]=sync;
}
if(typeof ResizeObserver!=='undefined')for(const id of ['banks','items','choices'])installRail(id);
// A temporary enlarged view reuses the live SVG controls, not another
// editor or parameter binding. The same 49 keys remain playable underneath.
const detailRegions={
 osc:{name:'Oscillators + Unison',x:0,y:76,w:805,h:455,show:['oscillator','unison']},
 tone:{name:'Filters + Mixer',x:805,y:76,w:731,h:455,show:['filters','mixer']},
 edit:{name:'Modulation + FX',x:0,y:536,w:1080,h:528,show:['nav','editor']},
 macro:{name:'Macros',x:0,y:76,w:805,h:455,show:['macros']}
};
let detailMode='',viewRegion=null,viewLeft=0,viewTop=0,keyRatio=1,keysTop=837,keysLeft=0;
let keyboardShown=true,previousOverlay='',previousRegion=null;
function zoomReadout(label){
 const el=$('zoomValue');
 if($('zoomBar').hidden)return;
 const title=patch.name+(isDirty()?' *':'');
 if($('detailTitle').textContent!==title)$('detailTitle').textContent=title;
 for(const button of $('detailAB').children){
  const current=button.dataset.do==='side:'+Number(compare);
  if(button.getAttribute('aria-pressed')!==String(current))button.setAttribute('aria-pressed',String(current));
 }
 const text=label||(viewRegion?viewRegion.name:'Scale  '+percent(ui.zoom));
 if(el.textContent!==text)el.textContent=text;
}
function positionPopup(){
 const popup=$('dialog'),local=ui.pop!=='settings';
 const [w,h]=popMetrics[ui.pop],gutter=6;
 const factor=Math.min(1.05,Math.max(local?.83:.88,scale),(innerWidth-24)/w,(innerHeight-20)/h);
 const width=(w+2)*factor,height=(h+2)*factor;
 let x=(innerWidth-width)/2,y=(innerHeight-height)/2;
 const anchor=root.querySelector('[data-do="pop:'+ui.pop+'"]');
 if(local&&anchor){
  const b=anchor.getBoundingClientRect(),box=root.getBoundingClientRect();
  const bottom=Math.min(innerHeight-gutter,box.top+((ui.keys?keysTop-4:keysTop+44*keyRatio)-viewTop)*scale);
  if(ui.pop.startsWith('filter')){
   x=b.left-width-gutter;y=b.top-4;
  }else{
   x=b.right-width;y=b.bottom+gutter;
  }
  x=clamp(x,gutter,innerWidth-width-gutter);
  y=clamp(y,gutter,Math.max(gutter,bottom-height));
 }
 popup.setAttribute('viewBox',[(1536-w)/2-1,(1024-h)/2-1,w+2,h+2].join(' '));
 popup.style.width=width+'px';popup.style.height=height+'px';
 popup.style.left=Math.round(x)+'px';popup.style.top=Math.round(y)+'px';
 popup.setAttribute('aria-modal',String(!local));
 popup.setAttribute('aria-label',ui.pop);
 $('veil').classList.toggle('local',local);
}

let lastLayout='';
function resize(force=false){
 const layout=[ui.keys,ui.zoom,ui.pop,detailMode].join('/');
 if(!force&&lastLayout===layout){
  if(viewRegion&&!gesture)zoomReadout();
  return;
 }
 lastLayout=layout;
 if(keyboardShown!==ui.keys){
  keyboardShown=ui.keys;host('keyboardSize',{show:ui.keys}).catch(report);
 }
 const W=innerWidth-1,h=innerHeight-1;
 viewRegion=ui.pop==='preset'||ui.pop==='settings'?null:detailRegions[detailMode]||null;
 let width=1536,H=ui.keys?1024:890;
 const overflow=!!ui.zoom&&(1536*ui.zoom>W||H*ui.zoom>h);
 const toolbar=viewRegion||overflow?30:0;
 $('zoomBar').hidden=!toolbar;
 if(toolbar){
  zoomReadout();
  for(const button of $('moduleStrip').children){
   const current=button.dataset.do==='detail:'+detailMode;
   if(button.getAttribute('aria-pressed')!==String(current))button.setAttribute('aria-pressed',String(current));
  }
 }
 $('viewport').style.top=toolbar+'px';
 $('viewport').style.overflow=overflow?'auto':'hidden';
 if(!overflow){$('viewport').scrollLeft=0;$('viewport').scrollTop=0}
 scale=ui.zoom||Math.min(W/1536,h/H);
 viewLeft=viewTop=keysLeft=0;keyRatio=1;keysTop=837;
 if(viewRegion){
  // Keyboard dimensions must depend only on the host frame. The module
  // occupies the remaining space without ever stretching knobs or type.
  const room=h-toolbar;
  const pianoScale=Math.min(W/1536,room/675);
  const available=room-(ui.keys?187:53)*pianoScale;
  const region=viewRegion;
  scale=Math.min(W/region.w,available/region.h);
  width=W/scale;H=room/scale;
  viewLeft=region.x-(width-region.w)/2;
  viewTop=region.y-(available/scale-region.h)/2;
  keyRatio=pianoScale/scale;
  keysTop=viewTop+available/scale;
  keysLeft=viewLeft+(width-1536*keyRatio)/2;
 }
 const top=Math.max(0,Math.floor((h-toolbar-H*scale)*.5));
 $('stage').style.transform='scale('+scale+')';$('stage').style.height=H+'px';
 $('stage').style.width=width+'px';
 $('size').style.marginTop=top+'px';
 $('size').style.width=width*scale+'px';$('size').style.height=H*scale+'px';
 root.setAttribute('width',width);root.setAttribute('height',H);
 root.setAttribute('viewBox',[viewLeft,viewTop,width,H].join(' '));
 root.classList.toggle('compact',scale<.62);
 if(viewRegion)$('keyboard').setAttribute('transform','translate('+keysLeft+' '+keysTop+') scale('+keyRatio+') translate(0 -837)');
 else $('keyboard').removeAttribute('transform');
 if(ui.pop==='preset'){
  const box=$('library'),width=clamp(1526*scale,Math.min(W-8,738),W-6);
  box.style.width=Math.floor(width)+'px';
  const y=overflow?toolbar+4:Math.round(top+75*scale);
  const end=overflow?h-3:Math.round(top+(ui.keys?833:880)*scale);
  box.style.top=y+'px';box.style.height=(end-y)+'px';
  box.classList.toggle('low',end-y<405);
  box.classList.toggle('narrow',width<850);
 }
 if(popMetrics[ui.pop])positionPopup();
 placeMenu();
}
// SVG <g inert> is not enforced by every WebKit host. Hide covered
// controls from sequential focus too, including freshly redrawn layers.
function coverStops(group,blocked){
 if(blocked){
  for(const item of group.querySelectorAll('[tabindex="0"]')){
   item.dataset.covered='1';item.setAttribute('tabindex','-1');
  }
  if(group.contains(document.activeElement))document.activeElement.blur();
 }else for(const item of group.querySelectorAll('[data-covered]')){
  delete item.dataset.covered;item.setAttribute('tabindex','0');
 }
}
function updateOverlay(){
 if(previousOverlay===ui.pop&&previousRegion===viewRegion)return;
 previousRegion=viewRegion;
 const browsing=ui.pop==='preset',covered=ui.pop==='settings';
 const previous=previousOverlay;
 previousOverlay=ui.pop;
 $('library').hidden=!browsing;$('veil').hidden=!popMetrics[ui.pop];
 $('zoomBar').toggleAttribute('inert',covered);
 for(const group of $('surface').children){
  const outside=!!viewRegion&&group.id!=='keyboard'&&!viewRegion.show.includes(group.id);
  group.style.display=outside?'none':'';
  const blocked=outside||covered||browsing&&!['keyboard','header'].includes(group.id);
  group.toggleAttribute('inert',blocked);
  group.style.pointerEvents=blocked?'none':'auto';
  group.setAttribute('aria-hidden',String(blocked));coverStops(group,blocked);
 }
 if(!ui.pop&&previous&&document.activeElement?.closest?.('#popup,#library')){
  root.querySelector('[data-do="pop:'+previous+'"]')?.focus({preventScroll:true});
 }
}
// Check the actual font fallback selected by this host. Do this on
// long name changes only, never on a meter tick or a slider move.
const titleFit=new Map();
function fitPresetTitle(){
 for(const el of $('patch-readout').querySelectorAll('text')){
  const name=el.textContent;
  if(name.length<12)continue;
  const max=el===el.parentNode.firstElementChild?267:289;
  const key=max+' '+el.getAttribute('font-size')+' '+name;
  if(!titleFit.has(key)){
   const width=el.getComputedTextLength();
   if(width<=0)continue;
   if(titleFit.size>192)titleFit.clear();
   titleFit.set(key,width>max?max/width:1);
  }
  const ratio=titleFit.get(key);
  if(ratio<1)el.setAttribute('transform','translate(336 0) scale('+ratio+' 1) translate(-336 0)');
 }
}
function layer(name,html){
 if(cached.get(name)===html)return;
 const group=$(name);
 cached.set(name,html);group.innerHTML=html;
 if(name==='header')fitPresetTitle();
 if(group.getAttribute('aria-hidden')==='true')coverStops(group,true);
}
let lastDraw=0;
function draw(){
 lastDraw=performance.now();
 if(frameRequest)cancelAnimationFrame(frameRequest);frameRequest=0;
 // During continuous edits only regenerate the affected layer. Keep the
 // keyboard, scopes, routes and focus alive. Full draw on gesture completion.
 if(gesture?.layer&&!ui.pop&&gesture.cmd!=='source'){
  const name=gesture.layer;
  if(name==='filters'&&moveFilter(gesture.id))return;
  const renderer={filters,oscillator,unison,editor:renderers[ui.page],mixer,macros,header}[name];
  if(renderer){
   layer(name,renderer());
   if(name==='filters'||name==='oscillator'||name==='editor')restoreDisplay();
   else paintNeedles();
   if(name==='header')paintLevels();
   return;
  }
 }
 const focused=document.activeElement,focus=focused?.dataset?.do;
 const focusedLayer=focused?.closest('#surface > g,#popup');
 resize();currentRoutes=activeRoutes();
 layer('header',header());layer('mixer',mixer());layer('oscillator',oscillator());
 layer('unison',unison());layer('filters',filters());layer('nav',nav());
 layer('editor',renderers[ui.page]());layer('macros',macros());drawKeys();layer('popup',popup());
 updateOverlay();
 if(ui.pop||!$('chooser').hidden)clearRouteReadout();
 else if(traced&&traced.isConnected)showRouteReadout(traced,true);
 else clearRouteReadout();
 if(focus&&document.activeElement===document.body){
  if(focusedLayer&&focusedLayer.getAttribute('aria-hidden')!=='true')
   focusedLayer.querySelector('[data-do="'+focus+'"]')?.focus({preventScroll:true});
 }
 if(keyboardNavigation)focusCue();
 paintLevels();restoreDisplay();
}
let keyLayout=null,keyButtons=new Map(),litKeys=new Set(),lastWheels=[];
function paintKey(id,down){
 const button=keyButtons.get(id);
 if(button)button.setAttribute('aria-pressed',String(down));
}
function drawKeys(){
 const shape=ui.keys?ui.oct:'closed';
 if(shape!==keyLayout){
  layer('keyboard',keyboard());keyLayout=shape;
  keyButtons.clear();litKeys.clear();lastWheels=[];
  for(const node of $('keyboard').querySelectorAll('[data-do^="note:"]'))
   keyButtons.set(Number(node.dataset.do.slice(5)),node);
 }
 if(!ui.keys)return;
 const active=new Set(pressed.values());
 for(const key of litKeys)if(!active.has(key))paintKey(key,false);
 for(const key of active)if(!litKeys.has(key))paintKey(key,true);
 litKeys=active;
 [pitch,modulation].forEach((value,i)=>{
  if(value!==lastWheels[i])$('wheelTick'+i).setAttribute('y',(951-90*value).toFixed(2));
  lastWheels[i]=value;
 });
}
function focusKey(id){
 const target=keyButtons.get(id);
 if(!target)return;
 for(const node of keyButtons.values())if(node.tabIndex===0)node.setAttribute('tabindex','-1');
 target.setAttribute('tabindex','0');target.focus({preventScroll:true});
}
const schedule=()=>{if(!frameRequest)frameRequest=requestAnimationFrame(draw)};
let levels=[0,0],peaks=[0,0],clips=[0,0],peakUntil=[0,0];
function paintLevels(){
 const now=performance.now();
 for(let i=0;i<2;i++)for(let j=0;j<12;j++){
  const el=$('led'+i+'-'+j);if(!el)continue;
  const c=j===11&&clips[i]>now?'#ff6348':j<levels[i]||j===peaks[i]-1?(j>9?A:M):'#34495a';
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
 springKey=null;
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
   ui.cc[a]=learnID;notify('CC '+a+' → '+paramName(learnID));learnID=-1;ui.learn=false;remember();draw();
  }
  if(Object.prototype.hasOwnProperty.call(ui.cc,a)&&!gesture){
   let id=ui.cc[a],list=choices(id);
   single(id,list?Math.round(b*(list.length-1)/127)/999:toggled(keys[id])?Number(b>=64):b/127);
  }
 }
 releaseWave();drawKeys();
}
function at(e,onKeys=false){
 const b=root.getBoundingClientRect();
 const x=(e.clientX-b.left)/scale+viewLeft,y=(e.clientY-b.top)/scale+viewTop;
 if(onKeys&&viewRegion)return [(x-keysLeft)/keyRatio,(y-keysTop)/keyRatio+837];
 return [x,y];
}
function hint(e,msg){
 const h=$('hint');h.hidden=false;h.textContent=msg;
 h.style.left=clamp(e.clientX+15,3,innerWidth-h.offsetWidth-5)+'px';
 h.style.top=clamp(e.clientY-45,4,innerHeight-35)+'px';
}
// Inspect routes in the fixed display. No floating tooltip over the control,
// no writes to the patch and no layout reads in the audio display loop.
let traced=null;
function clearRouteReadout(){
 if(!traced)return;
 traced=null;
 root.querySelectorAll('.route-focus').forEach(el=>el.classList.remove('route-focus'));
 $('patch-readout')?.removeAttribute('visibility');
 if($('route-readout'))$('route-readout').textContent='';
}
function showRouteReadout(control,force=false){
 if(!force&&traced===control)return;
 clearRouteReadout();
 if(!control||gesture||ui.pop||!$('chooser').hidden||!$('route-readout'))return;
 const [cmd,arg]=control.dataset.do.split(':'),id=Number(arg),isSource=cmd==='source';
 const k=cmd==='links'?id:control.closest('[data-param]')?.dataset.param;
 if(!isSource&&k==null)return;
 const list=isSource?currentRoutes.filter(q=>q.sources.includes(id)):linksFor(+k);
 if(!list.length)return;
 traced=control;
 for(const q of list){
  const to=mod.destinations[q.index]?.parameterId;
  root.querySelectorAll('[data-param="'+to+'"], [data-do="links:'+to+'"]').forEach(el=>el.classList.add('route-focus'));
  for(const s of q.sources)if(s)root.querySelectorAll('[data-do="source:'+s+'"]').forEach(el=>el.classList.add('route-focus'));
 }
 const title=isSource?sourceName(id):paramName(+k);
 const names=list.map(q=>(isSource?targetName(q):routeName(q)).replace(/(ENV|LFO|OSC) (\d)/g,'$1$2')+' '+display(q.amount));
 const top=title+(isSource?'':'  '+display(+k));
 const remaining=Math.max(0,30-top.length);
 const summary=top+(remaining>6?'  ·  '+short(patch.name,remaining):'');
 let n=Math.min(3,names.length);
 while(n>1&&names.slice(0,n).join(' · ').length>(n<list.length?30:34))n--;
 const detail=short(names.slice(0,n).join(' · '),n<list.length?30:34)+(n<list.length?' +'+(list.length-n):'');
 $('patch-readout').setAttribute('visibility','hidden');
 $('route-readout').innerHTML=fitLabel(334,21,summary,293,17,555,S)+
  fitLabel(334,45,detail,293,18,570,A);
}
function traceControl(e){
 if(gesture||!e.target.closest)return;
 const control=e.target.closest('#surface [data-do]');
 if(viewRegion)zoomReadout(control?.getAttribute('aria-label'));
 showRouteReadout(control);
}
document.addEventListener('pointerover',traceControl);
document.addEventListener('focusin',traceControl);
document.addEventListener('pointerout',e=>{if(!e.relatedTarget)clearRouteReadout()});
// The EQ bands share the same plot. A 24-unit hit box can overlap its
// neighbour. Use distance in screen coordinates, preferring the active band
// for coincident handles. Keep the chosen band throughout the gesture.
function getControl(e,node=document.elementFromPoint(e.clientX,e.clientY)){
 let control=node?.closest('[data-do]');
 if(!control?.dataset.do.startsWith('eqPoint:'))return control;
 let best=Infinity;
 for(const handle of $('editor').querySelectorAll('[data-do^="eqPoint:"]')){
  const box=handle.getBoundingClientRect();
  const dx=e.clientX-box.left-box.width/2,dy=e.clientY-box.top-box.height/2;
  if(Math.abs(dx)>box.width/2||Math.abs(dy)>box.height/2)continue;
  const d=dx*dx+dy*dy;
  if(d<best||(d===best&&handle.dataset.do.startsWith('eqPoint:'+(12+3*ui.eq)+':'))){
   best=d;control=handle;
  }
 }
 return control;
}
function updateGesture(e,first=false){
 let a=gesture;if(!a||e.pointerId!==a.pointer)return;
 const [pageX,y]=at(e,a.cmd==='wheel'),x=pageX-a.shift;
 const {cmd,id,args}=a;
 // Integrate pointer increments. Changing Shift in the middle of a drag
 // must never rescale the part already played or move a stationary cursor.
 const speed=e.shiftKey?(cmd==='tune'?.25:.1):1;
 const sx=(pageX-(a.lastX??a.x))*speed,sy=((a.lastY??a.y)-y)*speed;
 a.lastX=pageX;a.lastY=y;
 const dx=a.motionX=(a.motionX||0)+sx,dy=a.motionY=(a.motionY||0)+sy;
 if(Math.abs(pageX-a.x)+Math.abs(a.y-y)>2)a.moved=true;
 const anchorX=a.x-a.shift;
 if(first)a.relative=!!e.shiftKey||cmd==='eqPoint'&&args[5]===1;
 const px=anchorX+dx,py=a.y-dy;
 if(cmd==='source'){
  const target=getControl(e),to=target?.dataset.do||'';
  if(to.startsWith('page:')&&a.moved){ui.page=+to.split(':')[1];draw()}
  if(a.moved)hint(e,sourceName(id)+' → '+(target?.getAttribute('aria-label')||'Drop on control'));
  return;
 }
 if(cmd==='wheel'){wheel(!id,(953-y)/92);return}
 let entries=[],v;
 switch(cmd){
 case 'tune':{
  if(!a.moved)return;
  const target=a.tuning+Math.round(dy/6);
  entries=tuneEntries(target,a.originalOct);
  if(target===a.tuning)entries=entries.map(([i])=>[i,a.v[P(i)]]);
  if(entries.every(([i,x])=>val(i)===x))return;
  break;
 }
 case 'drag':case 'value':
  if(!a.moved)return;
  v=a.start+dy*Math.max(1,scale)/155;
  if(discrete(id))v=setNum(id,Math.floor(clamp(v)*(discrete(id)[0]-.01))+discrete(id)[1]);
  break;
 case 'fader':v=a.relative?a.start+dy/245:(433-py)/245;break;
 case 'slide':{
  const side=args[2]?(anchorX<args[0]+args[1]/2?-2:2):1;
  v=a.relative?a.start+side*dx/(args[1]-12):(px-args[0]-6)/(args[1]-12);
  if(!a.relative&&args[2])v=Math.abs(v*2-1);
  break;
 }
 case 'phase':v=a.relative?a.start+dx/(358*1.137):px<253?0:phaseRaw(clamp((px-254)/358));break;
 case 'res':v=a.relative?a.start+dy/65:(args[0]+76-py)/65;break;
 case 'axis':{
  const list=choices(id);
  const start=list?choice(id)/(list.length-1||1):a.start;
  v=clamp(a.relative?start+dx/args[1]:(px-args[0])/args[1]);
  if(list)v=Math.round(v*(list.length-1))/999;
  break;
 }
 case 'xy':case 'eqPoint':{
  if(cmd==='eqPoint'){ui.eq=(id-12)/3;schedule();if(!a.moved)return}
  const [other,X,Y,W,H]=args;
  entries=a.relative?[[id,a.v[id]+dx/W],[other,a.v[other]+dy/H]]:[[id,(px-X)/W],[other,1-(py-Y)/H]];
  break;
 }
 case 'envPoint':{
  if(!a.moved)return;
  const h=a.env, k=[null,'att','dec','slt',null,'rel'][id];
  entries=[[h+k,clamp(Math.cbrt(a.v[P(h+k)])+dx/(args[0]*.129))**3]];
  if(id===2||id===3){let q=h+(id===2?'sus':'sll');entries.push([q,a.v[P(q)]+dy/(88+editExtra())])}
  break;
 }
 case 'bandQ':v=a.start-dx*args[0]/(args[1]||75);break;
 case 'lfoAmp':v=a.start+dy/(83+editExtra());break;
 case 'stepY':ui.stepIndex=args[0];v=a.relative?a.start+dy/args[2]:(args[1]-py)/args[2];break;
 case 'velocity':{
  const i=clamp(Math.floor((x-132)/57.6),0,15),h=clamp((791+editExtra()-y)/(53+editExtra()));
  const j=a.lastStep??i;
  for(let n=Math.min(j,i);n<=Math.max(i,j);n++)entries.push([658+n,j===i?h:a.lastV+(h-a.lastV)*(n-j)/(i-j)]);
  a.lastV=h;a.lastStep=i;break;
 }
 case 'wrap':v=clamp(Math.ceil((x-132)/57.6)-1,0,15)/999;break;
 default:return;
 }
 if(v!==undefined){
  entries=[[id,v]];
 }
 if(entries.length){if(entries.some(([k,v])=>val(k)!==clamp(v)))changeValues(entries);hint(e,cmd==='tune'?'Pitch  '+signedText(pitchTotal())+' st':entries.map(([k])=>labelOf(k)+'  '+display(k)).join('  ·  '))}
}
function drop(a,e){
 const ctrl=getControl(e);
 if(!a.moved)return command('source:'+a.id);
 let keysToOffer=[];
 if(ctrl?.dataset.do.startsWith('xy:')||ctrl?.dataset.do.startsWith('eqPoint:'))keysToOffer=ctrl.dataset.do.split(':').slice(1,3).map(Number);
 else if(ctrl?.dataset.do.startsWith('links:'))keysToOffer=[Number(ctrl.dataset.do.split(':')[1])];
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
 keyboardNavigation=false;$('focusCue').hidden=true;
 clearRouteReadout();
 const control=getControl(e,e.target);
 if(e.target.closest('#surface')&&ui.pop){
  if(ui.pop==='settings'||ui.pop==='preset'&&!e.target.closest('#keyboard,#header'))return;
  if(ui.pop!=='preset'&&$('chooser').hidden&&!e.target.closest('#keyboard')&&control?.dataset.do!=='pop:'+ui.pop)command('close');
 }
 if(!$('chooser').hidden&&!e.target.closest('#chooser')){hideMenu();return}
 if(!control||e.target.closest('button,input,.sound'))return;
 e.preventDefault();anchor=at(e,!!control.closest('#keyboard'));anchorBox=control.getBoundingClientRect();
 const [cmd,raw,...rest]=control.dataset.do.split(':'),id=Number(raw);
 const field=control.querySelector('[data-anchor]');
 if(field)anchorBox=field.getBoundingClientRect();
 if(drags.has(cmd)||cmd==='note'){
  try{root.setPointerCapture(e.pointerId)}catch{} // synthetic test events lack a device
 }
 if(cmd==='note'){if(previewing)stopPreview();pointers.add(e.pointerId);note(e.pointerId,id,clamp(Math.round(75+(anchor[1]-857)*.35),1,127));return}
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
 for(const q of linksFor(id))rows.push([routeName(q)+'  '+display(q.amount)+'  →',()=>focusRoute(q)]);
 if(dest(id))rows.push(['Assign modulation source…',()=>choose('Source',src.slice(1).map((s,i)=>[sourceName(i+1),()=>assign(i+1,dest(id))]))]);
 choose(labelOf(id),rows);
});
// WebKitGTK may focus an SVG group without drawing :focus-visible.
// Track only keyboard navigation. Drawing a single HTML ring avoids relying
// on SVG outlines, which may be clipped by an embedded host.
let keyboardNavigation=false;
function focusCue(){
 const ring=$('focusCue'),node=document.activeElement;
 if(!keyboardNavigation||!node?.matches('svg [data-do],#library button,#library input,#zoomBar button,#chooser button,#chooser input')||node.closest('[aria-hidden="true"],[hidden]')){ring.hidden=true;return}
 const target=node===$('query')?node.closest('.search'):node;
 const b=target.getBoundingClientRect();
 if(!b.width||!b.height){ring.hidden=true;return}
 ring.style.left=Math.floor(b.left-1)+'px';ring.style.top=Math.floor(b.top-1)+'px';
 ring.style.width=Math.ceil(b.width+2)+'px';ring.style.height=Math.ceil(b.height+2)+'px';
 ring.hidden=false;
}
document.addEventListener('focusin',e=>{
 if(e.target.closest?.('svg [data-do]')&&e.target.matches(':focus-visible'))keyboardNavigation=true;
 focusCue();
 // On WebKitGTK the newly focused SVG key can report its old bounds
 // until the scroll-to-focus pass is complete.
 if(keyboardNavigation)requestAnimationFrame(focusCue);
});
document.addEventListener('focusout',()=>$('focusCue').hidden=true);
document.addEventListener('scroll',()=>{if(keyboardNavigation)focusCue()},true);
function panelTab(e){
 const visible=el=>el.getClientRects().length&&!el.closest('[hidden],[aria-hidden="true"]');
 const dialog=!$('chooser').hidden;
 let zones;
 if(dialog)zones=[$('chooser')];
 else if(ui.pop==='settings')zones=[$('popup')];
 else if(ui.pop==='preset')zones=[$('header'),$('keyboard'),$('library'),$('zoomBar')];
 else if(ui.pop)zones=[$('popup'),$('keyboard')];
 else return false;
 const stops=zones.flatMap(z=>Array.from(z.querySelectorAll('button:enabled:not([tabindex="-1"]),input:enabled,[tabindex="0"]:not(:disabled)')).filter(visible));
 if(!stops.length)return false;
 const from=stops.indexOf(document.activeElement);
 const next=stops[from<0?(e.shiftKey?stops.length-1:0):(from+(e.shiftKey?-1:1)+stops.length)%stops.length];
 e.preventDefault();
 if(next.closest('#choices'))focusChoice(next);
 else{
  $('choices').querySelector('.cursor')?.classList.remove('cursor');
  next.focus({preventScroll:true});
 }
 next.scrollIntoView({block:'nearest',inline:'nearest'});
 focusCue();return true;
}
// The selected member is UI state only. For the arpeggiator retain the
// column as focus proceeds through Pitch, Velocity and Tie.
function moveGroup(e,op,id,key){
 const row=arpRow(op,id);
 const bounds=groupsOfControls[op];
 if(!bounds&&row===null)return false;
 const [lo,hi]=bounds||[row,row+15];
 const dest=({home:lo,end:hi,arrowleft:Math.max(lo,id-1),arrowright:Math.min(hi,id+1)})[key];
 if(dest===undefined)return false;
 const group=e.target.closest('#surface > g');
 if(!group)return false;
 if(!group.querySelector('[data-do="'+op+':'+dest+'"]'))return false;
 e.preventDefault();
 if(row!==null){
  arpColumn=dest-row;
  for(const [name,start] of [['value',690],['velocity',658],['toggle',674]]){
   for(const node of group.querySelectorAll('[data-do^="'+name+':"]')){
    const num=Number(node.dataset.do.split(':')[1]);
    if(num>=start&&num<start+16)node.setAttribute('tabindex',num===start+arpColumn?'0':'-1');
   }
  }
 }else if(id!==dest)command(op+':'+dest);
 const next=group.querySelector('[data-do="'+op+':'+dest+'"]');
 next?.focus({preventScroll:true});next?.scrollIntoView({block:'nearest',inline:'nearest'});
 return true;
}
let springKey=null;
const piano='awsedftgyhujkolp;';
const physical=e=>/^Key[A-Z]$/.test(e.code)?e.code[3].toLowerCase():e.code==='Semicolon'?';':e.key.toLowerCase();
document.addEventListener('keydown',e=>{
 const key=e.key.toLowerCase(),editor=e.target.closest('input');
 const tab=key==='tab'||e.code==='Tab'||key==='iso_left_tab'||e.keyCode===9;
 if(tab||key.startsWith('arrow')||key==='home'||key==='end')keyboardNavigation=true;
 if(tab&&panelTab(e))return;
 if(key==='escape'){
  e.preventDefault();
  if(!$('chooser').hidden)hideMenu();
  else if(gesture)endGesture(true);
  else if(ui.learn||learnID>=0){ui.learn=false;learnID=-1;notify('Learn cancelled')}
  else if(ui.pop)command('close');else if(detailMode)command('fit');else{ui.page=0;panic()}
  return;
 }
 // Ignore stale events which a host delivers to an occluded SVG subtree.
 if(e.target.closest('#surface > [aria-hidden="true"]')){
  e.preventDefault();
  if(ui.pop==='preset')$('items').focus({preventScroll:true});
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
   if(e.target===$('entry')&&enterValue)e.target.value=+e.target.value-step*(e.shiftKey?.1:1);
   else{
    const rows=Array.from($('choices').querySelectorAll('button')),i=rows.indexOf(document.activeElement);
    const next=rows[i<0?(step>0?0:rows.length-1):(i+step+rows.length)%rows.length];
    focusChoice(next);next?.scrollIntoView({block:'nearest'});
   }
  }
  return;
 }
 if(ui.pop==='preset'&&e.target===$('items')&&key===' '&&!e.ctrlKey&&!e.metaKey&&!e.altKey){
  e.preventDefault();e.stopPropagation();
  if(!e.repeat&&!$('preview').disabled)command('preview');
  return;
 }
 if(ui.pop==='preset'&&e.target===$('items')&&['home','end','pageup','pagedown'].includes(key)){
  e.preventDefault();
  const delta=Math.max(1,Math.floor($('items').clientHeight/rowHeight)-1);
  moveSelection(({home:-Infinity,end:Infinity,pageup:-delta,pagedown:delta})[key]);return;
 }
 if(ui.pop==='preset'&&(e.target===$('query')||e.target===$('items')||key!=='enter'&&e.target.closest('#items'))&&['arrowdown','arrowup','enter'].includes(key)){
  e.preventDefault();
  if(key==='enter')command('load');else moveSelection(key==='arrowup'?-1:1);
  return;
 }
 if(editor)return;
 if(e.metaKey||e.ctrlKey){if(physical(e)==='z'){e.preventDefault();if(!gesture)command(e.shiftKey?'redo':'undo')}return}
 const cmd=e.target.closest('[data-do]')?.dataset.do;
 if(cmd&&!e.target.closest('button')){
  let [op,i]=cmd.split(':'),id=Number(i);anchorBox=(e.target.closest('[data-do]').querySelector('[data-anchor]')||e.target.closest('[data-do]')).getBoundingClientRect();
  if(moveGroup(e,op,id,key))return;
  if(op==='wheel'&&(['enter',' ','home'].includes(key)||key.startsWith('arrow'))){
   e.preventDefault();
   const bend=id===0,dir=({arrowup:1,arrowright:1,arrowdown:-1,arrowleft:-1})[key];
   if(bend&&dir)springKey=key;
   wheel(bend,dir?(bend?pitch:modulation)+dir*(e.shiftKey?1/127:.05):bend?.5:0);
   return;
  }
  if(['enter',' '].includes(key)){
   e.preventDefault();
   if(op==='note'){if(!e.repeat)note(8000,id);return}
   if(op==='tune')return pitchEntry();
   if(drags.has(op)&&e.target.closest('[data-param]'))return editNumber(+e.target.closest('[data-param]').dataset.param);
   return command(cmd);
  }
  if(op==='note'&&key.startsWith('arrow')){
   e.preventDefault();focusKey(id+({arrowright:1,arrowleft:-1,arrowup:12,arrowdown:-12})[key]);return;
  }
  if(key.startsWith('arrow')&&e.target.closest('[data-param]')){
   e.preventDefault();id=+e.target.closest('[data-param]').dataset.param;
   let d=['arrowup','arrowright'].includes(key)?1:-1;
   if(op==='tune'){changeValues(tuneEntries(pitchTotal()+d));finish();return}
   if(op==='inactive')return;
   const list=choices(id);
   if(list){
    let target=choice(id)+d;
    if(list===src)while(missingMacro(target))target+=d;
    return applyChoice(id,target);
   }
   single(id,discrete(id)?setNum(id,num(id)+d):toggled(keys[id])?Number(d>0):val(id)+d*(e.shiftKey?.001:.01));return;
  }
 }
 if(ui.pop==='settings'||!$('chooser').hidden||gesture||e.repeat)return;
 const i=piano.indexOf(physical(e));if(i>=0){if(previewing)stopPreview();heldKeys.add(i);note(5000+i,60+ui.oct*12+i)}
});
document.addEventListener('keyup',e=>{
 const i=piano.indexOf(physical(e));if(heldKeys.delete(i))off(5000+i);
 if(e.key===' '||e.key==='Enter')off(8000);
 if(springKey===e.key.toLowerCase()){springKey=null;wheel(true,.5)}
});
function blurUI(){
 keyboardNavigation=false;$('focusCue').hidden=true;
 clearRouteReadout();
 hideMenu();if(gesture)endGesture(true);stopPreview();releaseScreen();
 if(ui.hold){ui.hold=false;host('hold',{value:false});draw()}
}
window.addEventListener('blur',blurUI);
window.addEventListener('resize',()=>{resize(true);if(keyboardNavigation)focusCue()});
async function start(){
 try{
  const config=await host('ready');test=config.check;midiCount=config.midi;
  if(document.fonts)document.fonts.load('465 17px Saira').then(()=>{
   widths.clear();titleFit.clear();cached.delete('header');if($('surface'))schedule();
  }).catch(()=>{});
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

