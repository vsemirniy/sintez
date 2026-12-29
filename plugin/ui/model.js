'use strict';
const $=id=>document.getElementById(id);
const esc=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
const root=$('root'), clamp=(x,a=0,b=1)=>Math.max(a,Math.min(x,b)), seq=(n,fn)=>Array.from({length:n},(_,i)=>fn(i));
const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
const host=pluginRequest;
let toastTimer;
function notify(s,warn=false){
 const el=$('toast');el.hidden=false;el.textContent=String(s);el.className=warn?'warn':'';
 clearTimeout(toastTimer);toastTimer=setTimeout(()=>el.hidden=true,warn?6000:2000);
}
function report(e){notify(e.message||e,true);host('log',{text:String(e.stack||e)})}
window.addEventListener('error',e=>report(e.error||e.message));
window.addEventListener('unhandledrejection',e=>report(e.reason));
const {keys,defaults,curves,mod}=schema, ids=Object.fromEntries(keys.map((k,i)=>[k,i]));
const P=k=>{if(typeof k==='number'&&keys[k])return k;if(Object.prototype.hasOwnProperty.call(ids,k))return ids[k];throw Error('Unknown field '+k)};
const ui={osc:1,page:0,env:1,lfo:1,step:1,stepIndex:1,fx:5,slot:1,keys:true,pop:'',eq:1,zoom:0,motion:true,
 slope:false,curve:0,oct:0,learn:false,hold:false,cc:{},favorites:[],phrase:0};
let midiCount=0,test=false,playing=false,learnID=-1;
const init=()=>({id:-1,name:'Init',v:defaults.slice(),extended:false,clean:defaults.slice()});
let patch=init(),base=init(),confirmed=patch,alt=null,compare=false;
const past=[],future=[];
const copy=s=>({...s,v:s.v.slice()});
const val=k=>patch.v[P(k)]??defaults[P(k)], flag=k=>val(k)>.5, rawChoice=k=>Math.trunc(Math.fround(Math.fround(val(k))*Math.fround(999.98999)));
const arpMax={652:20,654:9,655:3,656:3,657:15};
const choice=k=>Math.min(rawChoice(k),arpMax[P(k)]??999);
const O=s=>'osc'+ui.osc+'_'+s,E=s=>'env'+ui.env+'_'+s,L=s=>'lfo'+ui.lfo+'_'+s,Q=s=>'stp'+ui.step+'_'+s,B=(s,n=ui.slot)=>'slot'+n+'_'+s;
const src=mod.sources.map(x=>x.index===0?'Off':x.name.replace(/^Mod(\d)$/,'Macro $1').replaceAll('_',' '));
const tgt=mod.destinations.map(x=>x.index===0?'Off':(x.kind==='amount'?'Depth · ':'')+keys[x.parameterId].replace(/^flt(\d)_cut$/,'F$1 Cutoff').replace(/^flt(\d)_res$/,'F$1 Res').replace(/^(osc|env|lfo)(\d)_/i,(_,a,n)=>a.toUpperCase()+' '+n+' ').replaceAll('_',' '));
const divisions=['16 bars','8 bars','4 bars','2 bars','1/1','1/2 D','1/1 T','1/2','1/4 D','1/2 T','1/4','1/8 D','1/4 T','1/8','1/16 D','1/8 T','1/16','1/32 D','1/16 T','1/32','1/64'];
const fxDiv=['1/64','1/32','1/16 T','1/32 D','1/16','1/8 T','1/16 D','1/8','1/4 T','1/8 D','1/4','1/2 T','1/4 D','1/2','1/1 T','1/2 D','1/1','2 bars','4 bars','8 bars','16 bars'];
const countNames=(n,unit,start=1)=>seq(n,i=>(i+start)+' '+unit+((i+start)==1?'':'s'));
const enumList={
 mode:['Mono 1','Mono 2','Mono 3','Mono 4','Poly 1','Poly 2'],poly:countNames(16,'Voice'),
 bend_up:seq(37,i=>'+'+i+' st'),bend_dn:seq(37,i=>'−'+i+' st'),
 arp_speed:divisions,arp_wrap:countNames(16,'Step'),arp_velocity:['Input 1','Input 2','Pattern','Combined'],
 arp_mode:['Up','Down','Up / Down','Up / Down +','Down / Up','Down / Up +','Random','As played','Step','Chord'],
 arp_octave:countNames(4,'Octave'),shp_mode:seq(11,i=>'Mode '+(i+1)),phs_stages:seq(9,i=>String(2*i+2)),
 chr_mode:seq(7,i=>'Mode '+(i+1)),del_stimeL:fxDiv,del_stimeR:fxDiv,rev_pretimeS:fxDiv,rev_mode:['Mode 1','Mode 2']
};
const models=['Bypass','Perfecto','Acido','Infecto','Scorpio','Combo','Shaper'];
const oscillatorTypes=['Classic','Noise','FM','AM / Sync','Saw PWM','Hard FM','Vowel'];
const waves=seq(49,i=>i===0?'Sine':'Wave '+i);
const waveforms=['Sine','Triangle','Pulse','S & H','S & G',...waves.slice(2)];
const addEnum=(prefix,map)=>{for(const [k,v] of Object.entries(map))enumList[prefix+k]=v};
for(let i=1;i<=4;i++){
 addEnum('osc'+i+'_',{type:oscillatorTypes,wave:waves,ucnt:countNames(9,'Voice'),uoct:seq(18,j=>j?'Chord '+j:'Unison')});
 addEnum('lfo'+i+'_',{time:divisions,form:waveforms,target1:tgt,target2:tgt});
 addEnum('env'+i+'_',{target1:tgt,target2:tgt});
 if(i<3){
  addEnum('stp'+i+'_',{time:divisions,mode:['Free','Sync','Host'],start:seq(16,i=>String(i+1)),stop:seq(16,i=>String(i+1))});
  addEnum('flt'+i+'_',{type:models});
 }
}
for(let n=1;n<=15;n++)addEnum('slot'+n+'_',{Src1:src,Src2:src,Trg1:tgt,Trg2:tgt,Trg3:tgt,Trg4:tgt});
const toggled=k=>/_(mute|ana|inv|key|link|rout|sync|mono|loop|rtrg|hold\d+|on|pingpong|hq|band|power)$|^(boost|warm|soft|drift|glide_log|anticlick)$/.test(k);
function choices(k){
 k=keys[P(k)];
 if(/^flt._mode/.test(k)){
  const type=choice(k.replace('mode','type'));
  if(type===3)return ['Low Pass','Band Pass','High Pass','Notch'];
  if(type===6)return ['Saturate','Foldback'];
  return seq([1,4,4,4,6,6,2][type]||1,i=>'Mode '+(i+1));
 }
 return enumList[k];
}
function discrete(k){
 k=keys[P(k)];
 if(/^osc._oct$/.test(k))return [9,-4,' oct'];
 if(/^osc._note$/.test(k))return [23,-11,' st'];
 if(k==='pitch_shift')return [129,-64,' st'];
 if(/^arp_note/.test(k))return [49,-24,' st'];
 if(/^arp_vel\d/.test(k))return [128,0,''];
 if(/_repeat/.test(k))return [4,1,'×'];
}
function num(k){let [n,off]=discrete(k);return Math.floor(Math.fround(Math.fround(val(k))*Math.fround(n-.01)))+off}
function setNum(k,x){let [n,off]=discrete(k);return clamp((Math.round(x)-off)/(n-1))}
const bipolar=k=>/_(amt\d|Amt\d|vel[12]|pan|lev)$/.test(k)&&!k.startsWith('arp');
const lerp=(a,v)=>{let x=clamp(v)*(a.length-1),i=Math.min(a.length-2,Math.floor(x));return a[i]+(a[i+1]-a[i])*(x-i)};
const inverse=(f,x)=>{let a=0,b=1;for(let i=0;i<32;i++){let c=(a+b)*.5;if(f(c)<x)a=c;else b=c}return (a+b)*.5};
const percent=x=>Math.round(x*100)+'%', signedText=n=>(n>0?'+':'')+n;
function unit(k,v){
 k=keys[P(k)];
 if(/^env._(att|dec|rel|slt)$/.test(k))return [1000*(1/48000+44*lerp(curves.time,v)),' ms'];
 if(/^lfo._rate$/.test(k))return [lerp(curves.rate,v),' Hz'];
 if(/fadein$/.test(k))return [1000*lerp(curves.fade,v),' ms'];
 if(/_fine$/.test(k))return [k==='pitch_fine'?198*v-99:100*lerp(curves.fine,v),' ct'];
 if(/^osc._phase$/.test(k))return [phasePos(v)*360,'°'];
 if(/_phase$/.test(k))return [v*360,'°'];
 if(bipolar(k))return [(2*v-1)*100,'%'];
 return [100*v,'%'];
}
function display(k){
 k=keys[P(k)];let v=val(k),list=choices(k);
 if(/^osc._phase$/.test(k)&&v<.03)return 'Auto';
 if(list)return list[choice(k)]??'ID '+choice(k);
 if(discrete(k))return num(k)+discrete(k)[2];
 if(toggled(k))return flag(k)?'On':'Off';
 let [x,u]=unit(k,v);
 if(u===' ms'&&x>=1000)return +(x/1000).toFixed(2)+' s';
 const z=u===' Hz'?+x.toFixed(2):Math.round(x);
 return (bipolar(k)||u===' ct'?signedText(z):z)+u;
}
const isDirty=()=>patch.v.length!==patch.clean.length||patch.v.some((v,i)=>v!==patch.clean[i]);
// A and B live only in this editor. An undo record holds a reference to
// the opposite immutable snapshot, never to another undo record.
const snapshotSide=()=>({patch:copy(patch),base});
const historyState=()=>({...snapshotSide(),compare,alt});
let patternPending=false,editStart=null,requesting=false,pending=null,persistTimer;
function remember(){
 clearTimeout(persistTimer);
 persistTimer=setTimeout(()=>host('prefs',{prefs:{...ui,pop:'',learn:false,hold:false}}),220);
}
function begin(){if(!editStart)editStart=historyState()}
function recordUndo(old){
 past.push(old);if(past.length>120)past.shift();future.length=0;
}
function finish(){
 if(!editStart)return;
 if(patternPending){patternPending=false;queue(false)}
 const old=editStart;editStart=null;
 if(old.compare!==compare||old.patch.id!==patch.id||old.patch.v.length!==patch.v.length||old.patch.v.some((v,i)=>v!==patch.v[i]))recordUndo(old);
 host('dirty',{value:isDirty()});draw();
}
function cancelEdit(){
 patternPending=false;
 if(editStart){patch=editStart.patch;base=editStart.base;editStart=null;queue(false);draw()}
}
function validDepth(entries){
 if(!entries.some(([k])=>choices(k)===tgt))return true;
 const edit=new Map(entries.map(([k,x])=>[P(k),Math.trunc(Math.fround(x)*999.98999)]));
 const all=routes(),owners=new Map(all.map(q=>[P(q.amount),q]));
 const next=q=>edit.get(P(q.target))??q.index;
 for(const q of all){
  const idx=next(q),d=mod.destinations[idx];
  if(!d&&edit.has(P(q.target)))return false;
  if(d?.kind!=='amount')continue;
  const owner=owners.get(d.parameterId);
  if(!owner)continue;
  if(edit.has(P(q.target))||edit.has(P(owner.target))){
   const direct=mod.destinations[next(owner)];
   if(owner===q||direct?.kind==='amount'||(edit.has(P(q.target))&&(!next(owner)||!owner.sources.some(Boolean))))return false;
  }
 }
 return true;
}
// A legacy sound can carry old route data. Keep that data intact on
// import/recall, but only offer new macro assignments on an extended copy.
const missingMacro=source=>source>=26&&source<=29&&patch.v.length===714;
function changeValues(entries){
 if(patch.v.length===714&&entries.some(([k,v])=>choices(k)===src&&missingMacro(Math.trunc(Math.fround(v)*Math.fround(999.98999))))){
  notify('Legacy sound · Extend a copy to use macros',true);return false;
 }
 if(!validDepth(entries)){notify('Choose the depth of an active direct route. Depth chains and loops cannot play.',true);return false}
 if(entries.some(([k,v])=>P(k)>=patch.v.length||!Number.isFinite(v))){
  notify('Legacy patch · Settings → Extend copy to edit performance controls',true);return;
 }
 begin();
 for(let [k,v] of entries)patch.v[P(k)]=clamp(v);
 // Pattern cells require a cold install in this host. Commit the entire
 // stroke once instead of restarting the held voice at every mouse event.
 if(gesture&&entries.every(([k])=>[[458,473],[562,577],[658,673],[690,705]].some(([lo,hi])=>P(k)>=lo&&P(k)<=hi)))patternPending=true;
 else queue(false);
 schedule();return true;
}
function single(k,v){changeValues([[k,v]]);finish()}
function install(next,asBase=true){
 begin();patch=copy(next);if(asBase)base=copy(next);queue(true);finish();
}
function undo(redo=false){
 loadToken++;stopPreview();
 const from=redo?future:past,to=redo?past:future;
 if(!from.length)return;
 to.push(historyState());const state=from.pop();
 const unchanged=patch.id===state.patch.id&&patch.name===state.patch.name&&patch.v.length===state.patch.v.length&&patch.v.every((v,i)=>v===state.patch.v[i]);
 patch=state.patch;base=state.base;compare=state.compare;alt=state.alt;
 if(!unchanged)queue(false);
 host('dirty',{value:isDirty()});draw();
}
// At most one native transaction and one coalesced latest state. UI navigation
// never feeds rounded labels or display values back into the synthesizer.
function queue(replace){
 pending={...historyState(),replace:!!(replace||pending?.replace)};
 if(!requesting)void pump();
}
let applied=0,lastError='';
async function pump(){
 requesting=true;
 while(pending){
  let next=pending;pending=null;
  try{
   await host('update',{v:next.patch.v,name:next.patch.name,replace:next.replace});
   confirmed=next;applied++;lastError='';
  }catch(e){
   lastError=e.message||String(e);
   if(!pending){
    patch=copy(confirmed.patch);base=confirmed.base;compare=!!confirmed.compare;alt=confirmed.alt||null;editStart=null;
    const prev=past[past.length - 1]?.patch;
    if(prev&&prev.id===patch.id&&prev.v.length===patch.v.length&&prev.v.every((v,i)=>v===patch.v[i]))past.pop();
    notify(lastError,true);host('dirty',{value:isDirty()});draw();
   }
  }
 }
 requesting=false;
}
async function settle(){while(requesting||pending)await wait(8);return !lastError}
confirmed=historyState();
function routes(){
 let list=[];
 for(let n=1;n<=15;n++)for(let j=1;j<=4;j++){
  const target=B('Trg'+j,n);
  list.push({sources:[choice(B('Src1',n)),choice(B('Src2',n))],amount:B('Amt'+j,n),target,index:choice(target),page:6,slot:n,j});
 }
 for(const prefix of ['env','lfo'])for(let n=1;n<=4;n++)for(let j=1;j<=2;j++){
  let h=prefix+n+'_',target=h+'target'+j;
  list.push({sources:[(prefix==='env'?4:8)+n],amount:h+'amt'+j,target,index:choice(target),page:prefix==='env'?1:2,slot:n,j});
 }
 return list;
}
const activeRoutes=()=>routes().filter(q=>q.index&&q.sources.some(Boolean));
const dest=k=>mod.destinations.find(q=>q.parameterId===P(k))?.index;
const short=(s,n=14)=>String(s).length<=n?s:String(s).slice(0,n-1)+'…';

