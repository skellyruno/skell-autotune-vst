#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace humtune {
// Causal, stereo-linked spectral-envelope warp. No transport delay or allocation.
// The old formant stage remains unchanged; this is an independent wide offset.
class WideFormantShift {
public:
    void prepare(double sampleRate) noexcept {
        rate=std::clamp(sampleRate,8000.,192000.);
        hop=std::max(1,int(std::lround(rate*.004)));
        ps=1.-std::exp(-1./(.025*rate));gs=1.-std::exp(-1./(.014*rate));
        count=0;
        for(int k=0;k<bands;++k){
            const double hz=180.*std::exp2(k/4.);
            if(hz>=rate*.40)break;
            const double w=6.283185307179586*hz/rate, a=std::sin(w)/2.8;
            coeff[k]={a/(1.+a),-2.*std::cos(w)/(1.+a),(1.-a)/(1.+a)};
            ++count;
        }
        clear();target=0;
    }
    void setSemitones(float value) noexcept {
        const float next=std::isfinite(value)?std::clamp(value,-12.f,12.f):0.f;
        if(!running&&std::abs(next)>1.e-5f){clear();running=true;}
        target=next;
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(!running)return {l,r};
        const double in[2]={l,r};double out[2]={l,r};double largest=0;
        for(int k=0;k<count;++k){
            double y[2]{};
            for(int c=0;c<2;++c){
                auto& s=states[c][k];const auto& b=coeff[k];
                y[c]=b.b*in[c]+s.z1;s.z1=-b.a1*y[c]+s.z2;s.z2=-b.b*in[c]-b.a2*y[c];
                if(std::abs(s.z1)<1.e-20)s.z1=0;
                if(std::abs(s.z2)<1.e-20)s.z2=0;
            }
            power[k]+=ps*(.5*(y[0]*y[0]+y[1]*y[1])-power[k]);
            gain[k]+=gs*(goal[k]-gain[k]);largest=std::max(largest,std::abs(gain[k]));
            for(int c=0;c<2;++c)out[c]+=gain[k]*y[c];
        }
        if(++tick>=hop){tick=0;update();}
        if(std::abs(target)<1.e-5f&&largest<1.e-7){clear();return {l,r};}
        return {float(std::isfinite(out[0])?out[0]:l),float(std::isfinite(out[1])?out[1]:r)};
    }
private:
    static constexpr int bands=24;
    struct Coeff{double b=0,a1=0,a2=0;};
    struct State{double z1=0,z2=0;};
    void clear() noexcept {
        for(auto& lane:states)lane.fill({});
        power.fill(0);gain.fill(0);goal.fill(0);tick=0;running=false;
    }
    void update() noexcept {
        const double maximum=*std::max_element(power.begin(),power.end());
        const double floor=std::max(1.e-12,maximum*.006);
        for(int k=0;k<count;++k){
            if(std::abs(target)<1.e-5f||maximum<1.e-10){goal[k]=0;continue;}
            const double src=std::clamp(k-double(target)/3.,0.,double(count-1));
            const int lo=int(src),hi=std::min(lo+1,count-1);const double a=src-lo;
            const double wanted=(1.-a)*std::log(power[lo]+floor)+a*std::log(power[hi]+floor);
            const double ratio=std::exp(.5*(wanted-std::log(power[k]+floor)));
            const double edge=std::min({1.,(k+1)*.5,(count-k)*.5});
            goal[k]=.52*edge*(std::clamp(ratio,.22,3.)-1.);
        }
    }
    std::array<Coeff,bands> coeff{};
    std::array<std::array<State,bands>,2> states{};
    std::array<double,bands> power{},gain{},goal{};
    double rate=48000,ps=0,gs=0;
    int count=0,tick=0,hop=1;float target=0;bool running=false;
};
}
