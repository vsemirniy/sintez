#include "sintez.hpp"
// SINTEZ real-time player for macOS (stage 7): default audio output (CoreAudio) + every MIDI source (CoreMIDI),
// commands on the terminal. Uses engine/include/realtime_player.h (no allocation or lock on the audio thread).
//   sintez_live FILE [PRESET] [--rate 48000] [--smoke SECONDS] [--mute]
// Commands: list | select PRESET | set ID VALUE | note NOTE [VELOCITY] | off NOTE | save PATH | stats | quit
// --smoke: plays a chord for SECONDS without the terminal and prints callback statistics (for automated checks).


#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
using namespace spirebridge;
struct Host {
 RealtimePlayer*player=nullptr;double rate=48000;std::atomic<unsigned long long> frames{0};std::atomic<unsigned long long> callbacks{0},overruns{0};
 std::atomic<double> worstFraction{0};float block[512]{};bool mute=false;
};
static OSStatus renderCallback(void*ref,AudioUnitRenderActionFlags*,const AudioTimeStamp*,UInt32,UInt32 frames,AudioBufferList*io){
 Host&h=*static_cast<Host*>(ref);const auto start=std::chrono::steady_clock::now();
 float*l=static_cast<float*>(io->mBuffers[0].mData);float*r=io->mNumberBuffers>1?static_cast<float*>(io->mBuffers[1].mData):nullptr;const bool interleaved=io->mNumberBuffers==1;
 UInt32 done=0;while(done<frames){const int n=int(std::min<UInt32>(256,frames-done));const unsigned long long pos=h.frames.load(std::memory_order_relaxed);
  h.player->render(h.block,n,double(pos)/h.rate,double(pos)/h.rate*2.0);
  if(h.mute)for(int i=0;i<2*n;i++)h.block[i]=0;
  for(int i=0;i<n;i++){if(interleaved){l[2*(done+UInt32(i))]=h.block[2*i];l[2*(done+UInt32(i))+1]=h.block[2*i+1];}else{l[done+UInt32(i)]=h.block[2*i];if(r)r[done+UInt32(i)]=h.block[2*i+1];}}
  h.frames.store(pos+UInt64(n),std::memory_order_relaxed);done+=UInt32(n);}
 const double used=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count(),budget=double(frames)/h.rate;
 if(used>budget)h.overruns.fetch_add(1);double w=h.worstFraction.load();while(used/budget>w&&!h.worstFraction.compare_exchange_weak(w,used/budget)){}
 h.callbacks.fetch_add(1);return noErr;}
static void midiRead(const MIDIPacketList*list,void*ref,void*){auto*p=static_cast<RealtimePlayer*>(ref);const MIDIPacket*pk=&list->packet[0];
 for(UInt32 k=0;k<list->numPackets;k++){for(UInt16 i=0;i+2<pk->length||(i<pk->length&&(pk->data[i]&0xF0)==0xD0);){const uint8_t st=pk->data[i];if(st<0x80){i++;continue;}const uint8_t kind=st&0xF0;
   if(kind==0xC0||kind==0xD0){if(i+1<pk->length)p->midi(kind,pk->data[i+1],0);i+=2;continue;}if(kind==0xF0){i++;continue;}if(i+2<pk->length)p->midi(kind,pk->data[i+1],pk->data[i+2]);i+=3;}
  pk=MIDIPacketNext(pk);}}
static bool selectPreset(RealtimePlayer&player,const formats::Library&lib,int k,std::string&msg){if(k<0||size_t(k)>=lib.presets.size()){msg="no such preset";return false;}
 std::vector<float> v;std::string why;if(!formats::playableValues(lib.presets[size_t(k)],v,why)){msg="unsupported: "+why;return false;}
 const auto r=player.selectPreset(v.data(),int(v.size()));msg=r.ok?(r.live?"selected (live change)":"selected ("+r.reason+")"):"unsupported: "+r.reason;return r.ok;}
int main(int argc,char**argv){
 if(argc<2){std::fprintf(stderr,"usage: sintez_live FILE [PRESET] [--rate 48000] [--smoke SECONDS]\n");return 2;}
 formats::Library lib;formats::readPath(argv[1],lib);if(lib.presets.empty()){std::fprintf(stderr,"no presets in %s\n",argv[1]);return 2;}
 int first=0;double rate=48000,smoke=-1;Host host;for(int i=2;i<argc;i++){const std::string a=argv[i];if(a=="--rate"&&i+1<argc)rate=std::atof(argv[++i]);else if(a=="--smoke"&&i+1<argc)smoke=std::atof(argv[++i]);else if(a=="--mute")host.mute=true;else first=std::atoi(argv[i]);}
 EngineSetupOptions o;o.sampleRate=float(rate);RealtimePlayer player(o);host.player=&player;host.rate=rate;
 {std::vector<float> v;std::string why;if(!formats::playableValues(lib.presets[size_t(first)],v,why)){std::fprintf(stderr,"preset %d unsupported: %s\n",first,why.c_str());return 3;}
  const auto st=player.load(v.data(),int(v.size()));if(!st.ok){std::fprintf(stderr,"preset %d unsupported: %s\n",first,st.text().c_str());return 3;}}
 AudioComponentDescription desc{kAudioUnitType_Output,kAudioUnitSubType_DefaultOutput,kAudioUnitManufacturer_Apple,0,0};AudioComponent comp=AudioComponentFindNext(nullptr,&desc);AudioUnit unit;
 if(!comp||AudioComponentInstanceNew(comp,&unit)){std::fprintf(stderr,"no default audio output\n");return 4;}
 AudioStreamBasicDescription fmt{};fmt.mSampleRate=rate;fmt.mFormatID=kAudioFormatLinearPCM;fmt.mFormatFlags=kAudioFormatFlagIsFloat|kAudioFormatFlagIsPacked|kAudioFormatFlagIsNonInterleaved;fmt.mChannelsPerFrame=2;fmt.mBitsPerChannel=32;fmt.mBytesPerFrame=4;fmt.mFramesPerPacket=1;fmt.mBytesPerPacket=4;
 AURenderCallbackStruct cb{renderCallback,&host};
 if(AudioUnitSetProperty(unit,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Input,0,&fmt,sizeof fmt)||AudioUnitSetProperty(unit,kAudioUnitProperty_SetRenderCallback,kAudioUnitScope_Input,0,&cb,sizeof cb)||AudioUnitInitialize(unit)){std::fprintf(stderr,"audio output setup failed\n");return 4;}
 MIDIClientRef client=0;MIDIPortRef port=0;if(MIDIClientCreate(CFSTR("SINTEZ"),nullptr,nullptr,&client)==noErr&&MIDIInputPortCreate(client,CFSTR("in"),midiRead,&player,&port)==noErr)for(ItemCount i=0;i<MIDIGetNumberOfSources();i++)MIDIPortConnectSource(port,MIDIGetSource(i),nullptr);
 if(AudioOutputUnitStart(unit)){std::fprintf(stderr,"audio start failed\n");return 4;}
 std::printf("playing %s [%d] at %.0f Hz; %lu MIDI sources\n",lib.presets[size_t(first)].name.c_str(),first,rate,(unsigned long)MIDIGetNumberOfSources());
 if(smoke>0){player.midi(0x90,57,100);player.midi(0x90,64,100);player.midi(0x90,69,100);const auto t0=std::chrono::steady_clock::now();int changes=0;
  while(std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count()<smoke){std::this_thread::sleep_for(std::chrono::milliseconds(100));player.setParameter(103,float(changes%10)/10.f);
   if(++changes%10==0){std::string m;selectPreset(player,lib,(first+changes/10)%int(std::min<size_t>(lib.presets.size(),8)),m);}player.collect();}
  AudioOutputUnitStop(unit);AudioUnitUninitialize(unit);AudioComponentInstanceDispose(unit);player.collect();
  std::printf("smoke: %llu callbacks, %llu frames, %llu overruns, worst callback %.1f%% of its budget, %u fallbacks, %u refused queued edits, %u dropped MIDI\n",host.callbacks.load(),host.frames.load(),host.overruns.load(),100*host.worstFraction.load(),player.fallbacks(),player.rejectedEdits(),player.droppedMidi());
  return host.callbacks.load()>0?0:5;}
 std::string line;std::printf("> ");std::fflush(stdout);
 while(std::getline(std::cin,line)){std::istringstream in(line);std::string c;in>>c;
  if(c=="quit"||c=="q")break;
  else if(c=="list")for(size_t i=0;i<lib.presets.size();i++)std::printf("%4zu %s\n",i,lib.presets[i].name.c_str());
  else if(c=="select"){int k;in>>k;std::string m;selectPreset(player,lib,k,m);std::printf("%s\n",m.c_str());}
  else if(c=="set"){int id;float v;in>>id>>v;const auto e=player.setParameter(id,v);std::printf("%s\n",e.accepted?"ok":("refused: "+e.reason).c_str());}
  else if(c=="note"){int n,v=100;in>>n;if(!(in>>v))v=100;player.midi(0x90,n,v);}
  else if(c=="off"){int n;in>>n;player.midi(0x80,n,0);}
  else if(c=="save"){std::string path;in>>path;const int count=player.parameterCount();std::vector<double> v(725);for(int i=0;i<725;i++)v[size_t(i)]=i<count?double(player.parameters()[i]):schema::parameters[i].defaultNormalized; /* legacy 714: schema defaults */std::string err;const auto fxp=formats::exportFxp("SINTEZ edit",v,nullptr,nullptr,nullptr,err);
   FILE*f=fxp.empty()?nullptr:std::fopen(path.c_str(),"wb");if(f){std::fwrite(fxp.data(),1,fxp.size(),f);std::fclose(f);std::printf("saved %s\n",path.c_str());}else std::printf("save failed %s\n",err.c_str());}
  else if(c=="stats")std::printf("%llu callbacks, %llu overruns, worst %.1f%%\n",host.callbacks.load(),host.overruns.load(),100*host.worstFraction.load());
  else if(!c.empty())std::printf("commands: list | select N | set ID VALUE | note N [VEL] | off N | save PATH | stats | quit\n");
  player.collect();std::printf("> ");std::fflush(stdout);}
 AudioOutputUnitStop(unit);AudioUnitUninitialize(unit);AudioComponentInstanceDispose(unit);if(port)MIDIPortDispose(port);if(client)MIDIClientDispose(client);return 0;}
