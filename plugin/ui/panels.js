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
const pick=(k,x,y,w,h=31,s=17)=>wrap(k,'pick:'+P(k),menu(x,y,w,short(display(k),Math.floor((w-31)/(s*.54))),h,'',s));
const toggle=(k,x,y,w,name,h=30)=>wrap(k,'toggle:'+P(k),btn(x,y,w,h,name,flag(k)),name);
function dial(k,x,y,R){
 const id=P(k),links=currentRoutes.filter(q=>q.index===dest(k));
 let svg=knob(x,y,R,val(k));
 if(links.length){
  const pointAt=v=>[x+Math.cos((135+270*v)*Math.PI/180)*(R+4),y+Math.sin((135+270*v)*Math.PI/180)*(R+4)];
  let a=val(k),end=clamp(a+val(links[0].amount)*2-1);
  svg+=p(seq(26,i=>(i?'L':'M')+pointAt(a+(end-a)*i/25).join(' ')).join(''),A,2);
 }
 let marker=links.length?action('links:'+id,x+R-14,y-R-6,24,24,'Modulation routes',dot(x+R-2,y-R+6,5,A)):'';
 return wrap(k,'drag:'+id,svg)+marker;
}
function slider(k,x,y,w,wide=false,col=M,bip=false){
 const svg=bip?signed(x,y,w,val(k)*2-1,col):slide(x,y,w,val(k),wide,col);
 return wrap(k,'slide:'+P(k)+':'+x+':'+w+':'+Number(wide),svg+hit(x-4,y-14,w+8,28));
}
function header(){
 const icon=(x,d,cmd,label,active=true)=>action(cmd,x-21,10,42,42,label,g(x,31,p(d,active?T:'#758187',2.2)));
 const divider=x=>line(x,16,x,46,'#3b454a',1.2);
 const name=short(patch.name,27);
 const gear=p('M-3 -12H3L4 -9L6 -8L9 -9L12 -4L10 -2V2L12 4L9 9L6 8L4 9L3 12H-3L-4 9L-6 8L-9 9L-12 4L-10 2V-2L-12 -4L-9 -9L-6 -8L-4 -9Z',ui.learn?A:T,1.8)+dot(0,0,3.8,'none',ui.learn?A:T,1.8);
 return r(0,0,1536,64,'#14191c')+line(0,64,1536,64,'#343c40')+
 g(25,17,'<g transform="scale(.775)">'+logo+'</g>')+divider(261)+
 r(293,11,536,40,'#0c1114',4,'#3e494d',1.2)+
 action('pop:preset',293,10,54,42,'Library',g(321,31,p('M-11 8V-8H-4L0 -4H11V8Z',T,1.9)))+
 action('prev',349,10,42,42,'Previous preset',p('M373 24l-7 7 7 7',T,2.2))+
 action('next',786,10,42,42,'Next preset',p('M802 24l7 7 -7 7',T,2.2))+
 action('pop:preset',392,10,346,42,'Preset library',t(566,31,name,Math.min(22,513/Math.max(1,name.length)),600,isDirty()?A:T))+
 action('fav',739,10,46,42,'Favorite',g(762,31,p('M0 -11L3 -4 11 -3 5 2 7 10 0 6 -7 10 -5 2 -11 -3 -3 -4Z',isFavorite(patch.id)?A:S,1.9,isFavorite(patch.id)?A:'none')))+
 icon(870,'M-5 -9L-11 -3L-5 3M-10 -3H4A6 6 0 0 1 4 9H-2','undo','Undo',past.length)+
 icon(919,'M5 -9L11 -3L5 3M10 -3H-4A6 6 0 0 0 -4 9H2','redo','Redo',future.length)+divider(958)+
 action('pop:settings',975,10,42,42,'Settings',g(996,31,gear))+
 menu(1042,14,119,(choice(0)<4?'Mono ':'Poly ')+(choice(0)<4?choice(0)+1:choice(1)+1),35,'pop:voices',18)+divider(1188)+
 idx(2,i=>t(1215,24+i*15,i?'R':'L',14,600,S)+idx(12,j=>r(1232+j*11,19+i*15,9,10,'#254a44',1,'none',0,`id="led${i}-${j}"`)))+
 divider(1383)+action('pop:master',1389,12,78,40,'Master',t(1427,31,'Master',17,570))+dial(9,1494,32,25);
}
function mixer(){
 return panel(11,82,214,443)+title(29,106,'Mixer')+line(28,131,208,131)+idx(4,i=>{
  let x=45+i*50,y=433-val(21+i)*245,m=flag(438+i);
  return action('osc:'+(i+1),x-18,140,36,32,'OSC '+(i+1),t(x,156,i+1,19,620,ui.osc===i+1?M:T))+
  wrap(21+i,'fader:'+(21+i),line(x,188,x,433,'#090d11',9)+
   idx(11,j=>line(x-14,188+j*24.5,x-(j%5?11:8),188+j*24.5,'#71808a',1.25))+
   line(x,y,x,433,m?'#566260':M,3.4)+
   r(x-15,y-13,30,26,'#0a0e12',3)+r(x-13.5,y-11,27,22,'@cap',2,'#82909a')+
   line(x-11,y,x+11,y,m?S:'#d9fff6',2.4)+hit(x-20,175,40,274))+toggle(438+i,x-18,458,36,'M',33)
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
 return panel(236,82,394,443)+idx(4,i=>btn(251+i*92,93,86,30,'OSC '+(i+1),i===o,'osc:'+(i+1),16))+
 pick(O('type'),251,135,150)+action('pop:osc',411,135,50,30,'Oscillator settings',idx(3,i=>dot(427+i*9,150,2.2,S)))+wrap(O('wave'),'pick:'+P(O('wave')),menu(465,135,150,'WT · '+display(O('wave')),31,'',16))+
 wrap(O('phase'),'phase:'+P(O('phase')),graph(248,175,370,93)+`<g clip-path="url(#waveWindow)" pointer-events="none"><g id="oscMotion">
 <path id="oscFill" fill="url(#green)"/><path id="oscLine" fill="none" stroke="#52f5cf" stroke-width="2.6" stroke-linejoin="round"/>
 </g></g>`+p(`M${X} 176V263`,T,1.4,'none','stroke-dasharray="6 5"')+point(X,263,M,5.5))+
 ['Pitch','Fine','Phase'].map((v,i)=>t(309+124*i,284,v,18,570)).join('')+
 wrap(O('note'),'tune:'+P(O('note')),field(264,299,90,27,signedText(12*num(O('oct'))+num(O('note')))+' st'))+
 valueBox(O('fine'),388,299)+valueBox(O('phase'),512,299,90,27,17,ph<.03?'Auto':Math.round(phasePos(ph)*360)+'°')+
 idx(2,i=>{let k=O(i?'ctrlB':'ctrlA'),x=346+i*176;return t(x,346,i?'Ctrl B':'Ctrl A',19,605)+dial(k,x,403,44)+valueBox(k,x-45,447)})+
 left(269,498,'WT Mix',17,600)+slider(O('wtmix'),351,499,182)+valueBox(O('wtmix'),549,486,66);
}
function unison(){
 return panel(641,82,383,443)+title(660,106,'Unison')+btn(773,93,80,30,'OSC '+ui.osc,true,'pop:osc')+
 pick(O('ucnt'),661,136,166)+pick(O('uoct'),845,136,160)+
 `<g opacity="${choice(O('ucnt'))?1:.56}">`+t(729,189,'Detune',18,600)+dial(O('udet'),729,250,44)+valueBox(O('udet'),684,295)+
 left(828,189,'Density',18,600)+slider(O('uden'),829,213,172)+left(828,247,'Wide',18,600)+slider(O('uwid'),829,279,172,true)+'</g>'+
 ['ana','inv','key'].map((v,i)=>toggle(O(v),660+i*124,338,95,v.toUpperCase(),33)).join('')+
 line(660,389,1007,389)+title(660,408,'Mix')+line(831,417,831,501)+
 idx(2,i=>{let x=i?855:675,w=i?150:133;return t(x+w/2,433,i?'Filter Input':'Pan',18,565)+slider(O(i?'mixto':'pan'),x,463,w)+left(x,487,i?'F1':'L',16)+t(x+w,487,i?'F2':'R',16,500,T,'end')});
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
 return `<path id="response${i}" stroke="#44ebc5" fill="none" stroke-width="2.8" stroke-linejoin="round"/>`;
}
function filters(){
 return panel(1035,82,491,443)+title(1053,106,'Filters')+t(1505,107,'OUT · Spectrum',14,550,S,'end')+line(1053,125,1510,125)+idx(2,i=>{
 const y=125+i*150,gy=y+48,k=103+i*4,type=choice(k-2),cut=val(k),res=val(k+1),link=i&&flag(110);
 const eff=link?clamp(val(103)+cut*2-1):cut;
 const x=1063+326*cut,Y=gy+76-65*res;
 requestFilter(i,[val(k-2),val(k-1),eff,res]);
 const graphic=`<g pointer-events="none">
  <path id="spec${i}" transform="translate(1055 ${gy+84})" fill="url(#spectrumWash)" stroke="#4cf4ce" stroke-opacity=".74" stroke-width="1.25" stroke-linejoin="round"/>
  <g transform="translate(1054 ${gy})"><path id="responseFill${i}" fill="url(#green)"/><path id="response${i}" fill="none" stroke="#26f2c0" stroke-width="3.1" stroke-linejoin="round"/></g>
 </g>`;
 return btn(1053,y+10,52,30,'F'+(i+1),!!type,'pop:filter'+(i+1))+menu(1125,y+10,205,models[type]+(type?' · '+short(display(k-1),10):''),31,'pop:filter'+(i+1),16)+
 wrap(k,'xy:'+k+':'+(k+1)+':1063:'+(gy+11)+':326:65',graph(1051,gy,343,87)+graphic+
 (link?line(1063+326*eff,gy+2,1063+326*eff,gy+85,A,1.5)+left(1063,gy+15,'F2 '+percent(eff),14,600,A):'')+point(x,Y))+
 wrap(k+1,'res:'+(k+1)+':'+gy,r(1400,gy+4,11,79,'#101416',5.5,'#4e5e62')+
 line(1405.5,gy+11,1405.5,gy+76,'#768386',2)+line(1405.5,Y,1405.5,gy+76,A,3.4)+
 r(1397,Y-6,17,12,A,3.5,'#171c1d',1.8)+line(1401,Y,1410,Y,'#784010',1.65)+hit(1393,gy,25,87))+
 t(1464,y+19,link?'Offset':type===6?'Drive':'Cutoff',18,600)+dial(k,1464,y+74,40)+valueBox(k,1420,y+115,90,26,17,link?signedText(Math.round(200*cut-100))+'%':display(k));
 })+line(1053,274,1510,274)+line(1053,431,1510,431)+line(1193,448,1193,502)+line(1350,448,1350,502)+
 idx(2,i=>t(1112+153*i,452,i?'Balance':'Keytrack',17,600)+slider(112-i,1055+158*i,485,115))+toggle(109,1368,458,64,flag(109)?'PAR':'SER',33)+toggle(110,1443,458,65,'LINK',33);
}
function macros(){
 return panel(1085,602,441,225)+title(1104,624,'Macros')+
 (patch.v.length===714?btn(1278,611,224,28,'Legacy · Extend copy',false,'extend',15):'')+
 idx(4,i=>{let x=1153+214*(i%2),y=679+84*Math.floor(i/2),links=currentRoutes.filter(q=>q.sources.includes(26+i));
 return dial(714+i,x,y,36)+action('source:'+(26+i),x+41,y-30,111,59,'Macro '+(i+1),
 (patch.id===-2&&links.length?left(x+48,y,['Bright','Width','Motion','Space'][i],18,560):
 left(x+48,y-(links.length?9:0),'Macro '+(i+1)+(links.length?'':'  +'),18,560)+
 (links.length?left(x+48,y+13,short(tgt[links[0].index],12)+(links.length>1?' +':''),14,520,M):'')))});
}
function keyboard(){
 if(!ui.keys)return tag('keys','Show keyboard',r(11,841,1515,37,'@bar',8,'#535c61')+left(33,859,'Keyboard',17,600)+p('M1490 864l8 -8 8 8',T,2.6));
 const ww=1298/29;
 const note=i=>36+ui.oct*12+Math.floor(i/7)*12+[0,2,4,5,7,9,11][i%7];
 const key=(n,x,black)=>{let on=[...pressed.values()].includes(n);
 return tag('note:'+n,'MIDI '+n,black?
 r(x-1,859,31,79,'#131618',3)+r(x,857,29,79,on?'@activeKey':'@blackKey',3,'#000')+r(x+2,858,25,66,on?'@selected':'@blackKey',2,'#34393b',.7):
 r(x,858,ww-1.5,134,on?'@activeKey':'@whiteKey',3,'#27292b',.65)+
 (n%12===0?t(x+ww/2,976,'C'+(n/12-1),14,600,on?'#0a5144':'#626e74'):'') )};
 return panel(11,843,1515,165)+idx(2,i=>{const x=40+70*i;return tag('wheel:'+i,i?'Modulation':'Pitch bend',r(x-3,857,38,106,'#030507',5,'#4e5456')+r(x,860,32,99,'@blackKey',3)+idx(22,j=>line(x+3,865+j*4.2,x+29,865+j*4.2,'#303335',1.45))+r(x+3,951-90*(i?modulation:pitch),26,4,M,1.5)+t(x+16,980,i?'Mod':'Pitch',16,540,S))})+
 r(176,854,1305,143,'#030506',5)+idx(29,i=>key(note(i),179+i*ww,false))+
 idx(28,i=>[2,6].includes(i%7)?'':key(note(i)+1,179+(i+1)*ww-14.5,true))+
 action('keys',1480,845,45,158,'Hide keyboard',p('M1495 922l8 8 8 -8',T,2.7));
}

function iconArt(i,c){
 return p(navIcons[i],c,i===3?4:2.1)+(i===4?[[9,4],[19,12],[12,20]].map(([a,b])=>dot(a,b,2.7,'none',c,1.8)).join(''):'');
}
function nav(){
 const starts=[12,194,377,562,747,930,1130];
 return r(11,543,1515,41,'#151c21',4,'#323d45')+idx(6,i=>{
 const active=ui.page===i+1,c=active?(i===1?A:M):'#acbbc5',x=starts[i],w=starts[i+1]-x;
 return tag('page:'+(i+1),states[i+1],hit(x,539,w,49)+
 g(x+(i===5?34:45),552,iconArt(i,c))+left(x+(i===5?75:86),563,states[i+1],18,570,active?c:T)+
 (active?line(x+28,583,x+w-28,583,c,2.5):''))+line(x+w,552,x+w,575,'#34414a');
 })+action('arp',1185,542,50,42,'Arpeggiator on / off',power(1213,563,flag(650)?M:S))+
 action('page:4',1236,542,156,42,'Arpeggiator',left(1240,563,'Arpeggiator',17,540,flag(650)?M:T))+
 menu(1390,549,117,display(652),29,'pick:652');
}
