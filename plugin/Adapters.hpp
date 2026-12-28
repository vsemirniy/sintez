#pragma once
#include "sintez.hpp"

// Desktop display adapter for sintez.hpp. The engine
// exposes per-voice signals but RealtimePlayer hides its active slot. Bind
// typed member pointers at compile time (C++ [temp.explicit]). No offsets,
// header patches, const casts, or engine pointers crossing thread boundaries.
namespace scope {
using namespace spirebridge;
template<class Tag,typename Tag::Type Member> struct Bind {
    friend typename Tag::Type read(Tag){return Member;}
};
struct Current {using Type=std::atomic<RealtimePlayer::Slot*> RealtimePlayer::*;friend Type read(Current);};
struct Sources {using Type=MatrixSources (VoiceEngine::*)[17];friend Type read(Sources);};
struct Routes {using Type=PreparedMatrix VoiceEngine::*;friend Type read(Routes);};
template struct Bind<Current,&RealtimePlayer::current_>;
template struct Bind<Sources,&VoiceEngine::voiceExternal>;
template struct Bind<Routes,&VoiceEngine::matrix>;

constexpr int size=4096,points=370;
struct Sample {
    std::array<float,size> data{};
    int osc=-1,count=0;
    float midi=60;
    std::array<float,725> offset{};
};
struct Tap {
    std::atomic<int> selected{0};
    std::atomic<bool> ready{false};
    Sample sample;
    std::array<float,size> ring{};
    int head=0,used=0,lastLane=-1,lastOsc=-1;
    const RealtimePlayer::Slot* lastSlot=nullptr; // identity only on callback thread
    // Called ONLY just after a successful render, while the callback owns
    // current_. Borrowed engine buffers expire at the next render.
    void capture(const RealtimePlayer& player,int frames){
        const auto* slot=(player.*read(Current{})).load(std::memory_order_relaxed);
        captureSlot(slot,frames);
    }
    void captureSlot(const RealtimePlayer::Slot* slot,int frames){
        if(!slot)return;
        if(lastSlot!=slot){lastSlot=slot;used=head=0;}
        auto& e=*slot->engine;
        int lane=16,osc=selected.load(std::memory_order_relaxed);
        if(e.isPolyMode()){
            float best=-1;
            for(int i=0;i<16;++i){
                if(e.allocationState(i).note<0)continue;
                float gain=e.envelopeBuffer(i,0)[frames-1];
                if(gain>best){lane=i;best=gain;}
            }
        }
        const float* p=slot->control.parameters();
        const int base=25+19*osc;
        const bool active=(!e.isPolyMode()||lane!=16)&&p[21+osc]>0&&p[438+osc]<.5f;
        if(!active||lane!=lastLane||osc!=lastOsc)used=head=0;
        lastLane=lane;lastOsc=osc;
        if(active){
            auto* in=e.voice(lane).oscillatorSource(osc);
            for(int i=0;i<frames;i++){ring[head]=in[i];head=(head+1)%size;}
            used=std::min(size,used+frames);
        }
        if(ready.load(std::memory_order_acquire))return;
        sample.osc=osc;sample.count=used;
        const int n=std::min(head,used);
        std::copy_n(ring.end()-(used-n),used-n,sample.data.begin());
        std::copy_n(ring.begin()+head-n,n,sample.data.begin()+used-n);
        float tune=0;oscillatorTuning(p[base+1],p[base+2],p[base+3],tune);
        sample.midi=oscillatorPitchInput(e.control(lane)[frames-1].pitch,p[base+17]>.5f)*127+tune;
        sample.offset.fill(0);
        const auto& matrix=e.*read(Routes{});
        const auto& sources=e.*read(Sources{});
        // Read a block-rate indication. Never write these values back to the patch.
        for(int target=1;target<=221;target++){
            int id=matrix_parameter[target];
            if(id<0||id>=slot->count||!matrix.count(target))continue;
            auto src=sources[target>=110&&target<=154?16:lane];
            src.frames=frames;
            float out=0;
            if(evaluateModulationScalar(p[id],matrix_curve_type[target],matrix.routes(target),
                matrix.count(target),src,out)&&std::isfinite(out))sample.offset[id]=out-p[id];
        }
        ready.store(true,std::memory_order_release);
    }
};

// Trigger near the steepest edge of the last three nominal periods. Keep
// transients and discontinuities intact, including sharp saw/PWM edges.
inline std::vector<float> trace(const Sample& s,const std::vector<float>& previous={}){
    int n=s.count;
    if(n<32||!std::isfinite(s.midi))return {};
    const float period=std::clamp(48000.f/(440.f*std::exp2((s.midi-69)/12)),5.f,(n-2)/3.f);
    int end=n-2-int(2*period),start=std::max(0,end-int(period));
    float edge=-1,peak=0;
    int at=start;
    for(int i=start;i<=end;i++){
        float delta=std::abs(s.data[i+1]-s.data[i]);
        if(delta>edge){at=i;edge=delta;}
    }
    at=std::max(0,at-int(.12f*period));
    // A sine has two near-identical slopes. Without phase locking it can
    // flip by half a period on alternate frames. Find the best matching
    // window without averaging samples or blurring narrow transients.
    if(previous.size()==points+1){
        float best=0;
        auto score=[&](int origin){
            float product=0,power=0;
            for(int i=0;i<points;i+=6){
                float x=s.data[origin+int(2*period*i/points)];
                product+=x*previous[i];power+=x*x;
            }
            float similarity=product/std::sqrt(power+1.e-10f);
            if(similarity>best){best=similarity;at=origin;}
        };
        int stride=std::max(1,(end-start)/48);
        for(int i=start;i<=end;i+=stride)score(i);
        const int center=at;
        for(int i=std::max(start,center-stride);i<=std::min(end,center+stride);i++)score(i);
    }
    std::vector<float> values(points+1);
    for(int i=0;i<=points;i++){
        float x=at+2*period*i/points;
        int j=std::min(n-2,int(x));
        float v=s.data[j]+(s.data[j+1]-s.data[j])*(x-j);
        if(!std::isfinite(v))return {};
        values[i]=v;peak=std::max(peak,std::abs(v));
    }
    if(peak<1.e-6f)return {};
    for(float& x:values)x/=peak;
    return values;
}

// Idle inspection uses the engine's own source generator, independent of
// the live patch. Only copy the selected oscillator, including its unison.
inline std::vector<float> reference(const std::vector<float>&v,int osc){
    if(osc<0||osc>3||v.size()<714)return {};
    std::vector<float> p;
    for(auto& k:schema::parameters)p.push_back(k.defaultNormalized);
    p[0]=0;p[21]=1;p[22]=p[23]=p[24]=0;
    std::copy_n(v.begin()+25+19*osc,19,p.begin()+25);
    EngineSetupOptions opts;opts.editable=false;opts.nativeStartup=false;
    SetupStatus st;
    auto e=buildEngine(p.data(),725,opts,st);
    if(!e)return {};
    Sample s;float tune=0;
    oscillatorTuning(p[26],p[27],p[28],tune);
    s.midi=(p[42]>.5f?60:48)+tune;
    std::array<float,512> scratch{};
    for(int i=-2;i<size/256;i++){
        if(i==-1&&!e->enqueue(144,60,99,0))return {};
        if(!e->render(scratch.data(),256,(i+2)*256.f/48000,p.data(),725))return {};
        if(i>=0)std::copy_n(e->voice(16).oscillatorSource(0),256,s.data.begin()+256*i);
    }
    s.count=size;return trace(s);
}
}


#include "Analysis.hpp"
using namespace spirebridge;
struct Spectrum {
    static constexpr int N=plots::fftSize, points=384;
    std::array<float,N> ring{},spectrumInput{},window{};
    std::array<float,points+1> edges{};
    std::atomic<bool> spectrumReady{false};
    int head=0;
    void publishSpectrum(){
        if(spectrumReady.load(std::memory_order_acquire))return;
        auto it=std::copy(ring.begin()+head,ring.end(),spectrumInput.begin());
        std::copy(ring.begin(),ring.begin()+head,it);
        spectrumReady.store(true,std::memory_order_release);
    }
    bool spectrum(std::array<float,points>& output,bool audible){
        if(!spectrumReady.load(std::memory_order_acquire))return false;
        plots::Frame f;
        if(audible)for(int i=0;i<N;i++)f[i]=spectrumInput[i]*window[i];
        spectrumReady.store(false,std::memory_order_release);
        if(!audible)return false;
        plots::transform(f);
        // Interpolate low bins on the same log axis as the filter display.
        // Preserve narrow treble peaks instead of skipping bins during reduction.
        auto amp=[&](float x){
            const int j=int(x);
            return std::abs(f[j])*(1.f-(x-j))+std::abs(f[j+1])*(x-j);
        };
        for(int i=0;i<points;i++){
            const float lo=edges[i],hi=edges[i+1];
            float peak=amp((lo+hi)*.5f);
            for(int j=int(lo)+1;j<=int(hi);j++)peak=std::max(peak,std::abs(f[j]));
            output[i]=std::clamp(1.f+20.f*std::log10(std::max(peak*(4.f/N),1.e-6f))/84.f,0.f,1.f);
        }
        return true;
    }
    Spectrum(){ constexpr double rate=48000;
        for(int i=0;i<N;i++)window[i]=.5f-.5f*std::cos(plots::tau*i/N);
        for(int i=0;i<=points;i++)edges[i]=std::min(N/2-1.,440.*std::exp2((119.*i/points-53.)/12.)*N/rate);
    }
};
inline std::vector<float> initialVoice(){
    std::vector<float> v;
    for(auto &k:schema::parameters)v.push_back(float(k.defaultNormalized));
    return v;
}
