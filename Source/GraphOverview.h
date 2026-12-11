#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
namespace humtune::graph {
inline float capturePeak(float level) noexcept {return std::isfinite(level)?std::clamp(level,0.f,32.f):0.f;}
struct OverviewRange {
    double start=0.,end=0.;
    bool valid() const noexcept{return std::isfinite(start)&&std::isfinite(end)&&end>start;}
    double fraction(double time) const noexcept{return valid()&&std::isfinite(time)?std::clamp((time-start)/(end-start),0.,1.):0.;}
    double centeredEnd(double f,double window) const noexcept {
        if(!valid()||!std::isfinite(f)||!std::isfinite(window)||window<=0.)return end;
        return std::clamp(start+std::clamp(f,0.,1.)*(end-start)+window*.5,std::min(end,start+window),end);
    }
};
inline OverviewRange overviewRange(double first,double last) noexcept {
    if(!std::isfinite(first)||!std::isfinite(last)||first<0.||last<first)return {};
    return {first,std::max(first+.5,last+.015)};
}
// Max pooling preserves brief peaks; never interpolate across missing buckets.
template<size_t Capacity> struct OverviewBins {
    std::array<float,Capacity> peaks{};
    int columns=0;
    template<class SampleAt> void rebuild(size_t count,SampleAt at,OverviewRange range,int width) noexcept {
        columns=std::clamp(width,1,int(Capacity));peaks.fill(0.f);
        if(!range.valid())return;
        for(size_t i=0;i<count;++i){const auto p=at(i);
            if(!std::isfinite(p.time)||p.time<range.start||p.time>range.end)continue;
            const auto column=std::min(columns-1,int(range.fraction(p.time)*columns));
            peaks[size_t(column)]=std::max(peaks[size_t(column)],capturePeak(p.level));
        }
    }
};
} // namespace humtune::graph
