// Offline synthetic diagnostic of active Classic; no production DSP changes.
#include "../Source/ClassicEngine.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

static constexpr double tau=6.283185307179586;
static double hz(int midi){return 440.*std::exp2((midi-69)/12.);}
// Independent output periodicity estimate in a narrow period neighborhood.
// Report correlation too: a poor match is not evidence of accurate tuning.
static std::pair<double,double> period(const std::vector<float>& y,int rate,double nominal){
    const int end=int(y.size()),start=end-rate/4;
    const int lo=int(std::floor(rate/nominal*.88)),hi=int(std::ceil(rate/nominal*1.14));
    std::vector<double> r(size_t(hi-lo+1));
    for(int lag=lo;lag<=hi;++lag){double xy=0.,xx=0.,yy=0.;
        for(int i=start;i<end;++i){const double a=y[size_t(i)],b=y[size_t(i-lag)];xy+=a*b;xx+=a*a;yy+=b*b;}
        r[size_t(lag-lo)]=xy/std::sqrt(std::max(1.e-30,xx*yy));
    }
    const auto best=std::max_element(r.begin(),r.end());const int k=int(best-r.begin());
    if(k==0||k==hi-lo)return {0.,*best};
    const double a=r[size_t(k-1)],b=r[size_t(k)],c=r[size_t(k+1)],den=a-2*b+c;
    const double delta=std::abs(den)>1.e-12?std::clamp(.5*(a-c)/den,-.5,.5):0.;
    return {rate/(lo+k+delta),b};
}
int main(){
    std::cout<<"rate,key_midi,range,protection,detune_cents,source_hz,detected_hz,detector_error_cents,target_midi,output_hz,output_error_cents,period_correlation,peak\n";
    for(int rate:{44100,48000,96000,192000})for(int midi:{31,33,43,45})for(int range:{1,5})for(bool protection:{false,true})for(int cents:{-35,35}){
        auto engine=std::make_unique<humtune::ClassicEngine>();
        engine->setRootNote(midi%12);engine->setScaleType(0);engine->setVoiceRange(range);engine->setRangeProtection(protection);engine->setRetuneSpeed(0);engine->prepare(rate,127);
        if(engine->getLatencySamples()!=std::max(8,int(std::lround(.0002*rate))))return 2;
        const double target=hz(midi),source=target*std::exp2(cents/1200.);
        std::vector<float> audio(size_t(rate)*3/4);double peak=0.;
        for(size_t i=0;i<audio.size();++i){const double p=tau*source*i/rate;audio[i]=float(.12*std::sin(p)+.05*std::sin(2*p+.2)+.03*std::sin(3*p+.7)+.02*std::sin(5*p+1.1));}
        for(size_t i=0;i<audio.size();i+=127){float* a[]={audio.data()+i};engine->process(a,1,int(std::min<size_t>(127,audio.size()-i)));}
        for(float v:audio){if(!std::isfinite(v))return 1;peak=std::max(peak,double(std::abs(v)));}
        const auto [f,confidence]=period(audio,rate,target);const double detector=engine->getDetectedHz();
        // Existing protected/default behavior stays unchanged. The exposed
        // Deep Bass range must actually tune the low fixtures when selected.
        const bool expected=midi>=43||(!protection&&range==5);
        if(expected){if(detector<=0.||engine->getTargetMidiNote()!=midi||f<=0.||
                        std::abs(1200*std::log2(f/target))>1.||confidence<.98)return 3;}
        else if(detector>0.||engine->getTargetMidiNote()>=0)return 4;
        std::cout<<rate<<','<<midi<<','<<range<<','<<protection<<','<<cents<<','<<source<<','<<detector<<','<<(detector>0?1200*std::log2(detector/source):9999.)<<','<<engine->getTargetMidiNote()<<','<<f<<','<<(f>0?1200*std::log2(f/target):9999.)<<','<<confidence<<','<<peak<<'\n';
    }
}
