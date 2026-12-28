'use strict';
let catalog=[],selected=-1,bank='',category='All',previewID=0,previewing=false,loadToken=0;
const patchKey=id=>id===-2?'SINTEZ/Aurora Keys':catalog[id]&&[catalog[id].file,catalog[id].bank,catalog[id].name,catalog[id].position].join('/');
const isFavorite=id=>ui.favorites.length>0&&ui.favorites.includes(patchKey(id));
function favorite(id){
 const k=patchKey(id);if(!k)return;
 ui.favorites=isFavorite(id)?ui.favorites.filter(a=>a!==k):[...ui.favorites,k];
 remember();refreshLibrary(false,true);draw();
}
function kind(s){
 return /^(BA|BS)\b|bass/i.test(s)?'Bass':/^LD\b|lead/i.test(s)?'Lead':/^PD\b|pad/i.test(s)?'Pad':/^PL\b|pluck/i.test(s)?'Pluck':/^KB\b|keys|piano/i.test(s)?'Keys':/^AR\b|arp|seq/i.test(s)?'Arp':'Other'
}
// Original starter sound. The mock-up supplies a name and a few front-panel
// settings, not a sound file. Routes and voicing below are editable on the engine.
const starter={id:-2,name:'Aurora Keys',file:'SINTEZ',bank:'SINTEZ',reason:''};
function aurora(){
 const v=defaults.slice();
 const ms=x=>inverse(n=>unit(113,n)[0],x);
 Object.assign(v,{
  1:7/999,9:.46,21:.71,22:.31,23:.59,24:.41,29:.42,30:.58,31:.04,33:.24,34:.24,35:.64,36:4/999,39:.5,43:.42,
  45:.375,52:.85,58:.47,64:.625,71:.85,77:.56,83:.5,85:.51,90:.69,96:.48,
  101:3/999,103:.71,104:.43,105:3/999,106:2/999,107:.25,108:.21,109:1,111:.62,
  113:ms(12),114:ms(340),115:.72,116:ms(650),117:.52,118:ms(1200),
  178:10/999,180:1,184:0,185:.52,187:45/999,188:.54,
  269:7/999,270:6/999,274:.31,278:.11,285:.44,287:.16,652:13/999,
  714:.64,715:.46,716:.31,717:.68
 });
 [45,12,dest('lfo1_amp'),143].forEach((target,i)=>{
  const slot=288+10*i;
  v[slot]=(26+i)/999;v[slot+2]=[.594,.65,.68,.622][i];v[slot+3]=target/999;
 });
 return {name:starter.name,id:-2,v,clean:v.slice(),extended:false};
}
const symbol=path=>`<svg viewBox="0 0 24 24" aria-hidden="true"><path d="${path}"/></svg>`;
const starIcon=symbol('m12 2.8 2.9 6.1 6.6.9-4.8 4.7 1.2 6.6-5.9-3.2-5.9 3.2 1.2-6.6-4.8-4.7 6.6-.9Z');
const stackIcon=symbol('m3 8 9-5 9 5-9 5ZM3 12l9 5 9-5M3 16l9 5 9-5');
const soundIcon=symbol('M3 10v4m4-8v12m5-15v18m5-13v8m4-6v4');
let libraryRows=[],bankNames=[],sortKey='',descending=false,favoritesOnly=false;
const rowHeight=27;
const collate=new Intl.Collator(undefined,{numeric:true,sensitivity:'base'});
function filtered(){
 const words=$('query').value.trim().toLowerCase().split(/\s+/);
 const all=[starter,...catalog];
 const list=all.filter(q=>(!bank||q.bank===bank)&&
  (!favoritesOnly||isFavorite(q.id))&&
  (category==='All'||category===kind(q.name)||(category==='Favorites'&&isFavorite(q.id)))&&
  words.every(w=>q.search.includes(w)));
 if(sortKey){
  const field=q=>sortKey==='type'?kind(q.name):q[sortKey];
  list.sort((a,b)=>(descending?-1:1)*collate.compare(field(a),field(b)));
 }
 return list;
}
function indexLibrary(){
 const counts=new Map();
 for(const q of [starter,...catalog]){
  q.search=[q.name,q.bank,q.file,kind(q.name)].join(' ').toLowerCase();
  counts.set(q.bank,(counts.get(q.bank)||0)+1);
 }
 bankNames=[...counts.keys()];
 $('banks').innerHTML=bankNames.map((name,i)=>`<button data-do="bankIndex:${i}" title="${esc(name)}"><span>${esc(name)}</span><em>${counts.get(name)}</em></button>`).join('');
}
indexLibrary();
// Keep scroll cost independent of the total number of entries.
function visibleRows(){
 const el=$('items'),list=libraryRows;
 if(!list.length){el.innerHTML='<div class="empty">No matching presets<button data-do="clearFilters">Clear filters</button></div>';return}
 const first=clamp(Math.floor(el.scrollTop/rowHeight)-4,0,Math.max(0,list.length-1));
 const end=Math.min(list.length,first+Math.ceil(el.clientHeight/rowHeight)+9);
 const spacer=h=>`<div aria-hidden="true" style="height:${h}px"></div>`;
 el.innerHTML=spacer(first*rowHeight)+list.slice(first,end).map((q,i)=>{
  const on=q.id===selected,fav=isFavorite(q.id);
  return `<div class="sound ${on?'sel':''} ${q.reason?'invalid':''} ${(first+i)%2?'alt':''}" role="option" aria-selected="${on}" aria-setsize="${list.length}" aria-posinset="${first+i+1}" data-do="select:${q.id}" title="${esc(q.reason||q.name+' · '+q.file)}"><span>${q.id===patch.id||on&&previewing?soundIcon:''}</span><span>${esc(q.name||'(empty)')}</span><span>${q.reason?'Unavailable':kind(q.name)}</span><span>${esc(q.bank)}</span><button aria-label="Favorite ${esc(q.name)}" aria-pressed="${fav}" class="${fav?'star':''}" data-do="star:${q.id}">${starIcon}</button></div>`;
 }).join('')+spacer((list.length-end)*rowHeight);
}
$('items').onscroll=()=>{if(ui.pop==='preset')visibleRows()};
function revealSelection(){
 const el=$('items'),index=libraryRows.findIndex(q=>q.id===selected);
 if(index<0)return;
 const y=index*rowHeight;
 if(y<el.scrollTop)el.scrollTop=y;
 else if(y+rowHeight>el.scrollTop+el.clientHeight)el.scrollTop=y+rowHeight-el.clientHeight;
}
function refreshLibrary(reset=false,keepScroll=false){
 if(ui.pop!=='preset')return;
 const el=$('items');
 const list=libraryRows=filtered();
 if(!list.some(q=>q.id===selected))selected=list.find(q=>!q.reason)?.id??-1;
 const q=catalog[selected];
 $('load').textContent=q&&q.id===patch.id?'Done':'Load';
 $('load').disabled=$('preview').disabled=!q||!!q.reason;
 $('shortcuts').innerHTML=`<button data-do="allBanks" class="${!bank&&!favoritesOnly?'sel':''}">${stackIcon}<span>All presets</span><em>${(catalog.length+1).toLocaleString('en-US')}</em></button><button data-do="onlyStars" class="${favoritesOnly?'sel':''}">${starIcon}<span>Favorites</span><em>${[starter,...catalog].filter(q=>isFavorite(q.id)).length}</em></button>`;
 $('bankCount').textContent=bankNames.length;
 Array.from($('banks').children).forEach((el,i)=>el.classList.toggle('sel',bank===bankNames[i]));
 if(reset&&bank){
  const aside=$('banks'),selectedBank=aside.querySelector('.sel');
  if(selectedBank){
   const b=selectedBank.getBoundingClientRect(),a=aside.getBoundingClientRect();
   if(b.top<a.top||b.bottom>a.bottom)aside.scrollTop=Math.max(0,(bankNames.indexOf(bank)-5)*26);
  }
 }else if(reset)$('banks').scrollTop=0;
 $('categories').innerHTML=['All','Keys','Bass','Lead','Pad','Pluck','Arp','Other'].map(s=>`<button data-do="category:${s}" class="${s===category?'sel':''}">${s}</button>`).join('');
 for(const b of document.querySelectorAll('.columns button')){
  const sorted=b.dataset.do==='sort:'+sortKey;
  b.className=sorted?('sorted'+(descending?' desc':'')):'';
 }
 $('selName').textContent=q?.name||'No preset selected';
 $('selMeta').textContent=q?.reason||list.length.toLocaleString('en-US')+' results'+(q?'  ·  '+q.file:'');
 $('phrase').textContent=['Note','Chord','Phrase'][ui.phrase];
 $('preview').textContent=previewing?'Stop':'Preview';
 $('preview').classList.toggle('playing',previewing);
 if(reset)el.scrollTop=0;
 visibleRows();
 const before=el.scrollTop;
 if(!keepScroll)revealSelection();
 if(before!==el.scrollTop)visibleRows();
 rails.banks?.();rails.items?.();
}
function moveSelection(direction){
 const items=libraryRows.filter(q=>!q.reason);
 if(!items.length)return;
 const i=items.findIndex(q=>q.id===selected);
 stopPreview();selected=items[clamp(i+direction,0,items.length-1)].id;
 refreshLibrary();
}
let lastClick=0,lastSelected=-1;
function selectSound(id){
 const time=performance.now();
 if(lastClick&&lastSelected===id&&selected===id&&time-lastClick<360&&!catalog[id].reason){
  lastClick=0;command('close');return;
 }
 lastClick=time;lastSelected=selected=id;
 refreshLibrary();$('items').focus({preventScroll:true});
 if(!catalog[id].reason)perform(()=>load(id,true));
}
$('query').oninput=()=>{stopPreview();refreshLibrary(true)};
async function banks(open=false){
 const result=await host(open?'open':'banks');if(!result)return;
 catalog=result.list;catalog[-2]=starter;
 // A shared internal name such as “Spire Factory Bank” does not merge files.
 const files=new Map(),positions=new Map();
 for(let q of catalog){
  q.position=positions.get(q.file)||0;positions.set(q.file,q.position+1);
  if(!files.has(q.bank))files.set(q.bank,new Set());
  files.get(q.bank).add(q.file);
 }
 for(let q of catalog)if(files.get(q.bank).size>1)
  q.bank=/^factory\d*\.sbf$/.test(q.file)?q.file:q.file.replace(/\.[^.]+$/,'');
 indexLibrary();
 if(open){
  favoritesOnly=false;ui.pop='preset';category='All';$('query').value='';
  if(result.first>=0){selected=result.first;bank=catalog[selected].bank}
  if(result.errors.length)notify(result.errors[0],true);
  else if(result.first<0)notify('No new presets. Check banks already opened.');
 }
 draw();refreshLibrary(true);
}
async function getPatch(id){
 if(id===-2)return aurora();
 const q=catalog[id];if(!q)throw Error('Choose a preset');
 if(q.reason)throw Error(q.reason);
 const v=await host('preset',{id});
 return {name:q.name,id,v,clean:v.slice(),extended:false};
}
async function load(id,browsing=false){
 const token=++loadToken;stopPreview();
 if(id===patch.id&&browsing)return;
 const next=await getPatch(id);
 if(token!==loadToken)return;
 if(!browsing)ui.pop='';
 install(next);
 const ok=await settle();
 if(token!==loadToken)return;
 if(browsing)refreshLibrary(false,true);
 else if(ok&&catalog[id].legacy)notify('Legacy bank · Save copy writes .sintez');
}
function neighbor(dir){
 let items=catalog.filter(q=>!q.reason&&(patch.id===-2||!catalog[patch.id]||q.bank===catalog[patch.id].bank));
 if(!items.length)return command('pop:preset');
 let i=items.findIndex(q=>q.id===patch.id);
 return load(items[i<0?(dir>0?0:items.length-1):(i+dir+items.length)%items.length].id);
}
function stopPreview(){
 previewID++;
 if(!previewing)return;
 previewing=false;
 for(let i=0;i<4;i++)off(9000+i,true);
 queue(true);$('preview').textContent='Preview';$('preview').classList.remove('playing');if(ui.pop==='preset')visibleRows();
}
async function preview(){
 if(previewing){stopPreview();return}
 let token=++previewID;
 previewing=true;$('preview').textContent='Stop';$('preview').classList.add('playing');visibleRows();
 try{
  const sound=await getPatch(selected);await settle();
  if(token!==previewID)return;
  await host('update',{v:sound.v,name:sound.name,replace:true});
  if(token!==previewID)return;
  let notes=[[60],[48,55,60,64],[48,55,60,62]][ui.phrase];
  for(let i=0;i<notes.length;i++){
   note(9000+i,notes[i],90);
   if(ui.phrase===2){await wait(250);if(token!==previewID)return;off(9000+i,true)}
  }
  await wait(ui.phrase===2?500:1000);
  if(token!==previewID)return;
  for(let i=0;i<notes.length;i++)off(9000+i,true);
  await wait(600);
 }finally{if(token===previewID)stopPreview()}
}
async function save(){
 stopPreview();if(!await settle()){notify(lastError,true);return}
 const snapshot=copy(patch);
 const file=await host('save',{name:patch.name,id:patch.id,v:patch.v});
 if(file){
  if(snapshot.id===patch.id){patch.clean=snapshot.v;host('dirty',{value:isDirty()})}
  notify('Saved '+file);draw();
 }
}
let rowActions=[],enterValue=null,anchor=[700,400],anchorBox=null;
function hideMenu(){$('chooser').hidden=true;rowActions=[];enterValue=null}
function placeMenu(){
 const el=$('chooser');
 if(el.hidden)return;
 const b=root.getBoundingClientRect();
 const x=anchor[0]*scale+b.left,y=anchor[1]*scale+b.top;
 const h=el.offsetHeight,w=el.offsetWidth;
 const x0=anchorBox?.left??x-Math.min(w/2,80);
 const below=anchorBox?anchorBox.bottom+4:y+15,above=anchorBox?anchorBox.top-4:y-15;
 el.style.left=clamp(x0,6,innerWidth-w-6)+'px';
 const top=below+h<=innerHeight-5?below:above-h>=5?above-h:y-h/2;
 el.style.top=clamp(top,5,innerHeight-h-5)+'px';
}
function choose(label,rows,input=null){
 const el=$('chooser'),entry=$('entry'),out=$('choices');
 const search=!input&&rows.length>40,parameters=label==='All parameters';
 $('label').textContent=label;
 $('label').hidden=!input&&!search&&!label.startsWith('Affects ');
 el.setAttribute('aria-label',label);
 el.hidden=false;
 entry.hidden=!input&&!search;
 const width=Math.max(0,...rows.map(([text])=>String(text).length));
 el.style.width=(parameters?314:input?224:search?Math.min(346,Math.max(240,width*6.6+48)):clamp(width*7.2+56,102,312))+'px';
 entry.placeholder=input?'Enter value':'Search…';
 entry.value=input?input.value:'';
 entry.setAttribute('aria-label',label);
 enterValue=input?.commit;
 const show=()=>{
  const text=input?'':entry.value.toLowerCase();
  rowActions=rows.filter(([s,,,param])=>(s+' '+(param===undefined?'':keys[param])).toLowerCase().includes(text));
  out.innerHTML=rowActions.map(([s,fn,on,param],i)=>{
   const content=parameters?`<small>${param}</small><span>${esc(labelOf(param))}</span><em>${esc(param>=patch.v.length?'Legacy':display(param))}</em>`:`<span>${esc(s)}</span>`;
   return `<button class="${on?'sel':''}" data-do="row:${i}" title="${esc(s)}">${content}</button>`;
  }).join('')||'<p>No matches</p>';
  out.scrollTop=0;
 };
 entry.oninput=()=>{show();rails.choices?.()};show();placeMenu();rails.choices?.();
 const active=out.querySelector('.sel')||out.querySelector('button');
 if(active&&active.offsetTop-out.offsetTop+25>out.clientHeight)out.scrollTop=active.offsetTop-out.offsetTop-out.clientHeight/2;
 if(!entry.hidden){entry.focus({preventScroll:true});entry.select()}else active?.focus({preventScroll:true});
}
function focusRoute(q){
 ui.page=q.page;ui.pop='';
 if(q.page===6)ui.slot=q.slot;else ui[q.page===1?'env':'lfo']=q.slot;draw();remember();
}
function assign(source,index){
 const all=routes(),prior=all.find(q=>q.index===index&&q.sources.includes(source));
 if(prior)return focusRoute(prior);
 let q=all.find(q=>q.page!==6&&q.sources[0]===source&&!q.index)
  ||all.find(q=>q.page===6&&q.sources[0]===source&&!q.sources[1]&&!q.index)
  ||all.find(q=>q.page===6&&q.sources.every(x=>!x)&&all.every(a=>a.page!==6||a.slot!==q.slot||!a.index));
 if(!q){notify('No free route. Select an existing assignment to edit it.',true);return showRoutes(activeRoutes())}
 const changes=[[q.target,index/999],[q.amount,.65]];
 if(q.page===6)changes.unshift([B('Src1',q.slot),source/999]);
 if(changeValues(changes)){finish();focusRoute(q)}
}
function showRoutes(list,source=null){
 const rows=list.map(q=>[q.sources.filter(Boolean).map(i=>src[i]).join(' × ')+' → '+tgt[q.index]+'  '+display(q.amount),()=>focusRoute(q)]);
 if(source)rows.unshift(['+ Assign target…',()=>chooseTarget(i=>assign(source,i),false)]);
 if(rows.length)choose(source?src[source]:'Assignments',rows);else notify('No active routes');
}
function chooseTarget(fn,withOff=true,selected=-1,depth=false){
 const rows=[];
 if(withOff)rows.push(['Off',()=>fn(0),selected===0]);
 rows.push([depth?'← Direct parameters':'Modulation depths →',()=>chooseTarget(fn,withOff,selected,!depth)]);
 mod.destinations.forEach(d=>{
  if(!d.index||depth!==(d.kind==='amount')||[723,724].includes(d.parameterId)||d.parameterId>=patch.v.length)return;
  rows.push([tgt[d.index],()=>fn(d.index),d.index===selected]);
 });
 choose(depth?'Modulation depths':'Target',rows);
}
function pickMenu(id){
 const k=keys[id],list=choices(id);
 if(!list)return editNumber(id);
 const apply=index=>{
  const write=()=>{
   if(/^flt._type/.test(k)&&index!==choice(id)){changeValues([[id,index/999],[id+1,0]]);finish()}
   else single(id,index/999);
  };
  if(list===src&&choice(id)!==index){
   const slot=1+Math.floor((id-288)/10),linked=routes().filter(q=>q.page===6&&q.slot===slot&&q.index);
   if(linked.length)return choose('Affects '+linked.map(q=>tgt[q.index]).join(', '),[['Change source to '+src[index],write],['Cancel',()=>{}]]);
  }
  write();
 };
 if(list===tgt)return chooseTarget(apply,true,choice(id));
 choose(labelOf(id),list.map((s,i)=>[s,()=>apply(i),i===choice(id)]));
}
function editNumber(id){
 const k=keys[id];
 if(choices(id))return pickMenu(id);
 if(toggled(k))return single(id,flag(id)?0:1);
 const discreteInfo=discrete(id),u=unit(id,val(id));
 let input=discreteInfo?num(id):+u[0].toFixed(4);
 choose(labelOf(id)+' · '+(discreteInfo?discreteInfo[2]:u[1]),[
  ['Reset to default',()=>single(id,defaults[id])],['Loaded value',()=>single(id,base.v[id]??defaults[id])],
  ['Enter normalized value…',()=>choose(labelOf(id)+' · 0 to 1',[],{value:val(id),commit:v=>single(id,v)})],
  ['MIDI Learn',()=>{learnID=id;notify('Move a MIDI controller · Esc cancels') }]
 ],{value:input,commit:x=>single(id,/^osc._phase$/.test(k)?phaseRaw(clamp(x/360)):discreteInfo?setNum(id,x):inverse(v=>unit(id,v)[0],x))});
}
function allParams(){
 choose('All parameters',keys.map((k,i)=>[i+' '+labelOf(i)+' · '+k+' '+(i>=patch.v.length?'Legacy':val(i).toFixed(5)),()=>{
  if(i>=patch.v.length||[10,257,723,724].includes(i))return command('inactive:'+i);
  editNumber(i);
 },false,i]));
}
function changePage(page){ui.page=ui.page===page?0:page;ui.pop='';hideMenu();draw();remember()}
function command(action){
 try{
 const [cmd,arg]=action.split(':'),i=+arg;
 if(cmd==='row'){let fn=rowActions[i]?.[1];hideMenu();return perform(fn)}
 if(cmd!=='preview'&&cmd!=='phrase'&&cmd!=='star')stopPreview();
 if(cmd==='page')return changePage(i);
 if(['env','osc','lfo','slot','step','stepIndex'].includes(cmd))ui[cmd]=i;
 else switch(cmd){
 case 'pop':ui.pop=arg;if(arg==='preset'){selected=patch.id;category='All';bank='';favoritesOnly=false;lastClick=0;$('query').value=''}break;
 case 'close':ui.pop='';break;
 case 'undo':loadToken++;undo();refreshLibrary(false,true);return;
 case 'redo':loadToken++;undo(true);refreshLibrary(false,true);return;
 case 'init':loadToken++;ui.pop='';install(init());return;
 case 'prev':return perform(()=>neighbor(-1));
 case 'next':return perform(()=>neighbor(1));
 case 'fav':if(patch.id===-1)notify('Save and open the Init sound to mark it as a favorite.');else favorite(patch.id);return;
 case 'category':category=arg;refreshLibrary(true);return;
 case 'select':selectSound(i);return;
 case 'sort':descending=sortKey===arg&&!descending;sortKey=arg;refreshLibrary(true);return;
 case 'clearFilters':$('query').value='';category='All';sortKey='';descending=false;favoritesOnly=false;bank='';refreshLibrary(true);return;
 case 'allBanks':case 'onlyStars':case 'bankIndex':
  bank=cmd==='bankIndex'?bankNames[i]:'';favoritesOnly=cmd==='onlyStars';refreshLibrary(true);return;
 case 'star':favorite(i);return;
 case 'open':return perform(()=>banks(true));
 case 'phrase':return choose('Preview', ['Note','Chord','Phrase'].map((name,i)=>[name,()=>{ui.phrase=i;refreshLibrary();remember()},i===ui.phrase]));
 case 'load':if(selected===patch.id){loadToken++;return command('close')}if(selected!==-1&&!catalog[selected].reason)return perform(()=>load(selected));return;
 case 'preview':return perform(preview);
 case 'save':return perform(save);
 case 'panic':panic();ui.pop='';break;
 case 'toggle':single(i,flag(i)?0:1);return;
 case 'arp':single(650,flag(650)?0:1);return;
 case 'hold':ui.hold=!ui.hold;host('hold',{value:ui.hold});break;
 case 'fx':ui.fx=i;ui.page=5;ui.pop='';break;
 case 'eq':return choose('Band',['Low','Mid','High'].map((s,j)=>[s,()=>{ui.eq=j;draw();remember()},j===ui.eq]));
 case 'repeat':return choose('Repeat',seq(4,j=>['×'+(j+1),()=>single(i,j/3),j===num(i)-1]));
 case 'range':return choose('Cycle range',['start','stop'].map(k=>[k+' · '+display(Q(k)),()=>pickMenu(P(Q(k)))]));
 case 'curves':return choose('Curve',['att','dec','slp','rel'].map((k,j)=>[['Attack','Decay','Slope','Release'][j]+' · '+display(E(k+'_crv')),()=>editNumber(P(E(k+'_crv')))]));
 case 'auto':single(O('phase'),val(O('phase'))<.03?.04:0);return;
 case 'slope':ui.slope=!ui.slope;break;
 case 'showKeys':releaseScreen();ui.keys=!ui.keys;break;
 case 'keys':releaseScreen();ui.keys=!ui.keys;ui.pop='';break;
 case 'zoom':return choose('Scale',[0,.75,1,1.25,1.5,2].map(z=>[z?percent(z):'Fit',()=>{ui.zoom=z;draw();remember()},ui.zoom===z]));
 case 'motion':ui.motion=!ui.motion;break;
 case 'learn':ui.learn=!ui.learn;learnID=-1;ui.pop='';notify(ui.learn?'Select a control, then move a MIDI CC':'MIDI Learn off');break;
 case 'midi':return choose('MIDI CC · remove mapping',Object.keys(ui.cc).map(cc=>['CC '+cc+' → '+keys[ui.cc[cc]],()=>{delete ui.cc[cc];remember()}]).concat([['Learn…',()=>command('learn')]]));
 case 'oct':return choose('Keyboard octave',seq(7,j=>[signedText(j-3),()=>{releaseScreen();ui.oct=j-3;remember();draw()},ui.oct===j-3]));
 case 'tuning':return choose('Tuning',[['Transpose',()=>editNumber(718)],['Fine tuning',()=>editNumber(719)]]);
 case 'ab':{const tmp=historyState();if(!alt)alt=tmp;begin();patch=copy(alt.patch);base=alt.base;alt=tmp;compare=!compare;queue(true);finish();break}
 case 'copyAB':alt=historyState();notify('Snapshot saved');break;
 case 'restore':install(base);break;
 case 'extend':if(patch.v.length===714){begin();patch.v.push(...defaults.slice(714));patch.extended=true;queue(true);finish();notify('Extended draft · original unchanged')}else notify('All 725 fields are available');break;
 case 'inactive':notify(i>=patch.v.length?'Legacy sound · Settings → Extend copy':'Stored field only · no live processing',true);return;
 case 'all':return allParams();
 case 'pick':return pickMenu(i);
 case 'links':return showRoutes(currentRoutes.filter(q=>q.index===dest(i)));
 case 'source':if(!ui.page&&i>=5&&i<=12)return changePage(i>8?2:1);return showRoutes(currentRoutes.filter(q=>q.sources.includes(i)),i);
 default:return;
 }
 draw();remember();if(ui.pop==='preset')refreshLibrary(true);
 }catch(e){report(e)}
}
function perform(fn){try{Promise.resolve(fn?.()).catch(report)}catch(e){report(e)}}

