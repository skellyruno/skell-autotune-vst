#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>
#include <utility>

namespace humtune::research {
// Offline-only WSOLA experiment. Not called by the plugin/audio callback.
// Shared candidate offsets preserve stereo alignment. The bounded search
// is local to the nominal source position; it cannot accumulate timing drift.
struct StereoFrame {float left=0,right=0;};
inline bool stretch(const std::vector<StereoFrame>& source,int rate,double ratio,std::vector<StereoFrame>& result){
    if(rate<8000||rate>192000||!std::isfinite(ratio)||ratio<.5||ratio>2.||source.size()>size_t(rate)*30)return false;
    const int nominalHop=rate/50,search=rate/125,stride=std::max(1,rate/12000);
    const int n=int(source.size());if(n<2*nominalHop+2*search)return false;
    for(const auto& x:source)if(!std::isfinite(x.left)||!std::isfinite(x.right))return false;
    if(ratio==1.){result=source;return true;}
    const int length=int(std::lround(n*ratio));
    // A short compressed clip may be shorter than a nominal grain. Use a
    // smaller grain so both exact boundary anchors can still be placed.
    const int hop=std::min(nominalHop,length/3),grain=2*hop;
    const int lastDst=length-grain,lastSrc=n-grain;
    const int steps=(lastDst+hop-1)/hop;
    std::vector<StereoFrame> out(size_t(length),StereoFrame{});
    std::copy_n(source.begin(),grain,out.begin());
    int previousDst=0;
    for(int step=1;step<=steps;++step){
        // Distribute the last partial hop rather than repeatedly reading a
        // clamped end grain. Shared endpoint anchors preserve the exact
        // first and last samples, including quiet tails and final releases.
        const int dst=int(std::lround(double(step)*lastDst/steps));
        const int overlap=grain-(dst-previousDst);
        const int ideal=int(std::lround(double(dst)*lastSrc/lastDst));
        const int lo=std::max(0,ideal-search),hi=std::min(n-grain,ideal+search);
        const auto score=[&](int start){
            double cross=0.,a=0.,b=0.;
            for(int j=0;j<overlap;j+=stride){const auto x=out[size_t(dst+j)],y=source[size_t(start+j)];
                cross+=double(x.left)*y.left+double(x.right)*y.right;
                a+=double(x.left)*x.left+double(x.right)*x.right;
                b+=double(y.left)*y.left+double(y.right)*y.right;}
            // In quiet windows use the nominal timing, not an arbitrary offset.
            if(a*b<1.e-18)return -1.-.0001*std::abs(start-ideal);
            return cross/std::sqrt(a*b)-.002*double(std::abs(start-ideal))/std::max(1,search);
        };
        int best=ideal;
        if(step==steps)best=lastSrc;
        else {
            double bestScore=score(best);
            for(int i=lo;i<=hi;i+=stride){const double v=score(i);if(v>bestScore){best=i;bestScore=v;}}
            const int refine=best;for(int i=std::max(lo,refine-stride);i<=std::min(hi,refine+stride);++i){const double v=score(i);if(v>bestScore){best=i;bestScore=v;}}
        }
        for(int j=0;j<grain;++j){const auto y=source[size_t(best+j)];auto& x=out[size_t(dst+j)];
            if(j<overlap){const float t=float(j+1)/float(overlap+1);x={x.left+(y.left-x.left)*t,x.right+(y.right-x.right)*t};}
            else x=y;
        }
        previousDst=dst;
    }
    result=std::move(out);return true;
}
}
