#include "SnapCore.h"
#define snap snap_manual_reference
#include "SnapCore.manual-reference.h"
#undef snap
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>

// Compare the optimized generated core with the exact pre-optimization
// manual-target copy, including ring wraps and stereo/automation changes.
int main(){
    constexpr double tau=6.283185307179586;
    for(int fs:{44100,48000,96000,192000})for(int block:{1,32,127,512})for(int root:{7,9}){
        auto a=std::make_unique<snap::Engine>();
        auto b=std::make_unique<snap_manual_reference::Engine>();
        a->prepare(fs,2);b->prepare(fs,2);
        snap::Params p;snap_manual_reference::Params q;
        uint16_t mask=0;for(int d:{0,2,4,5,7,9,11})mask|=uint16_t(1u<<((root+d)%12));
        p.mode=q.mode=0;p.latencyMs=q.latencyMs=0.;p.mask=q.mask=mask;
        std::array<float,512> l{},r{},u{},v{};
        double phase=0.;
        for(int offset=0;offset<fs;offset+=block){
            const int n=std::min(block,fs-offset),stage=offset*8/fs;
            p.refHz=q.refHz=440.+stage*.5;p.retuneMs=q.retuneMs=stage*3.;
            p.amount=q.amount=.75+.025*stage;p.humanize=q.humanize=stage;
            p.manualMidi=q.manualMidi=stage%3==0?57:-1;p.minHz=q.minHz=stage%2?70.:80.;
            a->setParams(p);b->setParams(q);
            for(int j=0;j<n;++j){
                const double hz=stage%3==0?110.:stage%3==1?225.:330.;
                phase+=tau*(hz+2.*std::sin(tau*5.*(offset+j)/fs))/fs;
                l[j]=u[j]=stage==4?0.f:float(.18*std::sin(phase)+.035*std::sin(2*phase));
                r[j]=v[j]=stage%2?-.5f*l[j]:l[j];
            }
            float* x[]={l.data(),r.data()};float* y[]={u.data(),v.data()};
            a->process(x,2,n);b->process(y,2,n);
            const auto ta=a->telemetry();const auto tb=b->telemetry();
            if(std::memcmp(l.data(),u.data(),size_t(n)*sizeof(float))||std::memcmp(r.data(),v.data(),size_t(n)*sizeof(float))||
               ta.inHz!=tb.inHz||ta.targetHz!=tb.targetHz||ta.cents!=tb.cents||ta.conf!=tb.conf||ta.targetNote!=tb.targetNote||ta.voiced!=tb.voiced||
               a->currentRatio()!=b->currentRatio()||a->currentDelay()!=b->currentDelay()||a->actualDelaySamples()!=b->actualDelaySamples()){
                std::cerr<<"Classic SIMD parity failed rate="<<fs<<" block="<<block<<" root="<<root<<" offset="<<offset<<'\n';return 1;
            }
        }
    }
    std::cout<<"PASS exact optimized Classic parity at four rates, four block sizes and G/A major\n";
}
