#include "Synth.hpp"
START_NAMESPACE_DISTRHO
Synth::Synth():Plugin(uint32_t(automation().size()),0,1){
    sampleRateChanged(getSampleRate());
    change(initialVoice(),"Init",true);
}
void Synth::sampleRateChanged(double rate){
    ratio=48000./std::clamp(rate,8000.,768000.);
    const unsigned latency=ratio==1?0:unsigned(std::ceil((taps/2)/ratio));
    setLatency(latency);delay=latency*ratio;phase=0;
    for(auto& h:history)std::fill_n(h,keep,0.f);
    if(!latency)return;
    const double cutoff=.95/std::max(1.,ratio),pi=3.141592653589793;
    for(int p=0;p<phases;p++){
        double norm=0;
        for(int k=0;k<taps;k++){
            double x=k-(taps/2-1)-double(p)/phases;
            double a=pi*x/(taps/2);
            double w=.42+.5*std::cos(a)+.08*std::cos(2*a);
            double y=x==0?cutoff:std::sin(pi*x*cutoff)/(pi*x);
            norm+=(kernel[p][k]=float(w*y));
        }
        for(auto& v:kernel[p])v/=norm;
    }
}
void Synth::initParameter(uint32_t i,Parameter& p){
    int id=automation()[i];
    p.hints=kParameterIsAutomatable;
    p.symbol=("p"+std::to_string(id)).c_str();
    p.name=schema::parameters[id].name;
    p.ranges.min=0;p.ranges.max=1;p.ranges.def=schema::parameters[id].defaultNormalized;
}
Text Synth::patch()const{
    std::lock_guard<std::mutex> guard(editor);
    Values v(count);for(int i=0;i<count;i++)v[i]=read(i);
    return "{\"name\":"+quote(name)+",\"v\":"+numbers(v)+"}";
}
void Synth::setState(const char* key,const char* data){
    if(!key||std::strcmp(key,"patch")||!data)return;
    J j;if(!json::Parser().parse(data,std::strlen(data),j))return;
    // Restoring a host snapshot with only continuous edits can reuse the prepared slot.
    if(change(decode(j),field(j,"name").s,false).empty())++restored;
}
Text Synth::change(const Values& v,const Text& label,bool replace){
    if(v.size()!=725&&v.size()!=714)return "Invalid sound";
    std::lock_guard<std::mutex> guard(editor);collect();
    bool cold=replace||v.size()!=count;
    for(int id=0;!cold&&id<count;id++)if(read(id)!=v[id]){
        auto& a=automation();
        cold=std::find(a.begin(),a.end(),id)==a.end();
    }
    std::unique_ptr<Slot> fresh;
    if(cold){
        fresh=std::make_unique<Slot>();SetupStatus st;
        fresh->engine=buildEngine(v.data(),int(v.size()),EngineSetupOptions{},st);
        if(!fresh->engine)return st.text();
        fresh->count=int(v.size());
        if(!fresh->control.prepare(v.data(),fresh->count))return "Parameter out of range";
        float silent[512]{};
        if(!fresh->engine->render(silent,256,0,fresh->control.parameters(),fresh->count))return "Startup failed";
    }
    name=label;count=int(v.size());
    for(int i=0;i<725;i++)values[i].store(i<count?v[i]:0);
    if(fresh)delete next.exchange(fresh.release());
    return {};
}
void Synth::event(int s,int a,int b,int offset){
    s&=240;a&=127;b&=127;
    if(s==176&&(a==120||a==123)){
        current->engine->enqueue(176,64,0,offset);
        for(int i=0;i<128;i++)if(held[i])event(128,i,0,offset);
        return;
    }
    if(s==128||s==144)held[a]=s==144?b:0;
    if(s==128||s==144||s==176||s==208||s==224)current->engine->enqueue(s,a,b,offset);
}
void Synth::run(const float**,float** out,uint32_t frames,const MidiEvent* midi,uint32_t total){
    if(!frames)return;
    bool reset=stop.exchange(false);
    bool sw=false;
    if(auto p=next.exchange(nullptr)){
        if(current)retired.push(current);
        current=p;sw=true;
    }
    if(!current){for(int c=0;c<2;c++)std::fill_n(out[c],frames,0.f);return;}
    auto& e=*current->engine;auto& ctrl=current->control;
    if(reset)event(176,123,0,0);
    if(sw)for(int i=0;i<128;i++)if(held[i])event(144,i,held[i],0);
    const auto& t=getTimePosition();
    double tempo=t.bbt.valid?t.bbt.beatsPerMinute:bpm;
    if(!(tempo>=1&&tempo<=1000))tempo=120;
    if(sw||tempo!=bpm){bpm=tempo;e.setHostTempo(float(bpm));}
    if(t.playing&&t.bbt.valid&&t.bbt.ticksPerBeat>0)
        ppq=(t.bbt.barStartTick+t.bbt.tick)/t.bbt.ticksPerBeat+t.bbt.beat-1;
    for(int id:automation())if(id<current->count){
        float v=read(id);if(v!=ctrl.parameters()[id])ctrl.enqueue(id,v);
    }
    for(unsigned batch=0;batch<6;batch++){
        auto r=ctrl.applyPending(e);if(r.applied+r.rejected<ParameterControl::maxPerBlock)break;
    }
    RealtimePlayer::Midi msg;
    while(display.toHost.pop(msg))event(msg.status,msg.data1,msg.data2,0);

    const unsigned limit=std::max(1,int(255/ratio));
    const bool visible=display.visible.load();
    float peaks[2]{};
    unsigned k=0;
    for(unsigned offset=0;offset<frames;){
        unsigned n=std::min(frames-offset,limit);
        double end=phase+n*ratio;int m=int(end);
        while(k<total&&midi[k].frame<offset+n){
            auto& x=midi[k++];if(x.size<2||x.size>3)continue;
            int s=x.data[0],a=x.data[1],b=x.size>2?x.data[2]:0;
            event(s,a,b,std::clamp(int(phase+(double(x.frame)-offset)*ratio),0,std::max(0,m-1)));
            if(visible)display.fromHost.push({s,a,b,0});
        }
        float buf[512]{};
        if(m){
            e.setStepperHostPosition(ppq);
            if(!e.render(buf,m,float(position/48000.),ctrl.parameters(),current->count))std::fill_n(buf,m*2,0.f);
            if(visible){
                display.tap.captureSlot(current,m);
                for(int i=0;i<m;i++){
                    display.ring[display.head]=(buf[2*i]+buf[2*i+1])*.5f;
                    display.head=(display.head+1)%Display::N;
                }
            }
            position+=m;ppq+=m*bpm/2880000.;
        }
        for(int c=0;c<2;c++){
            float src[keep+256];
            if(ratio!=1){
                std::copy_n(history[c],keep,src);
                for(int i=0;i<m;i++)src[keep+i]=buf[2*i+c];
            }
            for(unsigned i=0;i<n;i++){
                float y=0;
                if(ratio==1)y=buf[2*i+c];
                else{
                    double x=phase+i*ratio-delay;
                    int j=int(std::floor(x));
                    int p=std::clamp(int((x-j)*phases),0,phases-1);
                    const float* b=src+keep+j-(taps/2-1);
                    for(int t=0;t<taps;t++)y+=b[t]*kernel[p][t];
                }
                out[c][offset+i]=std::isfinite(y)?y:0;
                if(visible)peaks[c]=std::max(peaks[c],std::abs(y));
            }
            if(ratio!=1)std::copy_n(src+m,keep,history[c]);
        }
        offset+=n;phase=end-m;
    }
    if(visible){
        display.frame=position;display.publishSpectrum();
        for(int c=0;c<2;c++)if(peaks[c]>display.peaks[c])display.peaks[c]=peaks[c];
    }
}
Plugin* createPlugin(){return new Synth;}
END_NAMESPACE_DISTRHO
