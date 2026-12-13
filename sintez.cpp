#include "sintez.hpp"
// SINTEZ player/editor command line (stage 7). Reads Spire presets and banks itself (no Python, no Spire).
//   sintez list   FILE [--json]
//   sintez params FILE PRESET
//   sintez render FILE PRESET OUT.wav [--notes 57,64,69] [--seconds 4] [--release 3] [--rate 48000]
//                             [--velocity 100] [--set ID=VALUE]... [--switch PRESET@SECONDS]...
//                             [--note-list FRAME:STATUS:NOTE:VEL,...] [--frames N] [--warm BLOCKS=1] [--bpm 120]   (exact test schedules)
//   sintez save   FILE PRESET OUT.fxp|OUT.aupreset [--set ID=VALUE]... [--name NAME]
// PRESET: record number in the file (as `list` prints it) or an exact preset name. Exit code 0 on success; a preset
// that cannot be played prints the exact reason and exits 3.


#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
using namespace spirebridge;
static std::string jesc(const std::string&s){std::string o;json::dumpString(o,s);return o;}
static bool loadLibrary(const char*path,formats::Library&lib){formats::readPath(path,lib);return true;}
static int findPreset(const formats::Library&lib,const char*key){char*end;long k=std::strtol(key,&end,10);if(*key&&!*end){if(k>=0&&size_t(k)<lib.presets.size())return int(k);return -1;}
 for(size_t i=0;i<lib.presets.size();i++)if(lib.presets[i].name==key)return int(i);return -1;}
// Playable 725/714 values plus the engine verdict.
struct Verdict {bool ok=false;std::vector<float> values;std::string reason;};
static Verdict verdict(const formats::Preset&p,const EngineSetupOptions&o){Verdict v;if(!formats::playableValues(p,v.values,v.reason))return v;SetupStatus st;auto e=buildEngine(v.values.data(),int(v.values.size()),o,st);v.ok=st.ok;if(!st.ok)v.reason=st.text();return v;}
static bool parseSet(const char*arg,int&id,float&value){char*end;long k=std::strtol(arg,&end,10);if(*end!='=')return false;id=int(k);value=std::strtof(end+1,&end);return !*end&&id>=0&&id<725;}
static bool writeWav(const char*path,const std::vector<float>&interleaved,int rate){FILE*f=std::fopen(path,"wb");if(!f)return false;const uint32_t data=uint32_t(interleaved.size()*4);
 auto u32=[&](uint32_t v){std::fwrite(&v,4,1,f);};auto u16=[&](uint16_t v){std::fwrite(&v,2,1,f);};
 std::fwrite("RIFF",1,4,f);u32(36+data);std::fwrite("WAVEfmt ",1,8,f);u32(16);u16(3);u16(2);u32(uint32_t(rate));u32(uint32_t(rate)*8);u16(8);u16(32);std::fwrite("data",1,4,f);u32(data);
 std::fwrite(interleaved.data(),4,interleaved.size(),f);return std::fclose(f)==0;}
static int list(const char*path,bool asJson){formats::Library lib;loadLibrary(path,lib);EngineSetupOptions o;int ok=0;
 for(size_t i=0;i<lib.presets.size();i++){const auto&p=lib.presets[i];const Verdict v=verdict(p,o);ok+=v.ok;
  if(asJson)std::printf("{\"preset\":%zu,\"name\":%s,\"format\":%s,\"source\":%s,\"index\":%d,\"supported\":%s,\"reason\":%s,\"source_incomplete\":%s,\"warning\":%s}\n",i,jesc(p.name).c_str(),jesc(p.format).c_str(),jesc(p.source).c_str(),p.index,v.ok?"true":"false",jesc(v.reason).c_str(),p.incomplete?"true":"false",jesc(p.warnings.empty()?"":p.warnings.back()).c_str());
  else std::printf("%4zu  %-28s %-14s %s\n",i,p.name.c_str(),p.format.c_str(),v.ok?"supported":("unsupported: "+v.reason).c_str());}
 for(const auto&e:lib.errors){if(asJson)std::printf("{\"error\":%s,\"source\":%s,\"index\":%d}\n",jesc(e.error).c_str(),jesc(e.source).c_str(),e.index);else std::printf("   -  error in %s%s: %s\n",e.source.c_str(),e.index>=0?(" #"+std::to_string(e.index)).c_str():"",e.error.c_str());}
 if(!asJson)std::printf("%d of %zu presets supported, %zu read errors\n",ok,lib.presets.size(),lib.errors.size());return 0;}
static int params(const char*path,const char*key){formats::Library lib;loadLibrary(path,lib);const int k=findPreset(lib,key);if(k<0){std::fprintf(stderr,"no preset %s\n",key);return 2;}
 const auto&p=lib.presets[size_t(k)];std::vector<float> values;std::string reason;
 if(formats::playableValues(p,values,reason)){
  for(size_t i=0;i<values.size();i++)std::printf("%3zu %-16s %.9g\n",i,schema::parameters[i].name,double(values[i]));
 }else{
  for(size_t i=0;i<p.values.size();i++){if(p.nameKeyed&&!p.present[i])continue;std::printf("%3zu %-16s %.9g\n",i,schema::parameters[i].name,double(p.values[i]));}
  for(int k=0;k<3;k++)if(p.sbfPerformanceMask&(1u<<k))std::printf("%3d %-16s %.9g\n",722+k,schema::parameters[722+k].name,double(p.sbfPerformance[k]));
  std::fprintf(stderr,"note: effective settings unavailable: %s\n",reason.c_str());
 }
 for(const auto&warning:p.warnings)std::fprintf(stderr,"warning: %s\n",warning.c_str());return 0;}

int main(int argc,char**argv){
 if(argc<3){std::fprintf(stderr,"usage: sintez list|params|render|save FILE ...\n");return 2;}
 const std::string cmd=argv[1];const char*file=argv[2];
 if(cmd=="list")return list(file,argc>3&&!std::strcmp(argv[3],"--json"));
 if(cmd=="params"&&argc>=4)return params(file,argv[3]);
 if((cmd=="render"||cmd=="save")&&argc>=5){
  formats::Library lib;loadLibrary(file,lib);const int k=findPreset(lib,argv[3]);if(k<0){std::fprintf(stderr,"no preset %s in %s\n",argv[3],file);return 2;}
  const char*outPath=argv[4];std::vector<int> notes={57,64,69};double seconds=4,release=3;int rate=48000,velocity=100;std::vector<std::pair<int,float>> sets;std::vector<std::pair<int,double>> switches;std::string noteList;long framesOverride=-1;double bpm=120;int warmBlocks=1; /* the startup callback of a cold load (no note-on allowed) */std::string newName=lib.presets[size_t(k)].name;
  for(int i=5;i<argc;i++){const std::string a=argv[i];auto next=[&]()->const char*{if(i+1>=argc){std::fprintf(stderr,"missing value for %s\n",a.c_str());std::exit(2);}return argv[++i];};
   if(a=="--notes"){notes.clear();std::string s=next();size_t p=0;while(p<s.size()){notes.push_back(std::atoi(s.c_str()+p));p=s.find(',',p);if(p==std::string::npos)break;p++;}}
   else if(a=="--seconds")seconds=std::atof(next());else if(a=="--release")release=std::atof(next());else if(a=="--rate")rate=std::atoi(next());else if(a=="--velocity")velocity=std::atoi(next());
   else if(a=="--name")newName=next();else if(a=="--note-list")noteList=next();else if(a=="--frames")framesOverride=std::atol(next());else if(a=="--warm")warmBlocks=std::atoi(next());else if(a=="--bpm")bpm=std::atof(next());
   else if(a=="--set"){int id;float v;if(!parseSet(next(),id,v)){std::fprintf(stderr,"bad --set (ID=VALUE)\n");return 2;}sets.push_back({id,v});}
   else if(a=="--switch"){std::string s=next();size_t at=s.find('@');if(at==std::string::npos){std::fprintf(stderr,"bad --switch (PRESET@SECONDS)\n");return 2;}const int t=findPreset(lib,s.substr(0,at).c_str());if(t<0){std::fprintf(stderr,"no preset %s\n",s.substr(0,at).c_str());return 2;}switches.push_back({t,std::atof(s.c_str()+at+1)});}
   else{std::fprintf(stderr,"unknown option %s\n",a.c_str());return 2;}}
  EngineSetupOptions o;o.sampleRate=float(rate);o.bpm=float(bpm);const auto&preset=lib.presets[size_t(k)];
  if(preset.sbfTailResolved)std::fprintf(stderr,"warning: %s\n",preset.warnings.back().c_str());
  if(cmd=="save"){std::vector<double> v;std::vector<uint8_t> integer;std::vector<int> defaulted;std::string err;
   if(preset.metadataOnly||preset.emptyPayload){std::fprintf(stderr,"cannot save: no sound parameters\n");return 3;}
   if(!formats::exportValues(preset,v,integer,&defaulted,err,true,true)){std::fprintf(stderr,"cannot save: %s\n",err.c_str());return 3;}
   for(auto&s:sets){if(!(s.second>=0&&s.second<=1)){std::fprintf(stderr,"value outside [0,1] for %d\n",s.first);return 2;}v[size_t(s.first)]=double(s.second);integer[size_t(s.first)]=0;}
   const auto fxp=formats::exportFxp(newName,v,&integer,preset.hasNativeState?&preset.nativeState:nullptr,&preset.metadata,err);if(fxp.empty()){std::fprintf(stderr,"cannot save: %s\n",err.c_str());return 3;}
   std::string path=outPath;const bool au=path.size()>9&&path.substr(path.size()-9)==".aupreset";FILE*f=std::fopen(outPath,"wb");if(!f){std::fprintf(stderr,"cannot write %s\n",outPath);return 2;}
   if(au){const std::string x=formats::exportAupreset(newName,fxp);std::fwrite(x.data(),1,x.size(),f);}else std::fwrite(fxp.data(),1,fxp.size(),f);std::fclose(f);
   if(!defaulted.empty())std::fprintf(stderr,"note: %zu newer parameters written with schema defaults (legacy %d-value source)\n",defaulted.size(),preset.declaredCount);
   std::printf("saved %s\n",outPath);return 0;}
  const Verdict v=verdict(preset,o);if(!v.ok){std::fprintf(stderr,"unsupported: %s\n",v.reason.c_str());return 3;}
  PlayerSession session(o);const SetupStatus st=session.load(v.values.data(),int(v.values.size()));if(!st.ok){std::fprintf(stderr,"unsupported: %s\n",st.text().c_str());return 3;}
  for(auto&s:sets){const auto e=session.setParameter(s.first,s.second);if(!e.accepted){std::fprintf(stderr,"edit %d refused: %s\n",s.first,e.reason.c_str());return 3;}}
  const long total=framesOverride>0?framesOverride:long((seconds+release)*rate),offAt=noteList.empty()?long(seconds*rate):-1;
  {float w[512];for(int i=0;i<warmBlocks;i++)if(!session.render(w,256,0,0)){std::fprintf(stderr,"warm-up failed\n");return 4;}}std::vector<float> audio;audio.reserve(size_t(total)*2);float block[512];size_t nextSwitch=0;
  for(long pos=0;pos<total;){const int n=int(std::min<long>(256,total-pos));
   if(noteList.empty()){if(pos==0)for(int nt:notes)session.midi(0x90,nt,velocity,0);}
   else{const char*l=noteList.c_str();while(*l){int fr,stt,nt,vl,used=0;if(std::sscanf(l,"%d:%d:%d:%d%n",&fr,&stt,&nt,&vl,&used)!=4){std::fprintf(stderr,"bad --note-list\n");return 2;}if(fr>=pos&&fr<pos+n)session.midi(stt,nt,vl,int(fr-pos));l+=used;if(*l==',')l++;}}
   if(offAt>=pos&&offAt<pos+n)for(int nt:notes)session.midi(0x80,nt,0,int(offAt-pos));
   while(nextSwitch<switches.size()&&long(switches[nextSwitch].second*rate)<pos+n){const Verdict t=verdict(lib.presets[size_t(switches[nextSwitch].first)],o);
    if(!t.ok)std::fprintf(stderr,"switch to %d refused: %s\n",switches[nextSwitch].first,t.reason.c_str());else{const auto r=session.selectPreset(t.values.data(),int(t.values.size()));if(!r.ok)std::fprintf(stderr,"switch refused: %s\n",r.reason.c_str());else if(!r.live)std::fprintf(stderr,"switch: %s\n",r.reason.c_str());}nextSwitch++;}
   if(!session.render(block,n,double(float(pos)/float(rate)),double(pos)/double(float(rate))*double(float(bpm))/60)){ /* host clock as the validation renderers compute it */std::fprintf(stderr,"render failed at frame %ld\n",pos);return 4;}audio.insert(audio.end(),block,block+2*n);pos+=n;}
  if(session.rejectedEdits())std::fprintf(stderr,"%u queued edits were refused by the engine\n",session.rejectedEdits());
  if(!writeWav(outPath,audio,rate)){std::fprintf(stderr,"cannot write %s\n",outPath);return 2;}std::printf("rendered %s: %.2f s, %d notes\n",outPath,double(total)/rate,int(notes.size()));return 0;}
 std::fprintf(stderr,"usage: sintez list|params|render|save FILE ...\n");return 2;}
