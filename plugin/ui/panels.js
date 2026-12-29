'use strict';
let pressed=new Map(), pitch=.5, modulation=0, waveTable=[], currentRoutes=[], frameRequest=0;
const phasePos=x=>x<.03?0:x<.06?.0001:clamp(x*1.137-.06);
const phaseRaw=x=>x<.009?.04:(x+.06)/1.137;
const parameterWords={osc:'OSC',env:'ENV',lfo:'LFO',flt:'Filter',stp:'Step',eq:'EQ',arp:'ARP',phs:'Phaser',shp:'Shaper',chr:'Chorus',del:'Delay',rev:'Reverb',ucnt:'Voices',udet:'Detune',uoct:'Intervals',uwid:'Width',uden:'Density',frq:'Frequency',lev:'Gain',vol:'Volume',att:'Attack',dec:'Decay',rel:'Release',sus:'Sustain',amp:'Depth',amt:'Amount',src:'Source',trg:'Target',cut:'Cutoff',res:'Resonance',dn:'Down',wtmix:'WT Mix',mixto:'Filter Input',vel:'Velocity',rtrg:'Retrigger',sym:'Symmetry',fback:'Feedback',oct:'Octave',sll:'Slope level',slt:'Slope time',crv:'Curve'};
const labelOf=k=>keys[P(k)].replace(/([a-z])([A-Z])/g,'$1 $2').replaceAll('_',' ').replace(/([a-z]+)(\d*)/gi,(_,w,n)=>
 (parameterWords[w.toLowerCase()]||w[0].toUpperCase()+w.slice(1))+(n?' '+n:''));

const wrap=(k,cmd,svg,label=labelOf(k))=>{
 let id=P(k),disabled=id>=patch.v.length||[10,257,723,724].includes(id);
 return `<g data-param="${id}" opacity="${disabled?.48:1}">${tag(disabled?'inactive:'+id:cmd,label+' '+display(k),svg)}</g>`;
};
const hit=(x,y,w,h)=>r(x,y,w,h,'transparent');
const action=(cmd,x,y,w,h,name,b='')=>tag(cmd,name,b+hit(x,y,w,h));
const valueBox=(k,x,y,w=90,h=27,s=17,text=display(k))=>wrap(k,'value:'+P(k),field(x,y,w,h,text,s));
const pick=(k,x,y,w,h=31,s=17)=>wrap(k,'pick:'+P(k),menu(x,y,w,choices(k)===tgt&&choice(k)?targetName({index:choice(k)}):display(k),h,'',s));
const toggle=(k,x,y,w,name,h=30)=>wrap(k,'toggle:'+P(k),btn(x,y,w,h,name,flag(k)),name);
const linksFor=k=>currentRoutes.filter(q=>mod.destinations[q.index]?.parameterId===P(k));
const paramName=k=>labelOf(k).replace(/^Filter (\d) /,'F$1 ').replace(/^OSC (\d) /,'OSC $1 ')
 .replace(/^(F\d) Resonance/,'$1 Res').replace('Wt Mix','WT Mix').replace('Drywet','Wet');
const macroNames=['Bright','Width','Motion','Space'];
const sourceName=id=>patch.id===-2&&id>=26&&id<=29?macroNames[id-26]:
 (src[id]||'Off').replace(/^(LFO|Env|ENV|Step)(\d)/i,(_,k,n)=>k.toUpperCase()+' '+n);
const routeName=q=>q.sources.filter(Boolean).map(sourceName).join(' × ');
function targetName(q){
 const d=mod.destinations[q.index];
 if(!d||!keys[d.parameterId])return 'ID '+q.index;
 return (d.kind==='amount'?'Depth · ':'')+paramName(d.parameterId);
}
const routeInfo=q=>routeName(q)+' → '+targetName(q)+'  '+display(q.amount);
function pin(k,x,y,links=linksFor(k)){
 if(!links.length)return '';
 const multi=links.length>1;
 return action('links:'+P(k),x-11,y-11,22,22,links.map(routeInfo).join(', '),
  `<circle class="pin-ring" cx="${x}" cy="${y}" r="${multi?10:6}" fill="${A}" stroke="${INK}" stroke-width="2"/>`+
  (multi?t(x,y,links.length,links.length>9?12:14,610,INK):''));
}
function dialFace(k,x,y,R){
 const id=P(k),links=linksFor(k),primary=/^osc\d_ctrl[AB]$/.test(keys[id])||id===103||id===107;
 let svg=knob(x,y,R,val(k),primary,id>=714&&id<=717?A:M);
 // A single signed excursion is meaningful. Never imply several sources
 // are a single summed range. The amber count opens every assignment.
 if(links.length===1){
  const pointAt=v=>[x+Math.cos((135+270*v)*Math.PI/180)*(R*.72),y+Math.sin((135+270*v)*Math.PI/180)*(R*.72)];
  let a=val(k),end=clamp(a+val(links[0].amount)*2-1);
  if(Math.abs(end-a)*R>.25)svg+=p(seq(26,i=>(i?'L':'M')+pointAt(a+(end-a)*i/25).join(' ')).join(''),A,2.4);
 }
 return svg;
}
function dial(k,x,y,R){
 const id=P(k);
 return wrap(k,'drag:'+id,dialFace(k,x,y,R))+pin(id,x+R-1,y-R+6);
}
function slider(k,x,y,w,wide=false,col=M,bip=false){
 const svg=bip?signed(x,y,w,val(k)*2-1,col):slide(x,y,w,val(k),wide,col);
 return wrap(k,'slide:'+P(k)+':'+x+':'+w+':'+Number(wide),svg+hit(x-4,y-14,w+8,28))+
 pin(k,x+w-5,y-23);
}
function header(){
 const icon=(x,d,cmd,label,active=true)=>action(cmd,x-21,13,42,44,label,g(x,35,p(d,active?T:'#758390',2.2)));
 const divider=x=>line(x,16,x,54,'#42505e',1.25);
 const name=patch.name,dirty=isDirty(),fav=isFavorite(patch.id);
 const bank=catalog[patch.id]?.bank||(patch.name==='Init'?'SINTEZ':'Current project');
 const gear=p('M-3 -12H3L4 -9L6 -8L9 -9L12 -4L10 -2V2L12 4L9 9L6 8L4 9L3 12H-3L-4 9L-6 8L-9 9L-12 4L-10 2V-2L-12 -4L-9 -9L-6 -8L-4 -9Z',ui.learn?A:T,1.8)+dot(0,0,3.8,'none',ui.learn?A:T,1.8);
 return r(0,0,1536,70,'@bar')+line(0,70,1536,70,'#425261')+
 action('magnify',7,5,217,60,'Enlarge module',
  g(17,24,'<g transform="scale(.55)">'+logo+'</g>')+
  g(193,33,p('M-10 0a10 10 0 1 1 20 0a10 10 0 1 1-20 0M8 8l9 9M-4.5 0h9M0 -4.5v9',S,2.1,'none','class="glass"'),'class="lens"'))+
 r(233,7,532,56,'#091117',3,'#3c4c5a',1.3)+line(283,18,283,52,RULE)+line(674,18,674,52,RULE)+
 action('pop:preset',234,9,48,52,'Open preset library',g(258,35,p('M-11 8V-8H-4L0 -4H11V8ZM-11 -1H10',M,2)))+
 action('prev',284,9,43,52,'Previous preset',p('M309 27l-8 8 8 8',T,2.1))+
 action('next',631,9,42,52,'Next preset',p('M648 27l8 8 -8 8',T,2.1))+
 action('pop:preset',327,9,304,52,'Preset library · '+patch.name,
  '<g id="route-readout"></g><g id="patch-readout">'+fitLabel(336,21,bank,269,15.3,510,S)+
  fitLabel(336,45,name,291,21.3,620,'#edfafc')+
  (dirty?dot(615,22,4,A):'')+'</g>')+
 action('fav',675,9,45,52,'Favorite',g(698,35,p('M0 -11L3 -4 11 -3 5 2 7 10 0 6 -7 10 -5 2 -11 -3 -3 -4Z',fav?A:S,1.9,fav?A:'none')))+
 icon(742,'M-9 -10H5L10 -5V10H-9ZM-5 -9V-3H4V-9M-5 9V2H6V9','save','Save copy')+
 icon(797,'M-5 -9L-11 -3L-5 3M-10 -3H4A6 6 0 0 1 4 9H-2','undo','Undo',past.length)+
 icon(843,'M5 -9L11 -3L5 3M10 -3H-4A6 6 0 0 0 -4 9H2','redo','Redo',future.length)+divider(875)+
 r(886,17,143,36,INK,2,RULE)+idx(2,i=>{
  const active=!!i===compare,x=887+i*38;
  return action('side:'+i,x,14,38,42,'Compare '+(i?'B':'A'),r(x+1,19,36,32,active?'#294641':'transparent',1)+
   (active?line(x+2,50,x+36,50,M,2.6):'')+t(x+19,35,i?'B':'A',19,610,active?M:S));
 })+line(964,22,964,48,RULE)+
 action('snapshot',966,14,62,42,compare?'Copy B to A…':'Copy A to B…',t(996,35,compare?'B → A':'A → B',17,560,S))+
 menu(1043,17,136,display(0)+(choice(0)>=4?' · '+(choice(1)+1)+'v':''),36,'pop:voices',17)+
 action('pop:settings',1188,12,42,46,'Settings',g(1209,35,gear))+divider(1241)+
 idx(2,i=>t(1261,27+i*16,i?'R':'L',14,600,S)+idx(12,j=>r(1275+j*8,22+i*16,6.6,10,'#34495a',.6,'none',0,`id="led${i}-${j}"`)))+
 divider(1385)+action('pop:master',1391,12,74,46,'Master',t(1427,35,'Master',17,570))+
 dial(9,1496,35,26);
}
function mixer(){
 return panel(11,82,214,443)+title(29,106,'Mixer')+line(28,128,208,128)+idx(4,i=>{
  let x=45+i*50,y=433-val(21+i)*245,m=flag(438+i),on=ui.osc===i+1,fg=m?A:on?M:T;
  const scale=idx(11,j=>line(x-15,188+j*24.5,x-(j%5?12:7),188+j*24.5,j%5?'#728392':'#afc1ce',1.25));
  return action('osc:'+(i+1),x-20,137,40,36,'Select OSC '+(i+1),(on?cutMark(x-17,140,34,30,M):'')+t(x,155,i+1,19,620,on?INK:fg))+
  wrap(21+i,'fader:'+(21+i),line(x,188,x,433,'#090f15',9)+scale+
   line(x,y,x,433,m?'#546473':on?M:'#8ab7ce',3.3)+
   r(x-17,y-15,34,30,'#09131a',3)+r(x-15.5,y-13,31,26,'@sliderCap',2,'#869aaa',1.3)+
   [-8,-5,5,8].map(n=>line(x-8,y+n,x+8,y+n,'#27303a',1.3)).join('')+
   line(x-13,y,x+13,y,fg,2.6)+hit(x-20,175,40,274))+pin(21+i,x+14,175)+
  wrap(438+i,'toggle:'+(438+i),r(x-18,477,36,31,m?A:'@button',2,m?A:'#4e5e70')+t(x,493,'M',18,610,m?INK:T),'Mute OSC '+(i+1))+
  wrap(21+i,'value:'+(21+i),t(x,461,percent(val(21+i)),16,530,m||!val(21+i)?S:on?M:T)+hit(x-22,450,44,23));
 });
}
function pathSamples(n,x,w,fn){
 return idx(n+1,i=>(i?'L':'M')+(x+w*i/n).toFixed(2)+' '+fn(i/n).toFixed(2));
}
function cycle(i,u){const a=waveTable[i];return a?lerp(a,clamp(u)):Math.sin(u*Math.PI*2)}
const scopeView={key:'',busy:false,reference:[],live:[],osc:-1};
function requestScope(){
 
 const m=scopeView,osc=ui.osc-1;
 const key=osc+'/'+patch.v.slice(25+19*osc,44+19*osc).join('/');
 if(osc!==m.osc){m.osc=osc;m.key='';m.reference=[];m.live=[]}
 m.want=key;
 if(m.busy||m.key===key)return;
 // While playing the live tap supersedes the reference. Rebuild once on release.
 if(ui.motion&&pressed.size&&m.live.length&&val(20+ui.osc)>0&&!flag(O('mute')))return;
 m.busy=true;
 host('oscTrace',{osc,v:patch.v}).then(points=>{
  if(m.want===key){m.key=key;m.reference=points;paintWave()}
 }).catch(e=>{m.key=key;report(e)}).finally(()=>{m.busy=false;if(m.key!==m.want)requestScope()});
}
function oscillator(){
 const o=ui.osc-1, ph=val(O('phase')),X=254+358*phasePos(ph);
 requestScope();
 const wt=val(O('wtmix'))>.000001;
 return panel(236,82,394,443)+idx(4,i=>{
  const x=249+94*i,volume=val(21+i),mute=flag(438+i),active=i===o;
  const text='OSC '+(i+1),c=mute?A:active?M:volume?T:S;
  const led=mute?p(`M${x+9} 103l9 9m-9 0l9 -9`,A,2):
   line(x+13,102,x+13,114,'#485968',3)+(volume?line(x+13,114,x+13,114-12*volume,c,3):'');
  return action('osc:'+(i+1),x,89,87,36,text+' · '+(mute?'Muted':percent(volume)),
   (active?cutMark(x,90,87,35,'#0e2427')+line(x,124,x+78,124,M,2.8):r(x,90,87,35,'#1a242e',1))+
   led+t(x+49,107,text,17.5,active?640:560,c));
 })+
 pick(O('type'),249,135,174)+
 wrap(O('wave'),'pick:'+P(O('wave')),r(435,135,181,30,'@input',2,'#445469')+
 left(446,150,'WT',16,575,wt?M:S)+left(484,150,short(display(O('wave')),12),17,555,wt?T:S)+chev(600,150),'Wave table · mix '+percent(val(O('wtmix'))))+
 wrap(O('phase'),'phase:'+P(O('phase')),graph(248,175,370,93)+`<g clip-path="url(#waveWindow)" pointer-events="none"><g id="oscMotion">
 <path id="oscFill" fill="url(#green)"/><path id="oscLine" fill="none" stroke="#66f3d4" stroke-width="2.6" stroke-linejoin="round"/>
 </g></g>`+p(`M${X} 176V263`,T,1.4,'none','stroke-dasharray="6 5"')+point(X,263,M,5.5))+
 ['Pitch','Fine','Phase'].map((v,i)=>t(309+124*i,284,v,18,570)).join('')+
 wrap(O('note'),'tune:'+P(O('note')),field(258,299,102,27,signedText(12*num(O('oct'))+num(O('note')))+' st')+
 p('M268 309l4 -4 4 4M268 316l4 4 4 -4',S,1.5))+pin(O('note'),357,303)+
 valueBox(O('fine'),388,299)+pin(O('fine'),475,303)+valueBox(O('phase'),512,299,90,27,17,ph<.03?'Auto':Math.round(phasePos(ph)*360)+'°')+pin(O('phase'),600,303)+
 idx(2,i=>{let k=O(i?'ctrlB':'ctrlA'),x=346+i*176;return t(x,346,i?'Ctrl B':'Ctrl A',19,605)+dial(k,x,403,44)+valueBox(k,x-45,447)})+
 left(249,498,'WT Mix',18,600)+slider(O('wtmix'),336,499,191)+valueBox(O('wtmix'),548,485,68,28);
}
function unison(){
 const poly=choice(O('ucnt'))>0;
 return panel(641,82,383,443)+title(660,106,'Unison')+
 action('pop:osc',827,86,179,42,'Oscillator settings',g(836,95,iconArt(4,S))+end(985,106,'OSC settings',17,545,T)+chev(1001,106))+
 pick(O('ucnt'),661,135,166)+pick(O('uoct'),845,135,160)+
 `<g opacity="${poly?1:.76}">`+t(729,190,'Detune',18,600)+dial(O('udet'),729,250,44)+valueBox(O('udet'),684,295)+
 left(828,190,'Density',18,600)+end(980,190,percent(val(O('uden'))))+slider(O('uden'),829,216,172)+
 left(828,260,'Width',18,600)+end(980,260,percent(val(O('uwid'))))+slider(O('uwid'),829,286,172,true)+'</g>'+
 ['ana','inv','key'].map((v,i)=>toggle(O(v),660+i*120,339,106,['Analog','Invert','Key'][i],32)).join('')+
 line(660,388,1007,388)+title(660,408,'Oscillator mix')+line(831,424,831,502)+
 idx(2,i=>{let x=i?855:675,w=i?150:133;return t(x+w/2,433,i?'Filter Input':'Pan',18,565)+slider(O(i?'mixto':'pan'),x,463,w,false,M,!i)+left(x,490,i?'F1':'L',16,550,S)+t(x+w,490,i?'F2':'R',16,550,S,'end')});
}
const measured=new Map();
// Coalesce changes per filter on the worker. Keep the last measured curve
// on screen throughout the next request, including during linked drags.
function requestFilter(i,v){
 
 let m=measured.get(i);
 if(!m){m={};measured.set(i,m)}
 m.want=v.join('/');m.v=v;
 if(m.busy||m.key===m.want)return;
 m.busy=true;
 (async()=>{
  try{
   while(m.key!==m.want){
    const key=m.want;
    const samples=await host('measure',{v:m.v});
    m.key=key;
    if(samples.length>1){
     m.samples=samples;
     m.target=samples.map(db=>i===2?797-114*clamp(.5+db/40):i===3?793-113*clamp(1+db/64):clamp(23-1.42*db,4,82));
     if(!m.curve||m.curve.length!==samples.length)m.curve=m.target.slice();
     m.changed=true;kickDisplay();
    }else if(key===m.want){
     m.changed=false;m.path='';m.curve=null;
     $('response'+i)?.removeAttribute('d');
     $('responseFill'+i)?.removeAttribute('d');
    }
   }
  }catch(e){m.key=m.want;report(e)}finally{m.busy=false}
 })();
}
function fxPath(i,v){
 requestFilter(i,v);
 return `<path id="response${i}" stroke="#65ebcf" fill="none" stroke-width="2.8" stroke-linejoin="round"/>`;
}
function filterCursor(i,gy,cut,res,link,eff){
 const x=1063+326*cut,Y=gy+76-65*res;
 return (link?line(1063+326*eff,gy+2,1063+326*eff,gy+85,A,1.5)+left(1063,gy+15,'F2 '+percent(eff),14,600,A):'')+point(x,Y);
}
function resonanceThumb(gy,res){
 const y=gy+76-65*res;
 return line(1405.5,y,1405.5,gy+76,M,3.4)+r(1396,y-7,19,14,'@cap',2,INK,1.5)+line(1399,y,1412,y,INK,2.1);
}
// Do not rebuild either analyser or the other filter during a drag.
// Invalidate the HTML cache so undo/cancel and the final full draw agree.
function moveFilter(id){
 if(![103,104,107,108].includes(id))return false;
 const layer=$('filters');
 for(let i=0;i<2;i++){
  const k=103+i*4,link=i&&flag(110);
  const own=id===k||id===k+1;
  if(!own&&!(link&&id===103))continue;
  const cut=val(k),res=val(k+1),y=125+i*150,gy=y+48;
  const eff=link?clamp(val(103)+cut*2-1):cut;
  const cursor=$('filterCursor'+i);
  if(!cursor)return false;
  cached.delete('filters');
  requestFilter(i,[val(k-2),val(k-1),eff,res]);
  cursor.innerHTML=filterCursor(i,gy,cut,res,link,eff);
  if(!own)continue;
  const dial=layer.querySelector('[data-do="drag:'+k+'"]');
  const box=layer.querySelector('[data-do="value:'+k+'"]');
  const text=link?signedText(Math.round(200*cut-100))+'%':display(k);
  if(box.querySelector('text').textContent!==text||Number(dial.querySelector('[data-needle]').dataset.needle)!==cut){
   dial.innerHTML=dialFace(k,1464,y+74,40);
   box.querySelector('text').textContent=text;
   for(const node of [dial,box,cursor.parentElement])node.setAttribute('aria-label',labelOf(k)+' '+display(k));
  }
  if(id===k+1||gesture.cmd==='xy'){
   const thumb=$('resThumb'+i);
   thumb.innerHTML=resonanceThumb(gy,res);
   thumb.parentElement.setAttribute('aria-label',labelOf(k+1)+' '+display(k+1));
  }
 }
 paintNeedles();return true;
}
function filters(){
 return panel(1035,82,491,443)+title(1053,106,'Filters')+p('M1336 112l5 -7 4 5 5 -11 5 12 4 -4 5 5',SKY,1.9)+t(1505,107,'Output spectrum',16,540,SKY,'end')+line(1053,125,1510,125)+idx(2,i=>{
 const y=125+i*150,gy=y+48,k=103+i*4,type=choice(k-2),cut=val(k),res=val(k+1),link=i&&flag(110);
 const eff=link?clamp(val(103)+cut*2-1):cut;
 requestFilter(i,[val(k-2),val(k-1),eff,res]);
 const graphic=`<g pointer-events="none" opacity="${type?1:.26}">
  <path id="spec${i}" transform="translate(1055 ${gy+84})" fill="url(#spectrumWash)" stroke="#8cc6ff" stroke-opacity=".8" stroke-width="1.25" stroke-linejoin="round"/>
  <g transform="translate(1054 ${gy})"><path id="responseFill${i}" fill="url(#green)"/><path id="response${i}" fill="none" stroke="#65ebcf" stroke-width="3.1" stroke-linejoin="round"/></g>
 </g>`;
 return action('pop:filter'+(i+1),1047,y+8,57,34,'Filter '+(i+1)+' settings',
  dot(1061,y+25,4.6,type?M:INK,type?M:S,1.6)+left(1074,y+25,'F'+(i+1),18,610,type?M:S))+
 pick(k-2,1107,y+9,133,31,17)+(type?pick(k-1,1247,y+9,121,31,16):r(1247,y+10,121,29,'#18232b',2)+t(1307,y+25,'—',17,510,S))+
 t(1403,y+19,'Res',16,540,S)+`<g opacity="${type?1:.69}">`+wrap(k,'xy:'+k+':'+(k+1)+':1063:'+(gy+11)+':326:65',graph(1051,gy,343,87)+graphic+
 `<g id="filterCursor${i}">`+filterCursor(i,gy,cut,res,link,eff)+'</g>')+
 wrap(k+1,'res:'+(k+1)+':'+gy,r(1400,gy+4,11,79,'#101416',3,'#52657c')+
 line(1405.5,gy+11,1405.5,gy+76,'#768386',2)+`<g id="resThumb${i}">`+resonanceThumb(gy,res)+'</g>'+hit(1393,gy,25,87))+pin(k+1,1405,gy-11)+
 t(1464,y+19,link?'Offset':type===6?'Drive':'Cutoff',18,600)+dial(k,1464,y+74,40)+valueBox(k,1420,y+115,90,26,17,link?signedText(Math.round(200*cut-100))+'%':display(k))+'</g>';
 })+line(1053,274,1510,274)+line(1053,431,1510,431)+line(1193,448,1193,502)+line(1350,448,1350,502)+
 idx(2,i=>t(1112+153*i,452,i?'Balance':'Keytrack',17,600)+slider(112-i,1055+158*i,485,115))+toggle(109,1368,458,64,flag(109)?'PAR':'SER',33)+toggle(110,1443,458,65,'LINK',33);
}
// The large performance view uses the same four controls. Show actual
// destinations and amounts alongside each knob, with direct jumps to slots.
function macroDesk(legacy,count){
 const titleAction=legacy?end(585,103,'Extend a copy to edit macros',17,515,S)+btn(607,85,170,35,'Extend copy',false,'extend',16):
  count?action('macroLinks',569,84,211,38,'View all macro routes',
   end(751,103,count+(count===1?' route':' routes'),17,540,T)+chev(768,103)):
  end(777,103,'Select a macro to assign',16,500,S);
 return r(0,76,805,455,'@faceplate')+title(22,103,'Macros')+titleAction+
  line(20,130,785,130)+line(20,329,785,329)+line(403,144,403,515)+
  idx(4,i=>{
   const id=714+i,s=26+i,x=17+393*(i%2),y=143+199*Math.floor(i/2);
   const name=sourceName(s),links=currentRoutes.filter(q=>q.sources.includes(s));
   const head=legacy?left(x+123,y+74,name,21,610):action('source:'+s,x+119,y+4,253,38,name+' · Modulation destinations',
    grip(x+124,y+22,links.length?A:S)+left(x+140,y+22,name,21,610)+
    (links.length?end(x+343,y+22,links.length===1?'1 route':links.length+' routes',15,480,S):'')+chev(x+358,y+22));
   let detail='';
   if(!legacy&&!links.length)detail=action('source:'+s,x+119,y+56,248,50,'Assign '+name,
    line(x+124,y+77,x+136,y+77,M,2)+line(x+130,y+71,x+130,y+83,M,2)+left(x+146,y+77,'Assign target',17,550,M));
   else if(!legacy)detail=links.slice(0,3).map((q,j)=>{
    const yy=y+61+j*37,depth=display(q.amount),label=targetName(q);
    return action('inspectLink:'+currentRoutes.indexOf(q),x+118,yy-17,255,34,routeInfo(q),
     line(x+123,yy+17,x+365,yy+17,'#38444f')+
     fitLabel(x+123,yy,label,178,17,550,T)+end(x+366,yy,depth,17,570,A));
   }).join('')+(links.length>3?action('source:'+s,x+119,y+154,249,28,'More routes for '+name,
     left(x+123,y+168,'+'+(links.length-3)+' more',15,540,SKY)):'');
   return `<g opacity="${legacy?.57:1}">`+dial(id,x+54,y+74,45)+
    (legacy?'':valueBox(id,x+12,y+126,85,30,17))+head+detail+'</g>';
  });
}
function macros(){
 const legacy=patch.v.length===714;
 const count=currentRoutes.filter(q=>q.sources.some(k=>k>=26&&k<=29)).length;
 if(detailMode==='macro')return macroDesk(legacy,count);
 const summary=count?action('macroLinks',1342,606,167,37,'Show macro assignments',end(1484,624,count+(count===1?' route':' routes'),17,540,T)+chev(1499,624)):
  end(1503,624,'Drag to assign',16.5,540,S);
 return panel(1085,602,441,225)+title(1104,624,'Macros')+
 (legacy?btn(1278,609,224,31,'Legacy · Extend copy',false,'extend',16):summary)+
 idx(4,i=>{
  let x=1141+211*(i%2),y=675+89*Math.floor(i/2),links=currentRoutes.filter(q=>q.sources.includes(26+i));
  const label=sourceName(26+i),v=percent(val(714+i)),active=links.length&&!legacy;
  const detail=active?short(targetName(links[0]).replace('Reverb','Rev').replace('Depth · ','Amt '),links.length>1?10:14)+(links.length>1?' +'+(links.length-1):''):'';
  return `<g opacity="${legacy?.59:1}">`+dial(714+i,x,y,32)+
   (legacy?'':wrap(714+i,'value:'+(714+i),t(x,y+38,v,16.5,580,active?A:S)+hit(x-28,y+28,56,22)))+
   (legacy?left(x+49,y+6,label,18,555,S):action('source:'+(26+i),x+39,y-27,128,64,'Macro '+(i+1)+' · '+detail,
    grip(x+46,y-(active?4:-6),active?A:S)+left(x+60,y-(active?4:-6),label,18,580,active?T:S)+
    (active?left(x+46,y+21,detail,16,545,S):'')))+'</g>';
 });
}
function keyboard(){
 if(!ui.keys)return tag('keys','Show keyboard',r(5,840,1527,40,'@bar',2,RULE)+left(33,859,'Keyboard',17,600)+p('M1490 864l8 -8 8 8',T,2.6));
 const ww=1298/29;
 const note=i=>36+ui.oct*12+Math.floor(i/7)*12+[0,2,4,5,7,9,11][i%7];
 const key=(n,x,black)=>{
  const name=['C','C♯','D','D♯','E','F','F♯','G','G♯','A','A♯','B'][n%12]+(Math.floor(n/12)-1);
  // One stable button per MIDI note, including during polyphonic input.
  return `<g data-do="note:${n}" class="${black?'black':'white'}" role="button" aria-pressed="false" aria-label="${name} · MIDI ${n}" tabindex="${n===60+12*ui.oct?0:-1}">`+
   (black?
    r(x-1,859,31,79,'#10151b',3)+r(x,857,29,79,'#080f15',2,'#050a0d')+r(x+2,858,25,66,'@blackKey',1,'#323f4d',1)+line(x+4,923,x+25,923,'#40505f',1.4):
    r(x,858,ww-1.5,134,'@whiteKey',2,'#27292b',.65)+line(x+2,989,x+ww-4,989,'#8fa2b2',2.8)+
    (n%12===0?t(x+ww/2,976,name,15,600,'#354554'):''))+'</g>';
 };
 return panel(11,843,1515,165)+idx(2,i=>{const x=40+70*i;return tag('wheel:'+i,i?'Modulation':'Pitch bend',r(x-3,857,38,106,'#030507',5,'#4e5456')+r(x,860,32,99,'@blackKey',3)+idx(22,j=>line(x+3,865+j*4.2,x+29,865+j*4.2,'#303335',1.45))+r(x+3,951,26,4,M,1.5,'none',0,`id="wheelTick${i}"`)+t(x+16,980,i?'Mod':'Pitch',16,540,S))})+
 r(176,854,1305,143,'#030506',5)+idx(29,i=>key(note(i),179+i*ww,false))+
 idx(28,i=>[2,6].includes(i%7)?'':key(note(i)+1,179+(i+1)*ww-14.5,true))+
 action('keys',1480,845,45,158,'Hide keyboard',p('M1495 922l8 8 8 -8',T,2.7));
}

function iconArt(i,c){
 return p(navIcons[i],c,i===3?4:2.1)+(i===4?[[9,4],[19,12],[12,20]].map(([a,b])=>dot(a,b,2.7,'none',c,1.8)).join(''):'');
}
function nav(){
 const shortBar=detailMode==='edit';
 const starts=shortBar?[8,164,267,370,485,587,687,836]:[9,187,322,453,600,737,870,1080];
 const offsets=[65,40,40,46,43,33,55];
 const home=p('M1 3H11V21H1ZM16 3H27V10H16ZM16 15H27V21H16Z',ui.page===0?M:S,2);
 const navWidth=shortBar?1070:1527;
 return r(5,536,navWidth,55,'@bar')+line(5,536,navWidth+5,536,RULE)+line(5,591,navWidth+5,591,RULE)+idx(7,i=>{
  const active=ui.page===i,c=active?(i===2?A:M):'#acbbc5',x=starts[i],w=starts[i+1]-x;
  const ico=i?iconArt(i-1,c):home;
  return action('page:'+i,x,537,w,53,states[i],r(x,537,w,53,active?'#293e47':'transparent')+
   g(x+w/2-offsets[i],552,ico)+left(x+w/2-offsets[i]+41,563,states[i],19,610,active?c:T)+
   (active?line(x+1,589,x+w-1,589,c,3):''))+line(x+w,552,x+w,575,'#3b4955');
 })+(shortBar?
  action('arp',838,539,108,48,'Arpeggiator on / off',
   r(844,547,98,33,flag(650)?M:INK,2,flag(650)?M:RULE)+power(862,563,flag(650)?INK:S)+t(906,563,'ARP',17,620,flag(650)?INK:S))+
  menu(950,548,119,display(652),31,'pick:652'):
  action('arp',1100,542,89,42,'Arpeggiator on / off',
 r(1104,547,80,33,flag(650)?M:INK,2,flag(650)?M:RULE)+power(1123,563,flag(650)?INK:S)+t(1159,563,flag(650)?'On':'Off',17,620,flag(650)?INK:S))+
 action('page:4',1193,542,170,42,'Arpeggiator',left(1199,563,'Arpeggiator',18,540,T))+
 menu(1377,548,130,display(652),31,'pick:652'));
}
