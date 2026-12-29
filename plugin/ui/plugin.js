'use strict';
const replies=new Map(),hostParameters=new Set();
let serial=0;
function pluginRequest(op,body={}){
 const seq=++serial;
 return new Promise((resolve,reject)=>{
  replies.set(seq,{op,resolve,reject});
  window.postMessage(JSON.stringify({seq,op,...body}));
 });
}
function pluginReply(seq,value,error){
 const p=replies.get(seq);if(!p)return;
 replies.delete(seq);
 if(error)return p.reject(new Error(error));
 if(p.op==='ready'&&Array.isArray(value?.automation)){
  hostParameters.clear();
  for(const id of value.automation)hostParameters.add(id);
 }
 p.resolve(value);
}
// Projects store the sound, never the temporary library row number.
// Qtractor can replay an automation scalar from a six-significant-digit
// XML field after restoring the full float state. Recognise that exact
// representation only. No epsilon matching and no writes to the patch.
function catalogValueMatches(value,reference,id){
 const actual=Math.fround(value),original=Math.fround(reference);
 return actual===original||hostParameters.has(id)&&
  actual===Math.fround(Number(original.toPrecision(6)));
}
let catalogueCheck=0;
async function matchCatalogSound(){
 const token=++catalogueCheck,subject=patch;
 if(subject.id!==-1||!catalog.length)return;
 const candidates=[starter,...catalog].filter(q=>!q.reason&&q.name===subject.name);
 let match=null;
 for(const q of candidates){
  const original=await getPatch(q.id);
  if(token!==catalogueCheck||patch!==subject)return;
  if(subject.v.length!==original.v.length||
     !subject.v.every((v,i)=>catalogValueMatches(v,original.v[i],i)))continue;
  if(match)return;
  match=q;
 }
 if(!match||token!==catalogueCheck||patch!==subject||isDirty())return;
 patch.id=base.id=match.id;
 if(confirmed?.patch?.name===subject.name)confirmed.patch.id=match.id;
 if(ui.pop==='preset'){
  if(selected===-1||selected===libraryRows[0]?.id)selected=match.id;
  refreshLibrary();
 }
 draw();
}
function pluginPatch(data){
 loadToken++;alt=null;compare=false;
 patch={...init(),name:data.name,v:data.v,clean:data.v.slice()};
 past.length=future.length=0;
 base=copy(patch);confirmed=historyState();draw();
 if(catalog.length)perform(matchCatalogSound);
}
function pluginParams(d){
 for(let i=0;i<d.length;i+=2){
  const k=d[i],v=d[i+1];
  if(k<patch.v.length){patch.v[k]=v;if(pending)pending.patch.v[k]=v}
 }
 draw();
}
window.addEventListener('DOMContentLoaded',()=>start());
