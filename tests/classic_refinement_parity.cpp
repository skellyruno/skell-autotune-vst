#include "SnapCore.h"
#define snap snap_manual_reference
#include "SnapCore.manual-reference.h"
#undef snap
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <random>

// Compare the optimized generated core with the exact pre-optimization
// manual-target copy, including ring wraps and stereo/automation changes.
int main(){
    // Compare every dispatched lag score against the exact scalar recurrence,
    // including wrap at both ends, short/long windows and YIN sign convention.
    if(auto kernel=skellytune::classic::selectRefinementKernel()){
        std::array<float,32768> ring{};std::mt19937 random(20261207u);
        for(auto& sample:ring)sample=float(int(random()%2000001)-1000000)/1000000.f;
        constexpr uint64_t mask=ring.size()-1;
        for(int64_t n:{0,1,7,15,255,32760,32767,32768,65537})
            for(int w:{1,63,512,4096})for(int lo:{2,17,900})for(int span:{8,16,35,39})for(bool yin:{false,true}){
                const int hi=lo+span-1;std::array<double,64> scores{};
                const int stop=kernel(ring.data(),mask,n,lo,hi,w,yin,scores.data());
                if(stop<lo||stop>hi+1||stop-lo!=span/8*8)return 2;
                for(int lag=lo;lag<stop;++lag){double ac=0.,m=0.;
                    for(int i=0;i<w;++i){const double a=ring[uint64_t(n-i)&mask],b=ring[uint64_t(n-i-lag)&mask];ac+=a*b;m+=a*a+b*b;}
                    const double expected=yin?-(m-2.*ac):(m>1e-12?2.*ac/m:0.);
                    if(scores[size_t(lag-lo)]!=expected){std::cerr<<"AVX2 ring score mismatch "<<n<<' '<<lag<<' '<<w<<'\n';return 3;}
                }
            }
        std::cout<<"PASS exact AVX2 ring score parity\n";
    }else std::cout<<"PASS baseline CPU dispatch (AVX2 unavailable or disabled)\n";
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
