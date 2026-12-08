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
    const int hop=rate/50,grain=2*hop,search=rate/125,stride=std::max(1,rate/12000);
    const int n=int(source.size());if(n<grain+2*search)return false;
    for(const auto& x:source)if(!std::isfinite(x.left)||!std::isfinite(x.right))return false;
    if(ratio==1.){result=source;return true;}
    const int length=int(std::lround(n*ratio));std::vector<StereoFrame> out(size_t(length),StereoFrame{});
    for(int i=0;i<std::min(grain,length);++i)out[size_t(i)]=source[size_t(i)];
    for(int dst=hop;dst<length;dst+=hop){
        const int overlap=std::min(hop,length-dst);
        const int ideal=std::clamp(int(std::lround(dst/ratio)),0,n-grain);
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
        int best=ideal;double bestScore=score(best);
        for(int i=lo;i<=hi;i+=stride){const double v=score(i);if(v>bestScore){best=i;bestScore=v;}}
        const int refine=best;for(int i=std::max(lo,refine-stride);i<=std::min(hi,refine+stride);++i){const double v=score(i);if(v>bestScore){best=i;bestScore=v;}}
        for(int j=0;j<std::min(grain,length-dst);++j){const auto y=source[size_t(best+j)];auto& x=out[size_t(dst+j)];
            if(j<overlap){const float t=float(j+1)/float(hop+1);x={x.left+(y.left-x.left)*t,x.right+(y.right-x.right)*t};}
            else x=y;
        }
    }
    result=std::move(out);return true;
}
}
