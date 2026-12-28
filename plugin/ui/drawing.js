// SVG primitives from the supplied SINTEZ design.
const M='#26f2c0', A='#ffac48', T='#eff4f5', S='#a4b1b8', D='#091518';
const states=['Overview','ENV','LFO','STEP','ARP','FX','MATRIX'];
const effects=['Shaper','Phaser','Chorus','EQ','Dynamics','Delay','Reverb'];
const idx=(n,fn)=>Array.from({length:n},(_,i)=>fn(i)).join('');
const g=(x,y,b,more='')=>`<g transform="translate(${x} ${y})" ${more}>${b}</g>`;
const tag=(action,label,b)=>action?`<g role="button" aria-label="${esc(label)}" tabindex="0" data-do="${action}">${b}</g>`:b;
const paint=c=>c.startsWith('@')?'url(#'+c.slice(1)+')':c;
const r=(x,y,w,h,fill,rad=0,s='none',sw=1,attr='')=>`<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${rad}" fill="${paint(fill)}" stroke="${s}" stroke-width="${sw}" ${attr}/>`;
const p=(d,c=T,w=2,f='none',more='')=>`<path d="${d}" fill="${paint(f)}" stroke="${c}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round" ${more}/>`;
const dot=(x,y,rad,c,s='none',w=1)=>`<circle cx="${x}" cy="${y}" r="${rad}" fill="${paint(c)}" stroke="${s}" stroke-width="${w}"/>`;
const line=(x,y,X,Y,c='#535b60',w=1)=>p(`M${x} ${y}L${X} ${Y}`,c,w);
const t=(x,y,str,size=18,weight=500,color=T,anchor='middle')=>`<text x="${x}" y="${y+size*.34}" font-size="${size}" text-anchor="${anchor}" font-weight="${weight>609?490:weight>565?430:weight>=525?395:375}" fill="${color}">${esc(str)}</text>`;
const left=(x,y,str,sz=18,b=500,color=T)=>t(x,y,str,sz,b,color,'start');
const title=(x,y,str)=>left(x,y,str,22,630);
const grad=(id,list,dir='x2="0" y2="1"')=>`<linearGradient id="${id}" ${dir}>${list.map((c,i)=>`<stop offset="${i/(list.length-1)}" stop-color="${c.split(' ')[0]}" stop-opacity="${c.split(' ')[1]||1}"/>`).join('')}</linearGradient>`;
const defs=`<defs>
<style>text{font-family:Saira,-apple-system, BlinkMacSystemFont, "Segoe UI", Arial, sans-serif;font-variant-numeric:tabular-nums;pointer-events:none} [data-do]{cursor:pointer;outline:none} [data-do]:hover,[data-do]:focus-visible{filter:brightness(1.16)} [data-do]:focus-visible{outline:2px solid #ffc367;outline-offset:1px}</style>
${grad('bg',['#0f1315','#070a0c'])}
${grad('panel',['#21282d','#1b2126'],'x2=".68" y2="1"')}
${grad('bar',['#1d2124','#101315','#181c1e'],'x2=".5" y2="1"')}
${grad('button',['#313a42','#293139'])}
${grad('input',['#0d1115','#141a1e'])}
${grad('selected',['#72f7d8','#38dcbc'])}
${grad('tile',['#3d4749','#292e31','#191d1f'])}
${grad('knob',['#3c474f','#2b343b','#20272e'])}
${grad('rim',['#79858e','#424c54','#30393f'])}
${grad('cap',['#738089','#485660','#303c45'])}
${grad('track',['#67ffdd','#09edb6','#03b79b'])}
${grad('scope',['#041515','#0b1c20','#0a1519'])}
${grad('green',['#00f9b9 .38','#00dba2 .17','#00c989 .02'])}
${grad('amber',['#ffad49 .37','#eb831d .19','#bc6c1a .03'])}
${grad('whiteKey',['#b5b8bc','#e4e6e9','#d0d2d6'])}
${grad('blackKey',['#202225','#131518','#080a0b'])}
${grad('activeKey',['#0e644e','#0adcb0','#30ffd0'])}
<clipPath id="waveWindow"><rect x="249" y="176" width="368" height="91" rx="4"/></clipPath>
<linearGradient id="spectrumWash" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="-76" y2="0">
 <stop stop-color="#7bffe2" stop-opacity=".70"/><stop offset=".62" stop-color="#18e0ba" stop-opacity=".40"/><stop offset="1" stop-color="#0acaa6" stop-opacity=".09"/>
</linearGradient>
<pattern id="grid" width="36" height="32" patternUnits="userSpaceOnUse"><path d="M36 0H0V32" fill="none" stroke="#306264" stroke-width="1" opacity=".40"/></pattern>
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
const panel=(x,y,w,h)=>r(x,y,w,h,'@panel',6,'#364049',1.1);
const btn=(x,y,w,h,txt,on=false,cmd='',size=17)=>tag(cmd,txt,
 r(x,y+1,w,h-2,on?'#153731':'@button',3,on?'#348676':'#445059')+
 (on?line(x+6,y+h-2,x+w-6,y+h-2,M,2):line(x+3,y+2,x+w-3,y+2,'#414c54',.8))+
 t(x+w/2,y+h/2,txt,size,on?630:530,on?'#70ffdc':'#d5dee4'));
const field=(x,y,w,h,v,sz=18)=>r(x,y+.5,w,h-1,'@input',3,'#35424a')+t(x+w/2,y+h/2,v,sz,510,'#d7e8ee');
const chev=(x,y,c=S)=>p(`M${x-4.5} ${y-2}l4.5 4.5 4.5 -4.5`,c,1.8);
const menu=(x,y,w,v,h=31,cmd='',sz=18)=>tag(cmd,v,r(x,y+.5,w,h-1,'@input',3,'#435059')+left(x+10,y+h/2,v,sz,530)+chev(x+w-14,y+h/2));
function knob(x,y,R,value){
 const v=Math.max(0,Math.min(1,value)), radius=R*.954;
 const polar=a=>[Math.cos(a*Math.PI/180)*radius,Math.sin(a*Math.PI/180)*radius];
 const sweep=f=>'M'+polar(135).join(' ')+'A'+radius+' '+radius+' 0 '+(270*f>180?1:0)+' 1 '+polar(135+270*f).join(' ');
 const u=polar(135+270*v),stroke=Math.max(2.5,R*.082);
 return g(x,y,dot(0,0,R,'transparent')+dot(0,0,.89*R,'#0e1315')+
  p(sweep(1),'#475256',stroke)+(v?p(sweep(v),M,stroke):'')+
  dot(0,0,.815*R,'@rim')+dot(0,0,.776*R,'@knob')+
  `<g data-needle="${v}">`+line(u[0]*.32,u[1]*.32,u[0]*.75,u[1]*.75,'#eef5f6',Math.max(2.2,R*.069))+'</g>' );
}
const handle=(x,y)=>g(x,y,r(-8,-11,16,22,'#0b1014',3)+r(-6.5,-9.5,13,19,'@cap',2,'#81919b',.9)+line(0,-6,0,6,'#eefffc',2.2));
function track(x,y,w,a,b,col){
 return line(x+3,y,x+w-3,y,'#48545c',8)+line(x+3,y-.55,x+w-3,y-.55,'#0b1015',7)+
 idx(5,i=>line(x+6+i*(w-12)/4,y+7,x+6+i*(w-12)/4,y+(i===2?11:9),'#75838b',1.15))+
 (Math.abs(b-a)>.2?line(a,y-.4,b,y-.4,col,3):'');
}
function slide(x,y,w,v,wide=false,col=M){
 const a=x+6+(wide?(1-v)/2*(w-12):0),b=x+6+(wide?(1+v)/2:v)*(w-12);
 return track(x,y,w,a,b,col)+handle(b,y)+(wide&&b-a>14?handle(a,y):'');
}
const graph=(x,y,w,h)=>r(x,y,w,h,'@scope',4,'#485359')+r(x,y,w,h,'url(#grid)',4);
const point=(x,y,c=M,rad=5.8)=>dot(x,y,rad,c,T,1.8);
const area=(d,x,X,b,hot=false)=>p(d+`L${X} ${b}H${x}Z`,'none',0,hot?'@amber':'@green')+p(d,hot?A:M,2.6);
const power=(x,y,c)=>p('M-4 -7A8.3 8.3 0 1 0 4 -7M0 -10V0',c,2,'none',`transform="translate(${x} ${y})"`);
// Common 28 × 24 grid. Segments stop at their junctions.
const navIcons=[
 'M1 21L8 3L15 12H22L27 21',
 'M1 12C5 -2 10 -2 14 12S23 26 27 12',
 'M1 20V16H9V10H18V4H27',
 'M2 19H6M9 10H13M16 15H20M23 5H27',
 'M1 4H6M12 4H27M1 12H16M22 12H27M1 20H9M15 20H27',
 'M3 4H8V9H3ZM18 4H23V9H18ZM3 15H8V20H3ZM18 15H23V20H18Z'
];
function selectN(x,y,which,count=4,w=38,h=28,skip=7){
 return idx(count,i=>btn(x+i*(w+skip),y,w,h,i+1,ui[which]===i+1,which+':'+(i+1),17));
}
function signed(x,y,w,v,col){
 const z=x+w/2,pos=z+(w/2-7)*v;
 return track(x,y,w,z,pos,col)+line(z,y-6,z,y+6,S,1.3)+handle(pos,y);
}
