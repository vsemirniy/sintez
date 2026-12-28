'use strict';
const replies=new Map();
let serial=0;
function pluginRequest(op,body={}){
 const seq=++serial;
 return new Promise((resolve,reject)=>{
  replies.set(seq,{resolve,reject});
  window.postMessage(JSON.stringify({seq,op,...body}));
 });
}
function pluginReply(seq,value,error){
 const p=replies.get(seq);if(!p)return;
 replies.delete(seq);if(error)p.reject(new Error(error));else p.resolve(value);
}
function pluginPatch(data){
 patch={...init(),name:data.name,v:data.v,clean:data.v.slice()};
 past.length=future.length=0;
 base=copy(patch);confirmed=historyState();draw();
}
function pluginParams(d){
 for(let i=0;i<d.length;i+=2){
  const k=d[i],v=d[i+1];
  if(k<patch.v.length){patch.v[k]=v;if(pending)pending.patch.v[k]=v}
 }
 draw();
}
window.addEventListener('DOMContentLoaded',()=>start());
