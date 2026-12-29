// SINTEZ instrument surfaces. Shared by the native editor and plug-in webviews.
// Graphite faceplate. Colours have a role: signal, modulation, metering.
const M='#65e8c5', A='#ffb96d', T='#eef3f8', S='#b3c2d0', D='#0b1720';
const SKY='#8fcaff', INK='#0d151c', RULE='#404d59', FACE='#222b34';
const states=['Overview','ENV','LFO','STEP','ARP','FX','MATRIX'];
const effects=['Shaper','Phaser','Chorus','EQ','Dynamics','Delay','Reverb'];
const idx=(n,fn)=>Array.from({length:n},(_,i)=>fn(i)).join('');
const g=(x,y,b,more='')=>`<g transform="translate(${x} ${y})" ${more}>${b}</g>`;
// Each group is one Tab stop. Arrows select a member without editing
// the underlying sound. The individual drag handles duplicate readouts.
const groupsOfControls={stepIndex:[1,16],slot:[1,15],lfo:[1,4],env:[1,4],step:[1,2],osc:[1,4],eqBand:[0,2]};
const graphHandles=new Set(['wrap','stepY','envPoint','eqPoint','bandQ','axis','lfoAmp','xy','phase']);
let arpColumn=0;
function arpRow(op,id){
 if(op==='value'&&id>=690&&id<=705)return 690;
 if(op==='velocity'&&id>=658&&id<=673)return 658;
 if(op==='toggle'&&id>=674&&id<=689)return 674;
 return null;
}
function tag(action,label,b){
 if(!action)return b;
 const [op,n]=action.split(':'),id=Number(n),row=arpRow(op,id);
 const selected=groupsOfControls[op]?id===ui[op==='eqBand'?'eq':op]:row!==null?id-row===arpColumn:null;
 const tab=graphHandles.has(op)||selected===false?-1:0;
 const name=row!==null?['Pitch','Velocity','Tie'][[690,658,674].indexOf(row)]+' '+(id-row+1)+' · '+label:label;
 const state=selected===null||row!==null?'':` aria-pressed="${selected}"`;
 return `<g role="button" aria-label="${esc(name)}" tabindex="${tab}"${state} data-do="${action}">${b}</g>`;
}
const paint=c=>c.startsWith('@')?'url(#'+c.slice(1)+')':c;
const r=(x,y,w,h,fill,rad=0,s='none',sw=1,attr='')=>`<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${rad}" fill="${paint(fill)}" stroke="${s}" stroke-width="${sw}" ${attr}/>`;
const p=(d,c=T,w=2,f='none',more='')=>`<path d="${d}" fill="${paint(f)}" stroke="${c}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round" ${more}/>`;
const dot=(x,y,rad,c,s='none',w=1)=>`<circle cx="${x}" cy="${y}" r="${rad}" fill="${paint(c)}" stroke="${s}" stroke-width="${w}"/>`;
const line=(x,y,X,Y,c=RULE,w=1)=>p(`M${x} ${y}L${X} ${Y}`,c,w);
const t=(x,y,str,size=18,weight=500,color=T,anchor='middle')=>`<text x="${x}" y="${y+size*.34}" font-size="${size}" text-anchor="${anchor}" font-weight="${weight>609?570:weight>565?493:weight>=525?465:430}" fill="${color}">${esc(str)}</text>`;
const left=(x,y,str,sz=18,b=500,color=T)=>t(x,y,str,sz,b,color,'start');
const title=(x,y,str)=>left(x,y,str,21,630);
const end=(x,y,str,sz=17,b=535,color=S)=>t(x,y,str,sz,b,color,'end');
// A bevel cut is shared by the selected oscillator and its mixer channel.
const cutMark=(x,y,w,h,c)=>p(`M${x} ${y}h${w}v${h-7}l-7 7h${7-w}Z`,'none',0,c);
const grad=(id,list,dir='x2="0" y2="1"')=>`<linearGradient id="${id}" ${dir}>${list.map((c,i)=>`<stop offset="${i/(list.length-1)}" stop-color="${c.split(' ')[0]}" stop-opacity="${c.split(' ')[1]||1}"/>`).join('')}</linearGradient>`;
const defs=`<defs>
<style>text{font-family:Saira,-apple-system, BlinkMacSystemFont, "Segoe UI", Arial, sans-serif;font-variant-numeric:tabular-nums;pointer-events:none} [data-do]{cursor:pointer;outline:none} [data-do]:hover,[data-do]:focus-visible{filter:brightness(1.19)} [data-do]:focus-visible{outline:2px solid #ffc367;outline-offset:1px}[data-param].route-focus > [data-do],.route-focus[data-do]{filter:brightness(1.23)}.route-focus .pin-ring{stroke:#ffe2b7;stroke-width:2}.route-focus .source-grip{fill:#fff6e3}.target-focus{stroke:#ffb96d;stroke-width:1.75} [data-do^="drag:"],[data-do^="tune:"],[data-do^="value:"],[data-do^="fader:"],[data-do^="res:"]{cursor:ns-resize}[data-do^="source:"]{cursor:grab}[data-do^="slide:"],[data-do^="axis:"],[data-do^="phase:"]{cursor:ew-resize}[data-do^="xy:"]{cursor:crosshair}</style>
${grad('bg',['#0a0f14','#131a22'])}
${grad('faceplate',['#27313b','#222b34','#202932'])}
${grad('bar',['#1a232c','#141c24'])}
${grad('button',['#394652','#303b46'])}
${grad('input',['#0e161e','#17212a'])}
${grad('selected',['#88f4db','#52d5bf'])}
${grad('tile',['#3f4e60','#273342'])}
${grad('knob',['#e8eff4','#bac6d0','#a0afbd','#788998'],'x2=".42" y2="1"')}
${grad('dial',['#485765','#35424e','#2a3540','#212c35'],'x2=".23" y2="1"')}
${grad('rim',['#f8fdff','#d0dae2','#7d90a3','#44586c'])}
${grad('darkRim',['#8a9cab','#526271','#374552','#151b22'])}
${grad('cap',['#cfdae2','#a9b9c6','#879baa'])}
${grad('sliderCap',['#8e9fac','#526270','#394855','#33404b','#19232c'])}
${grad('scope',['#0a111b','#101d29'])}
${grad('green',['#3ce4bf .29','#2cd4b7 .12','#28c9af .02'])}
${grad('amber',['#ffbd71 .32','#eb9845 .13','#db8a35 .02'])}
${grad('whiteKey',['#778693','#a4b2be','#c9d2d9','#d0d9df'])}
${grad('blackKey',['#17202a','#293641','#101922'])}
${grad('activeKey',['#278b7d','#4bd9bc','#77f0d7'])}
<clipPath id="waveWindow"><rect x="249" y="176" width="368" height="91" rx="4"/></clipPath>
<linearGradient id="spectrumWash" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="-76" y2="0">
 <stop stop-color="#73baff" stop-opacity=".70"/><stop offset=".62" stop-color="#5595ee" stop-opacity=".40"/><stop offset="1" stop-color="#4383dd" stop-opacity=".09"/>
</linearGradient>
<pattern id="grid" width="36" height="32" patternUnits="userSpaceOnUse"><path d="M36 0H0V32" fill="none" stroke="#394d62" stroke-width="1" opacity=".40"/></pattern>
</defs>`;
const waveMark=p('M0 26L6 15C13 23 19 29 24 20C31 7 35 0 43 0C48 0 53 5 60 12L55 22C47 13 41 9 35 19C29 31 25 37 17 37C10 37 4 30 0 26Z','none',0,M);
const typeMark=`<g transform="translate(76 5) skewX(-17)" fill="#f7f8fa"><path fill-rule="evenodd" d="
M31 0H10Q1 0 1 8Q1 14 8 15L20 17Q23 18 20 20H1V27H22Q32 27 32 18Q32 12 25 11L13 9Q10 7 14 7H31Z
M36 0H45V27H36Z
M50 0H61L76 16V0H85V27H74L59 11V27H50Z
M89 0H121V7H110V27H101V7H89Z
M125 0H155V7H134V10H152V16H134V20H155V27H125Z
M159 0H191V6L173 20H191V27H158V21L176 7H159Z"/></g>`;
const logo=waveMark+typeMark;
// Module headers sit on a continuous chassis.
function panel(x,y,w,h){
 const seam=(x===11&&w===214)||(x!==11&&x!==236);
 return r(x-6,y-6,w+12,h+12,'@faceplate')+
 (seam?line(x-6,y+5,x-6,y+h-5,'#121a22',1.8)+line(x-4,y+5,x-4,y+h-5,'#394652'):'');
}
function btn(x,y,w,h,txt,on=false,cmd='',size=17){
 const tab=/^(osc|env|lfo|slot|step|eqBand):/.test(cmd);
 const ink=/^(lfo|eqBand):/.test(cmd)?A:M;
 const label=on?(tab?INK:ink):tab?S:T;
 let face;
 if(tab)face=on?cutMark(x,y,w,h,ink):r(x,y,w,h,'#151f29',2);
 else face=r(x,y+1,w,h-2,on?'#1a403b':'@button',2,on?'#488777':'#52606d')+
  (on?line(x+6,y+h-2,x+w-6,y+h-2,ink,2):line(x+2,y+2,x+w-2,y+2,'#44515d',1));
 return tag(cmd,txt,face+t(x+w/2,y+h/2,txt,size,on?630:560,label));
}
// The width of e.g. '16 bars' is not its character count times a digit.
// Cache only short, static labels. Nothing here runs on the metering clock.
const widths=new Map();
let ruler=null;
function labelWidth(text,weight){
 const key=weight+' '+text;
 if(widths.has(key))return widths.get(key);
 if(!document.createElement)return text.length*.54;
 if(!ruler)ruler=document.createElement('canvas').getContext('2d');
 if(!ruler)return text.length*.54;
 ruler.font=weight+' 100px Saira, sans-serif';
 const w=ruler.measureText(text).width/100;
 if(widths.size>1024)widths.clear();
 widths.set(key,w);return w;
}
function fitLabel(x,y,label,width,size,weight=530,color=T){
 const f=weight>609?570:weight>565?493:weight>=525?465:430;
 let text=String(label);
 const minSize=Math.min(size,Math.max(14.5,size*.84));
 // SVG uses tabular figures and a fallback face for unsupported glyphs.
 // Reserve their extra bearings before applying an ellipsis.
 const available=Math.max(1,(width-2)*(/[^\x20-\x7e]/.test(text)?.945:1));
 if(text.length*size<available)return left(x,y,text,size,weight,color);
 if(labelWidth(text,f)*minSize>available){
  const glyphs=Array.from(text);
  let lo=0,hi=glyphs.length;
  while(lo<hi){
   const mid=(lo+hi+1)>>1;
   if(labelWidth(glyphs.slice(0,mid).join('')+'…',f)*minSize<=available)lo=mid;else hi=mid-1;
  }
  text=glyphs.slice(0,lo).join('')+'…';
 }
 return left(x,y,text,Math.min(size,Math.floor(10*available/Math.max(.01,labelWidth(text,f)))/10),weight,color);
}
const field=(x,y,w,h,v,sz=18)=>r(x,y+.5,w,h-1,'@input',2,'#3f4c58')+
 t(x+w/2,y+h/2,v,sz,575,'#d7eaff');
const chev=(x,y,c=S)=>p(`M${x-4.5} ${y-2}l4.5 4.5 4.5 -4.5`,c,1.8);
const menu=(x,y,w,v,h=31,cmd='',sz=18)=>tag(cmd,v,r(x,y+.5,w,h-1,'@input',2,'#445469')+fitLabel(x+9,y+h/2,v,w-31,sz)+chev(x+w-14,y+h/2));
function knob(x,y,R,value,primary=false,col=M){
 const v=clamp(value), radius=R*.885;
 const polar=(a,s=1)=>[Math.cos(a*Math.PI/180)*radius*s,Math.sin(a*Math.PI/180)*radius*s];
 const sweep=f=>'M'+polar(135).join(' ')+'A'+radius+' '+radius+' 0 '+(270*f>180?1:0)+' 1 '+polar(135+270*f).join(' ');
 const u=polar(135+270*v),stroke=Math.max(2.5,R*.082);
 // All concentric elements share a single centre, including the shadow.
 const ticks=R<32?'':idx(9,i=>{
  const a=135+i*33.75,pt=polar(a,1.115),to=polar(a,i%4?1.146:1.195);
  return line(...pt,...to,i%4?'#778593':'#afbdca',1.35);
 });
 return g(x,y,dot(0,0,R,'transparent')+ticks+dot(0,0,.958*R,'#0e151c')+
  p(sweep(1),'#495866',stroke)+(v?p(sweep(v),col,stroke):'')+
  dot(0,0,.762*R,primary?'@rim':'@darkRim')+dot(0,0,.693*R,primary?'@knob':'@dial',primary?'#94a6b8':'#1e2b38',.85)+
  `<g data-needle="${v}">`+line(u[0]*.37,u[1]*.37,u[0]*.765,u[1]*.765,primary?INK:'#edf4fa',Math.max(2.85,R*.091))+'</g>');
}
const handle=(x,y)=>g(x,y,r(-9,-12,18,24,'#0a0f18',3)+r(-7.3,-10.4,14.6,20.8,'@sliderCap',1.8,'#94a7b5',1)+line(0,-7,0,7,'#f1f8fe',2.45));
function track(x,y,w,a,b,col){
 return line(x+3,y,x+w-3,y,'#465561',9)+line(x+3,y-.75,x+w-3,y-.75,'#0b121a',8)+
 idx(5,i=>line(x+6+i*(w-12)/4,y+7,x+6+i*(w-12)/4,y+(i===2?11:9),'#899dab',1.35))+
 (Math.abs(b-a)>.2?line(a,y-.5,b,y-.5,col,3.55):'');
}
function slide(x,y,w,v,wide=false,col=M){
 const a=x+6+(wide?(1-v)/2*(w-12):0),b=x+6+(wide?(1+v)/2:v)*(w-12);
 return track(x,y,w,a,b,col)+handle(b,y)+(wide&&b-a>14?handle(a,y):'');
}
const graph=(x,y,w,h)=>r(x,y,w,h,'@scope',2,'#46566a')+r(x,y,w,h,'url(#grid)',2);
const point=(x,y,c=M,rad=5.8)=>dot(x,y,rad,c,INK,2.1);
const area=(d,x,X,b,hot=false)=>p(d+`L${X} ${b}H${x}Z`,'none',0,hot?'@amber':'@green')+p(d,hot?A:M,2.6);
const power=(x,y,c)=>p('M-4 -7A8.3 8.3 0 1 0 4 -7M0 -10V0',c,2,'none',`transform="translate(${x} ${y})"`);
// Common 28 × 24 grid. Segments stop at their junctions.
const navIcons=[
 'M1 21L7 3L14 12H21L27 21',
 'M1 12C5 -2 10 -2 14 12S23 26 27 12',
 'M1 20V14H10V9H19V3H27',
 'M2 19H5M9 11H12M16 16H19M23 5H26',
 'M1 4H6M12 4H27M1 12H16M22 12H27M1 20H9M15 20H27',
 'M3 4H8V9H3ZM18 4H23V9H18ZM3 15H8V20H3ZM18 15H23V20H18Z'
];
function selectN(x,y,which,count=4,w=38,h=28,skip=7){
 return idx(count,i=>btn(x+i*(w+skip),y,w,h,i+1,ui[which]===i+1,which+':'+(i+1),17));
}
// Grips indicate draggable modulation sources.
const grip=(x,y,c)=>'<g class="source-grip">'+idx(6,i=>dot(x+6*(i%2),y+6*(Math.floor(i/2)-1),1.95,c))+'</g>';
function signed(x,y,w,v,col){
 const z=x+w/2,pos=z+(w/2-6)*v;
 return track(x,y,w,z,pos,col)+line(z,y-9,z,y+9,T,2)+handle(pos,y);
}
