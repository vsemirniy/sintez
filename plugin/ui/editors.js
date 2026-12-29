'use strict';
// Expand the working range of the graphs in Editor view; keep labels,
// markers, grips and dial radii independent of graph height.
const editExtra=()=>detailMode==='edit'?230:0;
function readings(x,y,w,items,sz=17){
 y+=editExtra();
 const width=w/items.length;
 return items.map(([name,k,muted],i)=>{
  let cx=x+(i+.5)*width;
  return wrap(k,(choices(k)?'pick:':'value:')+P(k),
  t(cx,y,name,sz,500,muted?'#94a6b5':S)+t(cx,y+26,display(k),sz+1,muted?500:610,muted?'#9eb1c0':'#e1efff')+hit(x+i*width,y-10,width,49))+
  pin(k,cx+width/2-12,y+25)+
  (i?line(x+i*width,y-5,x+i*width,y+31,'#64696e'):'')
 }).join('');
}
function routing(isL){
 const col=isL?A:M,K=isL?L:E,linked=choice(K('target1'))||choice(K('target2'));
 return line(713,618,713,812+editExtra())+left(732,633,'Target',17,580)+t(909,633,'Amount',16,580,linked?col:S)+t(1011,633,'Velocity',16,580,linked?T:S)+
 idx(2,i=>{const y=655+76*i+(editExtra()?46+88*i:0),j=i+1,on=choice(K('target'+j))>0;
 return pick(K('target'+j),731,y,137,31,16)+`<g opacity="${on?1:.73}">`+valueBox(K('amt'+j),878,y,74,31,16)+valueBox(K('vel'+j),967,y,85,31,16)+slider(K('amt'+j),733,y+49,217,false,on?col:'#8396a6',true)+'</g>'});
}
const envNames=[['Attack','att'],['Decay','dec'],['Sustain','sus'],['Slope time','slt'],['Slope level','sll'],['Release','rel']];
const lfoNames=[['Rate','rate'],['Depth','amp'],['Phase','phase'],['Symmetry','sym'],['Morph','morph'],['Fade In','fadein']];
const lfoRate=()=>L(flag(L('sync'))?'time':'rate');
const pointHit=(cmd,x,y,label,color=M)=>action(cmd,x-12,y-12,24,24,label,point(x,y,color));
function envelope(mini){
 const x=mini?43:44,W=mini?462:634,y=660,Y=748+editExtra();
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
 return tag(mini?'page:1':'curves','Envelope graph',graph(30,651,mini?490:662,108+editExtra())+area(trace,x,end,756+editExtra())+
 p(`M${rx} 654V${756+editExtra()}`,S,1.2,'none','stroke-dasharray="4 5"')+point(x,Y)+point(rx,ly))+
 [1,2,3,5].map(i=>i===3&&!slope?'':pointHit('envPoint:'+i+':'+W,...nodes[i],['','Attack','Decay / Sustain','Slope','','Release'][i])).join('');
}
function lfoGraph(mini){
 const x=mini?563:30,w=mini?492:662,amp=val(L('amp')),sym=val(L('sym')),form=choice(L('form')),m=val(L('morph'));
 const fade=val(L('fadein')),phase=val(L('phase')),extra=editExtra(),fy=681+extra*.18;
 let peak=Infinity,atPeak=x+w/2;
 const trace=pathSamples(326,x+2,w-4,u=>{
  let z=(2*u)%1,split=clamp(sym,.01,.99);
  z=z<split?.5*z/split:.5+.5*(z-split)/(1-split);
  let tri=z<m?z/Math.max(.001,m):(1-z)/Math.max(.001,1-m);
  let q=form===0?Math.sin(2*Math.PI*z):form===1?2*tri-1:form===2?(z<m?1:-1):form<=4?Math.sin(Math.floor(z*8)*234.3):cycle(form-3,z);
  const y=705+extra/2-(46+extra/2)*amp*clamp(q,-1,1);
  // Put the grab point on the plotted data, including asymmetrical forms.
  const score=y+Math.abs(u-.625)*.025;
  if(u>.5&&u<.991&&score<peak){atPeak=x+2+(w-4)*u;peak=score}
  return y;
 });
 const bar=(n)=>x+12+(w-24)*n;
 return tag(mini?'page:2':'lfoAmp:'+P(L('amp')),'LFO graph',graph(x,651,w,108+extra)+area(trace,x+2,x+w-2,757+extra,true))+
 (mini?'':p(`M32 ${749+extra}L${bar(fade)} ${fy}H680`,'#edc79b',1.25,'none','stroke-dasharray="4 5" opacity=".66"')+
 action('axis:'+P(L('fadein'))+':42:638',bar(fade)-12,fy-12,24,24,'Fade time',r(bar(fade)-5.5,fy-5.5,11,11,INK,1,A,2))+
 action('axis:'+P(L('phase'))+':42:638',bar(phase)-12,645,24,22,'Phase',p(`M${bar(phase)-8} 652h16l-8 9Z`,INK,1,A))+
 action('axis:'+P(L('sym'))+':42:638',bar(sym)-12,738+extra,24,24,'Symmetry',p(`M${bar(sym)-9} ${759+extra}h18l-9 -10Z`,'none',0,A)))+
 (mini?pointHit('lfoAmp:'+P(L('amp')),atPeak,peak,'Depth',A):'');
}
const envTitle=()=>ui.env===1?'Amp Envelope':'Envelope '+ui.env;
const sectionTitle=(isL,x,y,w)=>action('source:'+((isL?8:4)+(isL?ui.lfo:ui.env)),x,y-18,w,36,'Drag to modulate',grip(x+3,y,isL?A:M)+title(x+21,y,isL?'LFO '+ui.lfo:envTitle()));
function overview(){
 return panel(11,602,524,225+editExtra())+sectionTitle(false,30,624,286)+selectN(340,611,'env',4,39,29,7)+
 envelope(true)+readings(26,777,494,envNames.filter((_,i)=>![3,4].includes(i)).map(([n,k])=>[n,E(k)]),18)+
 panel(545,602,529,225+editExtra())+sectionTitle(true,563,624,150)+selectN(748,611,'lfo',4,38,29,7)+
 pick(L('form'),927,611,128,30,17)+
 lfoGraph(true)+readings(563,777,492,[['Rate',lfoRate()],['Depth',L('amp')],['Phase',L('phase')]],18);
}
const editorPanel=()=>panel(11,602,1063,225+editExtra());
function envView(){
 return editorPanel()+sectionTitle(false,30,626,202)+selectN(244,612,'env')+btn(446,612,103,29,'Slope',ui.slope||val(E('slt'))>0,'slope')+menu(562,611,130,'Curve',31,'curves',16)+
 envelope(false)+readings(30,778,661,envNames.map(([n,k])=>[n,E(k),['slt','sll'].includes(k)&&!ui.slope&&val(E('slt'))<=.00001]))+routing(false);
}
function lfoView(){
 return editorPanel()+sectionTitle(true,30,626,104)+selectN(149,612,'lfo')+pick(L('form'),342,612,133,29)+toggle(L('sync'),491,612,88,'Sync',29)+toggle(L('mono'),590,612,101,'Mono',29)+
 lfoGraph(false)+readings(30,778,661,lfoNames.map(([n,k])=>[n,k==='rate'?lfoRate():L(k)]))+routing(true);
}
function stepView(){
 const extra=editExtra(),height=68+extra,bottom=755+extra;
 const j=ui.stepIndex,w=63.6,first=choice(Q('start')),last=choice(Q('stop')),sync=choice(Q('mode'));
 const pad=x=>String(x).padStart(2,'0');
 return editorPanel()+action('source:'+(22+ui.step),30,611,112,32,'Stepper',grip(33,626,M)+title(51,626,'Stepper'))+selectN(145,612,'step',2)+pick(Q('mode'),255,612,134,29)+
 (sync?pick(Q('time'),399,612,100,29):valueBox(Q('rate'),399,612,100,29))+
 toggle(Q('mono'),520,612,90,'Mono',29)+toggle(Q('rtrg'),619,612,104,'Retrig',29)+toggle(Q('loop'),732,612,90,'Loop',29)+left(845,627,'Range',16,560,S)+
 tag('range','Loop range',field(911,612,139,29,pad(first+1)+'  –  '+pad(last+1),16))+
 graph(30,653,1021,116+extra)+
 idx(4,i=>r(32+i*w*4,654,w*4,113+extra,i%2?'#172530':'#0d1922'))+
 line(32+first*w,654,32+(last+1)*w,654,M,2.4)+idx(16,i=>{
  const n=i+1,x=32+w*i,sel=j===n,Y=k=>bottom-height*val(Q(k+n)),a=Y('start'),b=Y('end'),cx=x+4+val(Q('crvX'+n))*(w-8),cy=Y('crvY'),col=sel?A:M;
  let d=flag(Q('hold'+n))?`M${x+4} ${a}H${x+w-4}V${b}`:`M${x+4} ${a}Q${cx} ${cy} ${x+w-4} ${b}`;
  return `<g opacity="${i<first||i>last?.47:1}">`+tag('stepIndex:'+n,'Step '+n,r(x,655,w,111+extra,sel?'#453426':'transparent')+line(x,654,x,767+extra,i%4?'#263845':'#628597',i%4?1:1.75)+t(x+w/2,670,n,16,600,sel?A:i%4?S:T)+p(d+`V${766+extra}H${x+4}Z`,'none',0,sel?'@amber':'@green')+p(d,col,3)+dot(x+4,a,4,col)+dot(x+w-4,b,4,col))+
 action('stepY:'+P(Q('start'+n))+':'+n+':'+bottom+':'+height,x,683,24,83+extra,'Start')+action('stepY:'+P(Q('end'+n))+':'+n+':'+bottom+':'+height,x+w-24,683,24,83+extra,'End')+
 (sel?pointHit('xy:'+P(Q('crvX'+n))+':'+P(Q('crvY'+n))+':'+(x+4)+':687:'+(w-8)+':'+height,cx,cy,'Curve',A):'')+'</g>'
 })+
 '<rect id="stepCursor" y="654" height="'+(111+extra)+'" width="3" fill="#8fcaff" pointer-events="none" visibility="hidden"><title>Tempo guide</title></rect>'+
 left(32,797+extra,'Step '+pad(j),18,650,A)+left(144,797+extra,'Start',16,550)+valueBox(Q('start'+j),193,783+extra,79,29,16)+left(293,797+extra,'End',16,550)+valueBox(Q('end'+j),335,783+extra,76,29,16)+left(433,797+extra,'Curve X / Y',16,550)+valueBox(Q('crvX'+j),537,783+extra,69,29,16)+valueBox(Q('crvY'+j),612,783+extra,69,29,16)+left(711,797+extra,'Repeat',16,550)+menu(780,783+extra,107,'×'+num(Q('repeat'+j)),29,'repeat:'+P(Q('repeat'+j)))+toggle(Q('hold'+j),917,783+extra,132,'Hold',29);
}
function arpView(){
 const extra=editExtra(),end=choice(657),right=132+57.6*(end+1);
 return editorPanel()+title(30,625,'Arpeggiator')+dot(184,626,5,flag(650)?M:INK,flag(650)?M:S,1.3)+pick(654,220,611,175)+pick(655,408,611,139)+btn(562,611,101,31,'Hold',ui.hold,'hold')+left(690,620,'Gate '+display(651),17,570)+slider(651,691,641,169)+left(883,620,'Swing '+display(653),17,570)+slider(653,884,641,162)+
 graph(28,660,1028,158+extra)+idx(4,i=>r(132+i*230.4,661,230.4,156+extra,i%2?'#172530':'#0d1922'))+
 action('pick:657',32,660,95,34,'Steps',left(41,677,'Steps',16,600,S))+left(41,715,'Pitch',17,580)+
 action('pick:656',32,735,97,54+extra,'Velocity mode',left(41,755,'Velocity',17,580)+chev(116,755,S)+left(41,778,display(656),13,500,M))+left(41,804+extra,'Tie',17,580)+
 idx(16,i=>{const x=132+i*57.6,h=num(658+i)*(53+extra)/127;
 return `<g opacity="${i>end?.42:1}">`+line(x,661,x,817+extra,i%4?'#263845':'#628597',i%4?1:1.75)+
 action('wrap:657',x,660,57.6,33,'Length '+(i+1),t(x+28.8,677,i+1,17,600,i===end?M:i%4?S:T))+
 wrap(690+i,'value:'+(690+i),hit(x,695,57,38)+t(x+28.8,715,signedText(num(690+i)),17,540))+
 wrap(658+i,'velocity:'+(658+i),hit(x,735,57,57+extra)+r(x+6,791+extra-h,45,h,'#305856',1)+(h?line(x+6,791+extra-h,x+51,791+extra-h,M,3):'')+
  (extra?t(x+28.8,clamp(778+extra-h,751,778+extra),num(658+i),16,570,h>extra+21?T:S):''))+
 wrap(674+i,'toggle:'+(674+i),hit(x+3,795+extra,52,24)+r(x+13,798+extra,32,14,flag(674+i)?'@selected':'@tile',3,'#697172',.8))+'</g>';
 })+'<rect id="arpCursor" y="690" height="3" width="50" fill="#8fcaff" pointer-events="none" visibility="hidden"><title>Tempo guide</title></rect>'+line(29,694,1055,694)+line(29,734,1055,734)+line(29,792+extra,1055,792+extra)+p(`M132 667V660H${right}V667`,M,2)+action('wrap:657',right-14,649,26,26,'Change length',p(`M${right-12} 660h12v11Z`,'none',0,M));
}
function slotStrip(linked){
 return title(30,627,'Matrix')+left(129,628,'Slot',17,550,S)+
 idx(15,i=>{
  const x=182+i*58.3,on=ui.slot===i+1,targets=linked.filter(q=>q.slot===i+1);
  const bg=on?'#2b4947':targets.length?'#203c40':'#15202a';
  return action('slot:'+(i+1),x,605,54,46,'Slot '+(i+1)+' · '+targets.length+' active',
   r(x,608,52,41,bg,1,on?M:'none')+t(x+26,targets.length?623:628,i+1,18,610,on?T:targets.length?M:S)+
   (targets.length?idx(4,j=>r(x+7+10*j,638,8,4,targets.some(q=>q.j===j+1)?M:'#475764',.6)):''));
 })+
 line(31,657,1051,657);
}
function expandedMatrix(linked){
 const current=linked.filter(q=>q.slot===ui.slot),src1=choice(B('Src1')),src2=choice(B('Src2'));
 const mode=src1&&src2?'Multiplied':src1||src2?'Direct':'No source';
 return left(33,689,'Sources',20,620)+end(320,689,mode,16,520,src1||src2?M:S)+
  line(344,677,344,1037)+
  idx(2,i=>{
   const k=B('Src'+(i+1)),v=choice(k),y=757+i*124;
   return left(36,y-20,'Source '+(i+1),17,560,S)+wrap(k,'pick:'+P(k),menu(35,y,284,sourceName(v),43,'',19));
  })+
  (src1&&src2?t(173,831,'×',22,610,M):'')+
  left(36,990,'Active targets',17,540,S)+end(317,990,current.length+' / 4',18,610,M)+
  idx(4,i=>r(36+i*72,1011,65,6,current.some(q=>q.j===i+1)?M:'#425566',1))+
  left(371,689,'Destination',19,610)+t(882,689,'Amount',18,550,S)+
  idx(4,i=>{
   const y=748+i*82,k=B('Trg'+(i+1)),a=B('Amt'+(i+1)),v=choice(k),active=current.some(q=>q.j===i+1);
   return line(368,y-41,1045,y-41)+t(386,y,i+1,18,580,active?M:S)+
    wrap(k,'pick:'+P(k),menu(415,y-20,285,v?targetName({index:v}):'Off',40,'',19))+
    `<g opacity="${active?1:.72}">`+slider(a,724,y,196,false,active?M:'#8396a6',true)+valueBox(a,942,y-19,97,38,19)+'</g>';
  });
}
function matrix(){
 const linked=currentRoutes.filter(q=>q.page===6);
 const top=editorPanel()+slotStrip(linked);
 if(editExtra())return top+expandedMatrix(linked);
 return top+left(32,678,'Sources',17,610,S)+
 idx(2,i=>{const k=B('Src'+(i+1)),v=choice(k),y=i?765:697;
  return wrap(k,'pick:'+P(k),menu(31,y,206,sourceName(v),36,'',17))})+
 p('M246 715H260V740M246 783H260V757M268 749H285M277 742L285 749L277 756',S,1.8)+
 (choice(B('Src1'))&&choice(B('Src2'))?p('M255 744l10 10M255 754l10 -10',M,2.1):dot(260,749,4,M))+
 idx(4,i=>{const x=296+i*191,k=B('Trg'+(i+1)),a=B('Amt'+(i+1)),v=choice(k),active=linked.some(q=>q.slot===ui.slot&&q.j===i+1);
 const name=mod.destinations[v]&&v?targetName({index:v}):display(k);
 return left(x,678,'Target '+(i+1),17,600,active?M:S)+
  wrap(k,'pick:'+P(k),menu(x,697,178,name,36,'',17))+
  slider(a,x+4,760,170,false,active?M:'#73889b',true)+wrap(a,'value:'+P(a),t(x+89,794,display(a),18,570,active?T:S)+hit(x,777,178,35))});
}

const fxPower=[706,707,708,11,null,709,710],wet=[248,256,266,null,null,278,287];
const fxSelect=[[['Mode',241],['Band',242],['HQ',249]],[['Stages',250],['Position',257]],[['Mode',259],['Delay',258]],[['Band','eq'],['Power',11]],[['Warm',711],['Soft',713]],[['Sync',272],['Ping Pong',271]],[['Mode',279],['Sync',280]]];
const fxDials=[[['Drive',243],['Bit',244],['S. Rate',245]],[['Freq',251],['Feedback',252],['Spread',253],['Rate',254],['Depth',255]],[['Feedback',260],['Rate',261],['Depth',262]],[],[],[['Feedback',274],['Rate',273],['Modulate',276],['Color',277]],[['Damp',283],['Color',286]]];
function expandedDials(items,start=40,end=1038,y=960){
 const dx=(end-start)/items.length;
 return items.map(([name,id],i)=>{
  const x=start+dx*(i+.5);
  return t(x,y-68,name,19,570)+dial(id,x,y,49)+valueBox(id,x-56,y+55,112,32,18);
 }).join('');
}
// Preserve the measured curve and each band's real coordinates. For
// crowded points, fan out secondary drag targets into free plot space.
// A callout is a relative pad, so grabbing it cannot move the EQ on click.
function eqHandles(X,Y,W,H,qCenter,spread){
 const large=W>500,size=large?30:26,step=size+9;
 const points=seq(3,i=>{
  const id=12+i*3;
  return {i,x:X+val(id)*W,y:Y+(1-val(id+2))*H,label:['Low','Mid','High'][i]+' EQ',
   op:['eqPoint',id,id+2,X,Y,W,H].join(':'),col:i===ui.eq?A:M};
 });
 const crowded=points.filter(a=>points.some(b=>a!==b&&Math.hypot(a.x-b.x,a.y-b.y)<step));
 let stems='',flags='';
 if(crowded.length){
  crowded.sort((a,b)=>a.x-b.x||a.i-b.i);
  const mid=(crowded.length-1)/2,margin=mid*step+size/2;
  const cx=clamp(crowded.reduce((n,a)=>n+a.x,0)/crowded.length,X+margin,X+W-margin);
  const clear=(x,y)=>!points.some(p=>Math.abs(p.x-x)<size/2+14&&Math.abs(p.y-y)<size/2+14)&&
   !(y>Y+H-(large?50:35)-size/2-2&&Math.abs(Math.abs(x-qCenter)-spread)<size/2+16);
  const rows=[Y+size/2-3,Y+H/2,Y+H-size/2+1];
  place:for(const dx of [0,-step,step,-step*2,step*2,-step*3,step*3,-step*4,step*4])for(const y of rows){
   if(cx+dx<X+margin||cx+dx>X+W-margin)continue;
   const centers=crowded.map((_,j)=>cx+dx+(j-mid)*step);
   if(!centers.every(x=>clear(x,y)))continue;
   crowded.forEach((pt,j)=>{
    const x=centers[j],on=pt.i===ui.eq;
    stems+=line(pt.x,pt.y,x,y,on?A:'#789b9f',1.25);
    flags+=action(pt.op+':1',x-size/2-2,y-size/2-2,size+4,size+4,pt.label+' · Drag frequency and gain',
     r(x-size/2,y-size/2,size,size,on?A:'#172c35',3,on?A:'#689b9e',1.3)+
     t(x,y+0.5,'LMH'[pt.i],large?19:17,610,on?INK:T));
   });
   break place;
  }
 }
 return '<g pointer-events="none">'+stems+'</g>'+
  points.filter(p=>p.i!==ui.eq).concat(points[ui.eq]).map(({i,x,y,op,label,col})=>
   (i===ui.eq?dot(x,y,large?10:8.1,'none',A,large?1.8:1.3):'')+pointHit(op,x,y,label,col)).join('')+
  '<g class="eqFlags">'+flags+'</g>';
}
function expandedEq(){
 const id=12+ui.eq*3,x0=289,span=728,y0=694,h=148;
 const f=x0+span*val(id),spread=26+(1-val(id+1))*115;
 return graph(270,679,765,179)+line(275,768,1030,768,'#567375')+
  `<g transform="translate(${x0} ${y0}) scale(${span/453} ${h/114}) translate(-270 -683)">`+
  fxPath(2,patch.v.slice(12,21))+'</g>'+
  [-1,1].map(side=>{
   const at=f+side*spread;if(at<x0||at>x0+span)return '';
   return action('bandQ:'+(id+1)+':'+side+':115',at-13,792,26,54,'EQ bandwidth',
    line(at,799,at,841,S,2)+p(`M${at-side*7} 811l${side*7} 7 ${-side*7} 7`,S,2));
  }).join('')+
  eqHandles(x0,y0,span,h,f,spread)+
  line(34,872,1048,872)+expandedDials([['Frequency',id],['Gain',id+2],['Q',id+1]]);
}
function expandedFX(k){
 const split=line(252,681,252,853),shelf=line(34,872,1048,872);
 const mix=['Dry / Wet',wet[k]];
 if(k===3)return split+expandedEq();
 if(k===4){
  return line(253,678,253,1036)+left(286,701,'X-Comp · 1 kHz',19,580)+
   graph(284,724,745,299)+line(308,1001,1006,748,'#45655d')+
   `<g transform="translate(308 748) scale(${698/424} ${253/113}) translate(-285 -680)">`+
   fxPath(3,[val(7)])+'</g>'+expandedDials([['X-Comp',7]],20,246,930);
 }
 if(k===1){
  const [freq,feedback,spread,rate,depth]=fxDials[k];
  return line(252,680,252,1035)+line(280,860,1040,860)+
   expandedDials([freq,rate,depth],265,1050,752)+expandedDials([feedback,spread,mix],265,1050,953);
 }
 let b=split+shelf;
 if(k===5){
  const sync=flag(272);
  b+=graph(268,681,777,172)+idx(2,j=>{
   const id=sync?269+j:267+j,step=sync?choice(id)/20:val(id),w=20+step*94,y=725+j*80,c=j?A:M;
   return left(291,y,j?'R':'L',18,610,c)+
    (sync?pick(id,317,y-18,134,36,18):valueBox(id,317,y-18,134,36,18))+
    idx(26,i=>{const h=59*Math.pow(val(274),i),x=475+i*w;return x>1021?'':r(x,y+30-h,6,h,c,1,'none',0,`opacity="${clamp((1028-x)/16)}"`)});
  })+line(282,765,1029,765);
 }else if(k===6){
  const sync=flag(280),k0=sync?282:281,x=285+225*(sync?choice(k0)/20:val(k0)),x2=558+467*val(285);
  b+=left(272,699,'Pre-delay',19,550)+
   (sync?pick(k0,391,681,141,36,18):valueBox(k0,391,681,141,36,18))+
   left(794,699,'Decay',19,550)+valueBox(285,902,681,141,36,18)+
   graph(269,730,776,122)+area(`M285 840H${x}V742Q${x+42} 817 ${x2} 840`,285,x2,850)+
   pointHit('axis:'+k0+':285:225',x,742,'Pre-delay')+pointHit('axis:285:558:467',x2,840,'Decay');
 }else{
  const low=k===2?265:247,high=low-1,a=286+735*val(low),c=286+735*val(high);
  b+=left(271,699,'Low Cut',18,550)+valueBox(low,384,681,120,36,18)+left(804,699,'High Cut',18,550)+valueBox(high,923,681,120,36,18)+
   graph(268,731,777,122)+p(pathSamples(256,286,735,u=>{
    const v=286+735*u;
    const pass=1/((1+Math.exp((a-v)/26))*(1+Math.exp((v-c)/26)));
    return 841-94*pass;
   }),M,2.8)+line(a,762,a,827,M,1.4)+line(c,762,c,827,A,1.4)+
   pointHit('axis:'+low+':286:735',a,751,'Low Cut')+pointHit('axis:'+high+':286:735',c,751+33*clamp(1-Math.abs(a-c)/28),'High Cut',A);
 }
 const width=({2:263,5:275,6:284})[k];
 if(width)b+=left(31,794,'Width',18,550,S)+valueBox(width,132,778,103,32,17)+slider(width,36,833,196,true);
 return b+expandedDials([...fxDials[k],mix]);
}
function fxView(){
 const k=ui.fx;
 const enabled=i=>i===4||flag(fxPower[i])===(i===3);
 let b=editorPanel();
 effects.forEach((name,i)=>{
  const x=28+147*i,sel=k===i;
  const on=enabled(i),hasMix=wet[i]!==null;
  const amount=hasMix?percent(val(wet[i])):i===4?'':on?'On':'Off';
  const dim=hasMix&&val(wet[i])===0;
  b+=r(x,606,139,49,sel?'#324655':INK,2)+
   (sel?line(i===4?x+2:x+36,654,x+137,654,M,2.8):'')+
   action('fx:'+i,i===4?x:x+36,606,i===4?139:103,49,name,
    t(x+(i===4?69.5:87),i===4?630:620,name,17.5,sel?630:550,sel?T:S)+
    (i===4?'':t(x+87,641,!on?'Bypass':hasMix?'Wet '+amount:amount,15.5,560,!on?'#9baabb':dim?S:M)))+
   (i===4?'':action('toggle:'+fxPower[i],x,606,36,49,'Power '+name,
    line(x+36,611,x+36,649,RULE)+power(x+18,630,on?M:'#889bad')));
 });
 b+=line(28,661,1056,661,'#394348');
 fxSelect[k].forEach(([name,id],i)=>{
  const y=k===3&&i?784:683+i*51;
  if(id==='eq'){
   b+=action('eq',30,669,208,32,'Select EQ band',left(31,y,'Band',16,540,S)+chev(224,y))+
    idx(3,j=>btn(30+71*j,706,66,34,['Low','Mid','High'][j],ui.eq===j,'eqBand:'+j,16));
   return;
  }
  b+=left(31,y,name,16,540,S);
  if(id===257)b+=wrap(id,'inactive:257',field(128,y-15,110,30,'Fixed',16));
  else if(toggled(keys[id]))b+=wrap(id,'toggle:'+id,toggleSwitch(197,y,flag(id))+hit(30,y-18,210,36));
  else b+=choices(id)?pick(id,128,y-15,110,30,16):valueBox(id,128,y-15,110,30,16);
 });
 if(editExtra())return b+expandedFX(k);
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
  eqHandles(270,683,453,114,mid,spread)+
  ['Frequency','Gain','Q'].map((l,i)=>left(763,690+i*47,l,17,570)+valueBox(first+[0,2,1][i],914,675+i*47,124,30)).join('');
 }
 if(k===4){
  return b+graph(266,671,467,137)+line(285,793,709,680,'#45655d')+
  fxPath(3,[val(7)])+left(280,689,'X-Comp · 1 kHz',16,600,S)+dial(7,874,736,48)+valueBox(7,941,721,87,29)+t(874,797,'X-Comp',17,600);
 }
 if(k===5){
  b+=graph(257,670,277,113)+idx(2,j=>{
   let id=flag(272)?269+j:267+j,step=flag(272)?choice(id)/20:val(id),w=14+step*45;
   return left(270,698+j*48,j?'R':'L',16,700,j?A:M)+(flag(272)?pick(id,291,684+j*48,91,28,15.5):valueBox(id,291,684+j*48,91,28,16))+
   idx(11,i=>{let h=35*Math.pow(val(274),i),x=390+i*w;return x>=529?'':r(x,715+j*48-h,5,h,j?A:M,1,'none',0,`opacity="${clamp((529-x)/12)}"`)})
  })+left(267,799,'Width',15)+slider(275,327,799,198,true);
 }else if(k===6){
  const sync=flag(280),k0=sync?282:281,x=270+89*(sync?choice(k0)/20:val(k0)),x2=397+185*val(285);
  b+=left(258,684,'Pre-delay',16.5,560)+
   (sync?pick(k0,345,670,91,28,16):valueBox(k0,345,670,91,28,16))+
   left(454,684,'Decay',16.5,560)+valueBox(285,519,670,83,28,16)+
   graph(257,705,345,77)+area(`M270 771H${x}V716Q${x+30} 756 ${x2} 771`,270,x2,779)+
   pointHit('axis:'+k0+':270:89',x,716,'Pre-delay')+pointHit('axis:285:397:185',x2,771,'Decay')+
   left(262,802,'Width',16)+slider(284,332,802,245,true);
 }else if(k!==1){
  const low=k===2?265:247,high=low-1,a=270+255*val(low),c=270+255*val(high);
  b+=graph(257,670,283,106)+p(pathSamples(126,266,264,u=>{
    const x=266+264*u;
    const pass=1/((1+Math.exp((a-x)/10))*(1+Math.exp((x-c)/10)));
    return 765-73*pass;
  }),M,2.6)+
  line(a,700,a,723,M,1)+line(c,700,c,723,A,1)+
  pointHit('axis:'+low+':270:255',a,692,'Low Cut')+pointHit('axis:'+high+':270:255',c,692+26*clamp(1-Math.abs(a-c)/25),'High Cut',A)+
  left(274,737,'Low Cut',16)+end(525,737,'High Cut',16,550,T)+
  valueBox(low,270,k===2?751:780,107,28,16)+valueBox(high,419,k===2?751:780,107,28,16)+
  (k===2?left(266,801,'Width',16)+slider(263,328,801,202,true):'');
 }
 const arr=fxDials[k],start=k===1?258:k===6?620:545,span=924-start;
 arr.forEach(([name,id],i)=>{
  const x=start+span*(i+.5)/arr.length;
  b+=t(x,687,name,16,560)+dial(id,x,742,33)+wrap(id,'value:'+id,t(x,797,display(id),16,540,S)+hit(x-36,781,72,32))
 });
 return b+line(928,674,928,807)+t(992,687,'Dry / Wet',17,560)+slider(wet[k],946,739,95,false,enabled(k)?M:S)+valueBox(wet[k],953,783,81,28,16);
}
function toggleSwitch(x,y,on){
 return r(x,y-11,40,22,INK,2,on?M:'#596a7d')+
  r(x+(on?21:3),y-8,16,16,on?M:'#b1c2d4',1)+line(x+(on?29:11),y-4,x+(on?29:11),y+4,'#172328',1.65);
}
function modalCard(label,w,h,body){
 const x=(1536-w)/2,y=(1024-h)/2;
 return g(x,y,r(0,0,w,h,FACE,3,'#62778b',1.25)+r(1,1,w-2,56,'@bar',2)+title(24,30,label)+
  action('close',w-54,9,42,42,'Close',g(w-33,30,p('M-7 -7L7 7M-7 7L7 -7',S,2.4)))+
  line(0,58,w,58,RULE)+body);
}
function settingsCard(){
 const heading=(x,y,n)=>left(x,y,n,16,610,SKY);
 const row=(x,y,label,cmd,text,on=false)=>{
  const toggle=typeof text==='boolean';
  const content=toggle?toggleSwitch(x+244,y,text):
    on?menu(x+143,y-15,141,text,30,'',16):btn(x+143,y-15,141,30,text,false,'',16);
  return action(cmd,x,y-19,284,38,label,left(x,y,label,17,520)+'<g data-anchor="1">'+content+'</g>');
 };
 const legacy=patch.v.length===714;
 return modalCard('Settings',676,468,
  heading(26,86,'INTERFACE')+heading(364,86,'MIDI & TUNING')+line(338,79,338,258,'#374148')+
  row(26,121,'Scale','zoom',ui.zoom?percent(ui.zoom):'Fit',true)+
  row(26,161,'Reduce motion','motion',!ui.motion)+
  row(26,201,'Keyboard','showKeys',ui.keys)+
  row(26,241,'Octave','oct',signedText(ui.oct),true)+
  row(364,121,'MIDI Learn','learn',ui.learn)+
  row(364,161,'CC mappings','midi',Object.keys(ui.cc).length+' assigned',true)+
  row(364,201,'Tuning','tuning','Pitch & fine',true)+
  row(364,241,'Panic','panic','All notes off')+
  line(25,279,651,279,'#374148')+heading(26,305,'PRESET')+
  t(650,305,legacy?'714 fields · Legacy':'725 fields',15,510,S,'end')+
  row(26,342,compare?'Compare · B':'Compare · A','ab',compare?'Switch to A':'Switch to B')+
  row(364,342,'Snapshot','copyAB',compare?'Copy B to A':'Copy A to B')+
  row(26,382,'Restore','restore','Loaded sound')+
  row(364,382,'Parameters','all','Browse all')+
  line(25,409,651,409,'#374148')+
  (legacy?btn(26,420,150,34,'Extend copy',false,'extend',16):fitLabel(26,437,patch.name,456,17,550,isDirty()?A:T))+
  btn(509,419,142,36,'Save copy',true,'save',17));
}
// Tool windows are attached to the module being edited. Only Settings
// blocks the instrument. All geometry is in the same design coordinates.
const popMetrics={
 settings:[676,468],voices:[638,350],osc:[322,318],master:[320,236],
 filter1:[320,236],filter2:[320,236]
};
function popup(){
 let pop=ui.pop;
 if(!pop||pop==='preset')return '';
 if(pop==='settings')return settingsCard();
 const [label,items]={
  voices:['Voice & tuning',[['Mode',0],['Polyphony',1],['Glide',5],['Glide Log',4],['Drift',6],['Velocity',8],['Bend Up',2],['Bend Down',3],['Transpose',718],['Fine',719],['Anti-click',722],['Tuning','tuning','Pitch & fine']]],
  master:['Master',[['Boost',712],['EQ','fx:3','Open EQ'],['Dynamics','fx:4','Open dynamics'],['Panic','panic','All notes off']]],
  osc:['Oscillator '+ui.osc,[['Type',O('type')],['Octave',O('oct')],['Note',O('note')],['Fine',O('fine')],['Phase',O('phase')],['Mode','auto',val(O('phase'))<.03?'Auto':'Fixed']]],
  filter1:['Filter 1',[['Model',101],['Mode',102],['Cutoff',103],['Resonance',104]]],
  filter2:['Filter 2',[['Model',105],['Mode',106],['Cutoff',107],['Resonance',108]]]
 }[pop];
 const [w,h]=popMetrics[pop],dual=pop==='voices';
 const bypass=pop.startsWith('filter')&&!choice(pop==='filter1'?101:105);
 return modalCard(label,w,h,(bypass?end(w-66,30,'Bypassed',16,545,S):'')+items.map(([name,k,txt],i)=>{
  const x=21+(dual?308*(i%2):0),y=86+(dual?45*Math.floor(i/2):41*i),fieldX=x+118;
  let control;
  if(txt)control=k==='tuning'?menu(fieldX,y-16,162,txt,32,k,16):btn(fieldX,y-16,162,32,txt,false,k,16);
  else if(choices(k))control=pick(k,fieldX,y-16,162,32,17);
  else if(toggled(keys[P(k)]))control=wrap(k,'toggle:'+P(k),toggleSwitch(x+240,y,flag(k))+hit(x,y-18,280,36));
  else control=valueBox(k,fieldX,y-16,162,32,17);
  const quiet=bypass&&i>0;
  if(quiet&&name==='Mode')control=wrap(k,'pick:'+P(k),menu(fieldX,y-16,162,'—',32,'',17),'Stored mode');
  return `<g opacity="${quiet?.75:1}">`+left(x,y,name,17,520)+control+'</g>';
 }).join(''));
}
