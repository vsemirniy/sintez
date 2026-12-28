'use strict';
function readings(x,y,w,items,sz=17){
 const width=w/items.length;
 return items.map(([name,k],i)=>{
  let cx=x+(i+.5)*width;
  return wrap(k,(choices(k)?'pick:':'value:')+P(k),
  t(cx,y,name,sz,500,'#d7dcdf')+t(cx,y+26,display(k),sz+1,610)+hit(x+i*width,y-10,width,49))+
  (i?line(x+i*width,y-5,x+i*width,y+31,'#64696e'):'')
 }).join('');
}
function routing(isL){
 const col=isL?A:M,K=isL?L:E;
 return line(713,618,713,812)+left(732,633,'Target',17,580)+t(915,633,'Amount',16,580)+t(1011,633,'Velocity',16,580)+
 idx(2,i=>{const y=655+76*i,j=i+1;
 return pick(K('target'+j),731,y,137,31,16)+valueBox(K('amt'+j),878,y,74,31,16)+valueBox(K('vel'+j),967,y,85,31,16)+slider(K('amt'+j),733,y+49,317,false,col,true)});
}
const envNames=[['Attack','att'],['Decay','dec'],['Sustain','sus'],['SLT','slt'],['SLL','sll'],['Release','rel']];
const lfoNames=[['Rate','rate'],['Depth','amp'],['Phase','phase'],['Symmetry','sym'],['Morph','morph'],['Fade In','fadein']];
const lfoRate=()=>L(flag(L('sync'))?'time':'rate');
const pointHit=(cmd,x,y,label,color=M)=>action(cmd,x-12,y-12,24,24,label,point(x,y,color));
function envelope(mini){
 const x=mini?43:44,W=mini?462:634,y=660,Y=748;
 const slope=ui.slope||val(E('slt'))>.00001;
 const width=k=>W*(.074+.129*Math.cbrt(val(E(k))));
 const ax=x+width('att'),dx=ax+width('dec'),sx=dx+(slope?width('slt'):0);
 const rx=sx+W*(slope?.197:.306),end=rx+width('rel');
 const sy=Y-(Y-y)*val(E('sus')),ly=slope?Y-(Y-y)*val(E('sll')):sy;
 const nodes=[[x,Y],[ax,y],[dx,sy],[sx,ly],[rx,ly],[end,Y]];
 let trace='M'+x+' '+Y;
 ['att','dec','slp',null,'rel'].forEach((key,i)=>{
  let [u,v]=nodes[i],[a,b]=nodes[i+1];
  if(!key){trace+='L'+a+' '+b;return}
  let c=val(E(key+'_crv'));
  trace+=`Q${(a+u)/2} ${b+(v-b)*c} ${a} ${b}`;
 });
 return tag(mini?'page:1':'curves','Envelope graph',graph(30,651,mini?490:662,108)+area(trace,x,end,756)+
 p(`M${rx} 654V756`,S,1.2,'none','stroke-dasharray="4 5"')+point(x,Y)+point(rx,ly))+
 [1,2,3,5].map(i=>i===3&&!slope?'':pointHit('envPoint:'+i+':'+W,...nodes[i],['','Attack','Decay / Sustain','Slope','','Release'][i])).join('');
}
function lfoGraph(mini){
 const x=mini?563:30,w=mini?492:662,amp=val(L('amp')),sym=val(L('sym')),form=choice(L('form')),m=val(L('morph'));
 const fade=val(L('fadein')),phase=val(L('phase')),fy=661;
 const trace=pathSamples(326,x+2,w-4,u=>{
  let z=(2*u)%1,split=clamp(sym,.01,.99);
  z=z<split?.5*z/split:.5+.5*(z-split)/(1-split);
  let tri=z<m?z/Math.max(.001,m):(1-z)/Math.max(.001,1-m);
  let q=form===0?Math.sin(2*Math.PI*z):form===1?2*tri-1:form===2?(z<m?1:-1):form<=4?Math.sin(Math.floor(z*8)*234.3):cycle(form-3,z);
  return 705-46*amp*clamp(q,-1,1);
 });
 const bar=(n)=>x+12+(w-24)*n;
 return tag(mini?'page:2':'lfoAmp:'+P(L('amp')),'LFO graph',graph(x,651,w,108)+area(trace,x+2,x+w-2,757,true))+
 (mini?'':p(`M32 752L${bar(fade)} 662H680`,A,1.2,'none','stroke-dasharray="4 5"')+
 pointHit('axis:'+P(L('fadein'))+':42:638',bar(fade),fy,'Fade time',A)+
 action('axis:'+P(L('phase'))+':42:638',bar(phase)-12,644,24,24,'Phase',p(`M${bar(phase)-9} 652h18l-9 10Z`,'none',0,A))+
 action('axis:'+P(L('sym'))+':42:638',bar(sym)-12,739,24,24,'Symmetry',p(`M${bar(sym)-9} 759h18l-9 -10Z`,'none',0,A)))+
 pointHit('lfoAmp:'+P(L('amp')),x+w/2,705,'Depth',A);
}
const envTitle=()=>ui.env===1?'Amp Envelope':'Envelope '+ui.env;
const sectionTitle=(isL,x,y,w)=>action('source:'+((isL?8:4)+(isL?ui.lfo:ui.env)),x,y-18,w,36,'Drag to modulate',title(x,y,isL?'LFO '+ui.lfo:envTitle()));
function overview(){
 return panel(11,602,524,225)+sectionTitle(false,30,624,286)+selectN(340,611,'env',4,39,29,7)+
 envelope(true)+readings(26,777,494,envNames.filter((_,i)=>![3,4].includes(i)).map(([n,k])=>[n,E(k)]),18)+
 panel(545,602,529,225)+dot(609,625,10,'#101416','#5e6263')+dot(609,625,6.5,A)+sectionTitle(true,630,624,100)+selectN(748,611,'lfo',4,38,29,7)+
 (flag(L('sync'))?pick(lfoRate(),947,611,106,30):valueBox(lfoRate(),947,611,106,30))+
 lfoGraph(true)+readings(563,777,492,[['Rate',lfoRate()],['Depth',L('amp')],['Phase',L('phase')]],18);
}
const editorPanel=()=>panel(11,602,1063,225);
function envView(){
 return editorPanel()+sectionTitle(false,30,626,202)+selectN(244,612,'env')+btn(446,612,103,29,'Slope',ui.slope||val(E('slt'))>0,'slope')+menu(562,611,130,'Curve',31,'curves',16)+
 envelope(false)+readings(30,778,661,envNames.map(([n,k])=>[n,E(k)]))+routing(false);
}
function lfoView(){
 return editorPanel()+dot(40,627,6,A)+sectionTitle(true,57,626,86)+selectN(149,612,'lfo')+pick(L('form'),342,612,133,29)+toggle(L('sync'),491,612,88,'Sync',29)+toggle(L('mono'),590,612,101,'Mono',29)+
 lfoGraph(false)+readings(30,778,661,lfoNames.map(([n,k])=>[n,k==='rate'?lfoRate():L(k)]))+routing(true);
}
function stepView(){
 const j=ui.stepIndex,w=63.6,first=choice(Q('start')),last=choice(Q('stop')),sync=choice(Q('mode'));
 const pad=x=>String(x).padStart(2,'0');
 return editorPanel()+action('source:'+(22+ui.step),30,611,112,32,'Stepper',title(30,626,'Stepper'))+selectN(145,612,'step',2)+pick(Q('mode'),255,612,134,29)+
 (sync?pick(Q('time'),399,612,100,29):valueBox(Q('rate'),399,612,100,29))+
 toggle(Q('mono'),520,612,90,'Mono',29)+toggle(Q('rtrg'),619,612,104,'Retrig',29)+toggle(Q('loop'),732,612,90,'Loop',29)+left(845,627,'Range',16,560,S)+
 tag('range','Loop range',field(911,612,139,29,pad(first+1)+'  –  '+pad(last+1),16))+
 graph(30,653,1021,116)+idx(16,i=>{
  const n=i+1,x=32+w*i,sel=j===n,Y=k=>755-68*val(Q(k+n)),a=Y('start'),b=Y('end'),cx=x+4+val(Q('crvX'+n))*(w-8),cy=Y('crvY'),col=sel?A:M;
  let d=flag(Q('hold'+n))?`M${x+4} ${a}H${x+w-4}V${b}`:`M${x+4} ${a}Q${cx} ${cy} ${x+w-4} ${b}`;
  return `<g opacity="${i<first||i>last?.36:1}">`+tag('stepIndex:'+n,'Step '+n,r(x,655,w,111,sel?'#453426':'transparent')+line(x,654,x,767,i%4?'#233638':'#47756a')+t(x+w/2,669,n,15,600,sel?A:T)+p(d+`V766H${x+4}Z`,'none',0,sel?'@amber':'@green')+p(d,col,3)+dot(x+4,a,4,col)+dot(x+w-4,b,4,col))+
 action('stepY:'+P(Q('start'+n))+':'+n,x,683,24,83,'Start')+action('stepY:'+P(Q('end'+n))+':'+n,x+w-24,683,24,83,'End')+
 (sel?pointHit('xy:'+P(Q('crvX'+n))+':'+P(Q('crvY'+n))+':'+(x+4)+':687:'+(w-8)+':68',cx,cy,'Curve',A):'')+'</g>'
 })+
 '<rect id="stepCursor" y="654" height="111" width="3" fill="#ffac48" pointer-events="none" visibility="hidden"><title>Tempo guide</title></rect>'+
 left(32,797,'Step '+pad(j),18,650,A)+left(144,797,'Start',16,550)+valueBox(Q('start'+j),193,783,79,29,16)+left(293,797,'End',16,550)+valueBox(Q('end'+j),335,783,76,29,16)+left(433,797,'Curve X / Y',16,550)+valueBox(Q('crvX'+j),537,783,69,29,16)+valueBox(Q('crvY'+j),612,783,69,29,16)+left(711,797,'Repeat',16,550)+menu(780,783,107,'×'+num(Q('repeat'+j)),29,'repeat:'+P(Q('repeat'+j)))+toggle(Q('hold'+j),917,783,132,'Hold',29);
}
function arpView(){
 const end=choice(657),right=132+57.6*(end+1);
 return editorPanel()+title(30,625,'Arpeggiator')+pick(654,220,611,175)+pick(655,408,611,139)+btn(562,611,101,31,'Hold',ui.hold,'hold')+left(690,620,'Gate '+display(651),17,570)+slider(651,691,641,169)+left(883,620,'Swing '+display(653),17,570)+slider(653,884,641,162)+
 graph(28,660,1028,158)+action('pick:657',32,660,95,34,'Steps',left(41,677,'Steps',16,600,S))+left(41,715,'Pitch',17,580)+
 action('pick:656',32,735,97,54,'Velocity mode',left(41,755,'Velocity',17,580)+chev(116,755,S)+left(41,778,display(656),13,500,M))+left(41,804,'Tie',17,580)+
 idx(16,i=>{const x=132+i*57.6,h=num(658+i)*.415;
 return `<g opacity="${i>end?.35:1}">`+line(x,661,x,817,i%4?'#283539':'#518c7b')+
 action('wrap:657',x,660,57.6,33,'Length '+(i+1),t(x+28.8,677,i+1,17,600,i===end?A:T))+
 wrap(690+i,'value:'+(690+i),hit(x,695,57,38)+t(x+28.8,715,signedText(num(690+i)),17,540))+
 wrap(658+i,'velocity:'+(658+i),hit(x,735,57,57)+r(x+8,791-h,42,h,'@selected',2))+
 wrap(674+i,'toggle:'+(674+i),hit(x+3,795,52,24)+r(x+13,798,32,14,flag(674+i)?'@selected':'@tile',3,'#697172',.8))+'</g>';
 })+'<rect id="arpCursor" y="690" height="3" width="50" fill="#ffac48" pointer-events="none" visibility="hidden"><title>Tempo guide</title></rect>'+line(29,694,1055,694)+line(29,734,1055,734)+line(29,792,1055,792)+p(`M132 667V660H${right}V667`,M,2)+action('wrap:657',right-14,649,26,26,'Change length',p(`M${right-12} 660h12v11Z`,'none',0,M));
}
function matrix(){
 const slots=new Set(currentRoutes.filter(q=>q.page===6).map(q=>q.slot));
 return editorPanel()+title(30,627,'Matrix')+left(146,628,'Slot',17,550,S)+selectN(197,612,'slot',15,47,30,7)+
 idx(15,i=>slots.has(i+1)?r(216+i*54,648,10,3,M,1):'')+line(31,657,1051,657)+
 left(32,677,'Sources',16,630,S)+pick(B('Src1'),31,697,206,36)+pick(B('Src2'),31,767,206,36)+
 p('M246 715H260V784H246M260 748H285M277 740L285 748L277 756',M,2)+
 idx(4,i=>{const x=296+i*191,k=B('Trg'+(i+1)),a=B('Amt'+(i+1)),active=choice(k)>0;
 return left(x,677,'Target '+(i+1),16,600,active?M:S)+pick(k,x,697,178,36)+slider(a,x+4,760,170,false,M,true)+wrap(a,'value:'+P(a),t(x+89,794,display(a),18,570,active?T:S)+hit(x,777,178,35))});
}

const fxPower=[706,707,708,11,null,709,710],wet=[248,256,266,null,null,278,287];
const fxSelect=[[['Mode',241],['Band',242],['HQ',249]],[['Stages',250],['Position',257]],[['Mode',259],['Delay',258]],[['Band','eq'],['Power',11]],[['Warm',711],['Soft',713]],[['Sync',272],['Ping Pong',271]],[['Mode',279],['Sync',280]]];
const fxDials=[[['Drive',243],['Bit',244],['S. Rate',245]],[['Freq',251],['Feedback',252],['Spread',253],['Rate',254],['Depth',255]],[['Feedback',260],['Rate',261],['Depth',262]],[],[],[['Feedback',274],['Rate',273],['Modulate',276],['Color',277]],[['Damp',283],['Color',286]]];
function fxView(){
 const k=ui.fx;
 const enabled=i=>i===4||flag(fxPower[i])===(i===3);
 let b=editorPanel();
 effects.forEach((name,i)=>{
  const x=28+147*i,sel=k===i;
  b+=r(x,613,139,34,sel?'#153d35':'#232b2e',3,sel?'#209d83':'#3d474c')+action('fx:'+i,x+31,613,108,34,name,t(x+83,630,name,16,600,sel?M:T))+
  (i===4?dot(x+17,630,3,S):action('toggle:'+fxPower[i],x,613,31,34,'Power '+name,power(x+17,630,enabled(i)?M:'#828d90')));
 });
 b+=line(28,658,1056,658,'#394348');
 fxSelect[k].forEach(([name,id],i)=>{
  const y=683+i*51;
  b+=left(31,y,name,16,540,S);
  if(id==='eq')b+=menu(128,y-15,110,['Low','Mid','High'][ui.eq],30,'eq',16);
  else if(id===257)b+=wrap(id,'inactive:257',field(128,y-15,110,30,'Fixed',16));
  else if(toggled(keys[id]))b+=wrap(id,'toggle:'+id,toggleSwitch(197,y,flag(id))+hit(30,y-18,210,36));
  else b+=choices(id)?pick(id,128,y-15,110,30,16):valueBox(id,128,y-15,110,30,16);
 });
 if(k===3){
  const first=12+ui.eq*3;
  const mid=270+val(first)*453,spread=18+(1-val(first+1))*75;
  return b+graph(258,671,477,137)+line(260,739,734,739,'#567375')+
  fxPath(2,patch.v.slice(12,21))+
  [-1,1].map(side=>{
   const at=mid+side*spread;
   if(at<269||at>722)return '';
   return action('bandQ:'+(first+1)+':'+side,at-12,762,24,44,'EQ bandwidth',
    line(at,768,at,795,S,1.7)+p(`M${at-side*5} 778l${side*5} 4 ${-side*5} 4`,S,1.8));
  }).join('')+
  idx(3,i=>{let id=12+i*3;return pointHit('eqPoint:'+id+':'+(id+2)+':270:683:453:114',270+val(id)*453,797-val(id+2)*114,'EQ '+(i+1),i===ui.eq?A:M)})+
  ['Frequency','Gain','Q'].map((l,i)=>left(763,690+i*47,l,17,570)+valueBox(first+[0,2,1][i],914,675+i*47,124,30)).join('');
 }
 if(k===4){
  return b+graph(266,671,467,137)+line(285,793,709,680,'#45655d')+
  fxPath(3,[val(7)])+left(280,689,'X-Comp · 1 kHz',16,600,S)+dial(7,874,736,48)+valueBox(7,941,721,87,29)+t(874,797,'X-Comp',17,600);
 }
 if(k===5){
  b+=graph(257,670,277,113)+idx(2,j=>{
   let id=flag(272)?269+j:267+j,step=flag(272)?choice(id)/20:val(id),w=14+step*45;
   return left(270,698+j*48,j?'R':'L',16,700,j?A:M)+(flag(272)?pick(id,294,684+j*48,80,27,14):valueBox(id,294,684+j*48,80,27,15))+
   idx(11,i=>{let h=35*Math.pow(val(274),i),x=381+i*w;return x>=529?'':r(x,715+j*48-h,5,h,j?A:M,1,'none',0,`opacity="${clamp((529-x)/12)}"`)})
  })+left(267,799,'Width',15)+slider(275,327,799,198,true);
 }else if(k===6){
  const sync=flag(280),k0=sync?282:281,x=270+89*(sync?choice(k0)/20:val(k0)),x2=397+185*val(285);
  b+=graph(257,670,345,112)+area(`M270 771H${x}V682Q${x+30} 750 ${x2} 771`,270,x2,779)+
  pointHit('axis:'+k0+':270:89',x,682,'Pre-delay')+pointHit('axis:285:397:185',x2,771,'Decay')+
  (sync?pick(k0,369,678,96,28,15):valueBox(k0,369,678,96,28,15))+valueBox(285,494,721,86,28,15)+left(273,799,'Width',15)+slider(284,333,799,251,true);
 }else if(k!==1){
  const low=k===2?265:247,high=low-1,a=270+255*val(low),c=270+255*val(high);
  b+=graph(257,670,283,106)+p(pathSamples(126,266,264,u=>{
    const x=266+264*u;
    const pass=1/((1+Math.exp((a-x)/10))*(1+Math.exp((x-c)/10)));
    return 765-73*pass;
  }),M,2.6)+
  line(a,700,a,723,M,1)+line(c,700,c,723,A,1)+
  pointHit('axis:'+low+':270:255',a,692,'Low Cut')+pointHit('axis:'+high+':270:255',c,692+26*clamp(1-Math.abs(a-c)/25),'High Cut',A)+
  left(278,735,'Low Cut',15)+left(453,735,'High Cut',15)+(k===2?left(266,798,'Width',16)+slider(263,328,798,202,true):valueBox(low,272,783,108,29)+valueBox(high,417,783,108,29));
 }
 const arr=fxDials[k],start=k===1?258:k===6?620:545,span=924-start;
 arr.forEach(([name,id],i)=>{
  const x=start+span*(i+.5)/arr.length;
  b+=t(x,687,name,16,560)+dial(id,x,742,33)+wrap(id,'value:'+id,t(x,797,display(id),16,540,S)+hit(x-36,781,72,32))
 });
 return b+line(928,674,928,807)+t(992,687,'Dry / Wet',17,560)+slider(wet[k],946,739,95,false,enabled(k)?M:S)+valueBox(wet[k],953,783,81,28,16);
}
function toggleSwitch(x,y,on){
 return r(x,y-11,40,22,on?'#153731':'#10161b',4,on?'#348676':'#445059')+
  r(x+(on?21:3),y-8,16,16,on?M:'#8698a4',2)+line(x+(on?29:11),y-4,x+(on?29:11),y+4,'#172328',1.65);
}
function modalCard(label,w,h,body){
 const x=(1536-w)/2,y=(1024-h)/2;
 return g(x,y,r(0,0,w,h,'#1b2228',6,'#485359',1.25)+title(24,30,label)+
  action('close',w-54,9,42,42,'Close',g(w-33,30,p('M-7 -7L7 7M-7 7L7 -7',S,2.4)))+
  line(0,58,w,58,'#354046')+body);
}
function settingsCard(){
 const heading=(x,y,n)=>left(x,y,n,15,610,'#94a6ae');
 const row=(x,y,label,cmd,text,on=false)=>{
  const toggle=typeof text==='boolean';
  const content=toggle?toggleSwitch(x+244,y,text):
    on?menu(x+143,y-15,141,text,30,'',16):btn(x+143,y-15,141,30,text,false,'',16);
  return action(cmd,x,y-19,284,38,label,left(x,y,label,17,520)+content);
 };
 const legacy=patch.v.length===714;
 return modalCard('Settings',676,468,
  heading(26,86,'INTERFACE')+heading(364,86,'MIDI & TUNING')+line(338,79,338,258,'#374148')+
  row(26,121,'Scale','zoom',ui.zoom?percent(ui.zoom):'Fit',true)+
  row(26,161,'Reduce motion','motion',!ui.motion)+
  row(26,201,'Keyboard','showKeys',ui.keys)+
  row(26,241,'Octave','oct',signedText(ui.oct),true)+
  row(364,121,'MIDI Learn','learn',ui.learn)+
  row(364,161,'MIDI inputs','midi',midiCount+' connected',true)+
  row(364,201,'Tuning','tuning','Pitch & fine',true)+
  row(364,241,'Panic','panic','All notes off')+
  line(25,279,651,279,'#374148')+heading(26,305,'PRESET')+
  t(650,305,legacy?'714 fields · Legacy':'725 fields',15,510,S,'end')+
  row(26,342,'Compare','ab',compare?'B → A':'A → B')+
  row(364,342,'Snapshot','copyAB',compare?'Copy to A':'Copy to B')+
  row(26,382,'Restore','restore','Loaded sound')+
  row(364,382,'Parameters','all','Browse all')+
  line(25,409,651,409,'#374148')+
  (legacy?btn(26,420,150,34,'Extend copy',false,'extend',16):left(26,437,short(patch.name,34),17,550,isDirty()?A:T))+
  btn(509,419,142,36,'Save copy',true,'save',17));
}
function popup(){
 let pop=ui.pop;
 if(!pop||pop==='preset')return '';
 if(pop==='settings')return settingsCard();
 const [label,items]={
  voices:['Voices',[['Mode',0],['Polyphony',1],['Glide',5],['Glide Log',4],['Drift',6],['Velocity',8],['Bend Up',2],['Bend Down',3],['Transpose',718],['Fine',719],['Anti-click',722],['Tuning','tuning','Equal / A4']]],
  master:['Master',[['Boost',712],['EQ','fx:3','Open'],['Dynamics','fx:4','Open'],['Panic','panic','All notes off']]],
  osc:['OSC '+ui.osc,[['Octave',O('oct')],['Note',O('note')],['Fine',O('fine')],['Phase',O('phase')],['Type',O('type')],['Mode','auto',val(O('phase'))<.03?'Auto':'Fixed']]],
  filter1:['Filter 1',[['Model',101],['Mode',102],['Cutoff',103],['Resonance',104]]],
  filter2:['Filter 2',[['Model',105],['Mode',106],['Cutoff',107],['Resonance',108]]]
 }[pop];
 const h=80+Math.ceil(items.length/2)*45;
 return modalCard(label,638,h,items.map(([name,k,txt],i)=>{
  const x=24+308*(i%2),y=91+45*Math.floor(i/2),fieldX=x+116;
  let control;
  if(txt)control=k==='tuning'?menu(fieldX,y-15,166,txt,30,k,16):btn(fieldX,y-15,166,30,txt,false,k,16);
  else if(choices(k))control=pick(k,fieldX,y-15,166,30,16);
  else if(toggled(keys[P(k)]))control=wrap(k,'toggle:'+P(k),toggleSwitch(x+242,y,flag(k))+hit(x,y-18,282,36));
  else control=valueBox(k,fieldX,y-15,166,30,16);
  return left(x,y,name,17,520)+control;
 }).join(''));
}
