#pragma once
#include "DistrhoPlugin.hpp"
#include "Adapters.hpp"
#include <mutex>
#include <map>
#include <set>
#include <sstream>
#include <iomanip>
START_NAMESPACE_DISTRHO
using Values=std::vector<float>;
using J=json::Value;
using Text=std::string;
inline const J& field(const J& j,const char* k){static const J empty;auto p=j.get(k);return p?*p:empty;}
inline Text quote(const Text& s){Text o;json::dumpString(o,s);return o;}
inline Text numbers(const Values& v){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(9)<<'[';
    bool sep=false;for(float f:v){if(sep)s<<',';sep=true;s<<(std::isfinite(f)?f:0);}s<<']';return s.str();
}
inline Values decode(const J& j){
    Values v;for(auto& x:field(j,"v").items){
        if(!x.isNumber()||!std::isfinite(x.number())||x.number()<0||x.number()>1)return {};
        v.push_back(float(x.number()));
    }
    if(v.size()!=714&&v.size()!=725)return {};
    return v;
}
// Order and parameter symbols are part of the project format. Append only.
inline const std::vector<int>& automation(){
    static const std::vector<int> list=[]{
        std::vector<int> ids{9,5,8,103,104,107,108,111,112,714,715,716,717};
        auto add=[&](int a,int b){for(int i=a;i<=b;i++)ids.push_back(i);};
        add(12,20);
        for(int i=0;i<4;i++){
            for(int j:{28,29,30,31,33,34,35,38,39,43})ids.push_back(j+19*i);
            add(113+16*i,118+16*i);
            for(int j:{177,179,182,183,185,186})ids.push_back(j+16*i);
        }
        add(243,248);add(251,256);ids.push_back(258);add(260,268);add(273,278);
        ids.push_back(281);add(283,287);return ids;
    }();
    return list;
}
struct Display: Spectrum {
    scope::Tap tap;
    std::atomic<float> peaks[2]{};
    std::atomic<uint64_t> frame{0};
    std::atomic<bool> visible{false};
    SpscQueue<RealtimePlayer::Midi,1024> fromHost,toHost;
};
class Synth final:public Plugin {
    using Slot=RealtimePlayer::Slot;
    Slot* current=nullptr;
    std::atomic<Slot*> next{nullptr};
    SpscQueue<Slot*,64> retired;
    std::atomic<float> values[725]{};
    mutable std::mutex editor;
    Text name="Init";
    int count=725;
    double phase=0,ppq=0,bpm=120;
    uint64_t position=0;
    // Causal 48-tap resampling with the exact latency reported to the host.
    static constexpr int taps=48,phases=512,keep=64;
    float history[2][keep]{},kernel[phases][taps]{};
    double delay=0,ratio=1;
    void sampleRateChanged(double)override;
    int held[128]{};
    std::atomic<bool> stop{false};
    void collect(){Slot* p;while(retired.pop(p))delete p;}
    void event(int,int,int,int);
    const char* getLabel()const override{return "SINTEZ";}
    const char* getMaker()const override{return "SINTEZ";}
    const char* getLicense()const override{return "MIT";}
    uint32_t getVersion()const override{return 0x10200;}
    void initParameter(uint32_t,Parameter&) override;
    float getParameterValue(uint32_t i)const override{return read(automation()[i]);}
    void setParameterValue(uint32_t i,float v)override{
        if(i<automation().size()&&std::isfinite(v))values[automation()[i]].store(std::clamp(v,0.f,1.f));
    }
    void initState(uint32_t,State& s)override{s.key="patch";s.label="Sound";s.defaultValue=patch().c_str();}
    String getState(const char*)const override{return String(patch().c_str());}
    void setState(const char*,const char*)override;
    void activate()override{phase=ppq=0;position=0;stop=true;for(auto& a:history)std::fill_n(a,keep,0.f);}
    void run(const float**,float**,uint32_t,const MidiEvent*,uint32_t)override;
public:
    // Owned by this instance. Only the editor accesses library data.
    std::vector<formats::Preset> patches;
    std::set<Text> paths;
    Text catalog,prefs="{}";
    Display display;
    std::atomic<uint32_t> restored{0};
    Synth();
    ~Synth()override{collect();delete current;delete next.load();}
    Text patch()const;
    float read(int id)const{return values[id].load(std::memory_order_relaxed);}
    Text change(const Values&,const Text&,bool);
    void panic(){stop=true;}
};
END_NAMESPACE_DISTRHO
