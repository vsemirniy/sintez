#pragma once
#include "sintez.hpp"

// Separate processors, never the active realtime player. No audio from these
// measurements is sent to the speakers. x axis matches the EQ frequency knob.
namespace plots {
using namespace spirebridge;
constexpr float tau=6.28318530718f;
constexpr int fftSize=4096;
using Frame=std::array<std::complex<float>,fftSize>;
inline void transform(Frame& fft){
    constexpr int n=fftSize;
    for(int i=1,j=0;i<n;i++){
        int b=n/2;for(;j&b;b>>=1)j^=b;j^=b;
        if(i<j)std::swap(fft[i],fft[j]);
    }
    for(int length=2;length<=n;length*=2){
        auto step=std::polar(1.f,-tau/length);
        for(int i=0;i<n;i+=length){
            std::complex<float> w(1,0);
            for(int j=0;j<length/2;j++){
                auto a=fft[i+j],b=w*fft[i+j+length/2];
                fft[i+j]=a+b;fft[i+j+length/2]=a-b;w*=step;
            }
        }
    }
}
template<class Process>
std::vector<float> response(Process process){
    constexpr int n=fftSize;
    Frame fft;
    for(int i=0;i<n;++i){
        float sample=process(i,i==0?.0625f:0.f);
        if(!std::isfinite(sample))return {};
        fft[i]=sample*16.f;
    }
    transform(fft);
    std::vector<float> db;
    for(int i=0;i<=180;i++){
        float f=440*std::exp2((119.f*i/180.f-53)/12.f);
        float k=std::min(n/2-1.f,f*n/48000);
        int j=int(k);
        float amp=std::abs(fft[j])*(1.f-(k-j))+std::abs(fft[j+1])*(k-j);
        if(!std::isfinite(amp))return {};
        db.push_back(std::clamp(20.f*std::log10(std::max(.0001f,amp)),-80.f,40.f));
    }
    return db;
}
inline std::vector<float> measure(const std::vector<float>&v){
    for(auto x:v)if(!std::isfinite(x)||x<0.f||x>1.f)return {};
    if(v.size()==9){
        EqualizerSettings s;
        for(int i=0;i<3;i++){s.frequency[i]=v[3*i];s.q[i]=v[3*i+1];s.gain[i]=v[3*i+2];}
        Equalizer eq;
        if(!eq.configure(s))return {};
        return response([&](int,float x){float y=x;eq.process(x,y);return x;});
    }
    if(v.size()==4){
        RoutedFilter f{int(v[0]*999.98999f),int(v[1]*999.98999f),v[2],v[3]};
        if(f.type>6||f.mode>5)return {};
        auto filter=std::make_unique<FilterRouting>();
        if(!filter->configure(f,{},1,0.f))return {};
        filter->reset();filter->beginBlock(256);
        return response([&](int i,float x){
            float l,r;filter->process({x,x,0,0},l,r,i==0,true,i%256);return l;
        });
    }
    if(v.size()==1){
        // Steady sine response of X-Comp alone. Dots correspond to dBFS input.
        std::vector<float> db;
        for(int j=0;j<=16;j++){
            if(v[0]==0){db.push_back(-64.f+4*j);continue;} // hard bypass
            XComp comp;
            if(!comp.prepare(48000))return {};
            comp.control=v[0];
            float gain=std::pow(10.f,(-64+4*j)/20.f);
            double sum=0;
            for(int i=0;i<3840;i++){
                float l=gain*std::sin(tau*(i%48)/48.f),r=l;
                comp.process(l,r);if(i>=2880)sum+=l*l;
            }
            if(!std::isfinite(sum))return {};
            db.push_back(float(10*std::log10(std::max(1e-10,sum/480.))));
        }
        return db;
    }
    return {};
}
}
