#pragma once
#include "GraphSegmentation.h"

namespace humtune::graph {
// Message-thread-only cache: invalidate whenever captured samples change,
// not on zoom, drag, playhead movement or a saved note edit.
template<size_t Capacity> class PaintCache {
public:
    using Segments=std::pair<std::array<Segment,Capacity>,size_t>;
    explicit PaintCache(double cadence=0.) noexcept : cadence_(cadence) {}
    void invalidate() noexcept {dirty=true;}
    template<class SampleAt> const Segments& segments(size_t count,SampleAt at) const noexcept {
        if(dirty){
            cached=segment<Capacity>(count,at,cadence_);
            voiced=0;for(size_t i=0;i<count;++i)if(at(i).pitch>=0)++voiced;
            dirty=false;
        }
        return cached;
    }
    template<class SampleAt> size_t voicedSamples(size_t count,SampleAt at) const noexcept {
        segments(count,at);return voiced;
    }
private:
    double cadence_;
    mutable Segments cached{};
    mutable size_t voiced=0;
    mutable bool dirty=true;
};
// History is chronological. Locate the first visible sample without scanning
// the whole capture. Caller retains its original right-edge and gap checks.
template<class SampleAt> size_t firstVisible(size_t count,SampleAt at,double end,double window) noexcept {
    size_t lo=0,hi=count;
    while(lo<hi){const size_t mid=lo+(hi-lo)/2;if(end-at(mid).time>window)lo=mid+1;else hi=mid;}
    return lo;
}
// Include one neighbor on either side so a clipped trace reaches the
// viewport edge. The renderer still breaks paths at unvoiced frames and seeks.
struct TraceSpan {size_t begin=0,end=0;};
template<class SampleAt> TraceSpan traceSpan(size_t count,SampleAt at,double end,double window) noexcept {
    if(!count||!std::isfinite(end)||!std::isfinite(window)||window<=0.)return {};
    const size_t first=firstVisible(count,at,end,window);
    size_t lo=first,hi=count;
    while(lo<hi){const size_t mid=lo+(hi-lo)/2;if(at(mid).time<=end)lo=mid+1;else hi=mid;}
    // The entire viewport is before or after the captured data.
    if(first==count||lo==0)return {};
    return {first?first-1:0,lo<count?lo+1:lo};
}
// Sorted, non-overlapping note segments: locate the earliest intersection
// with a viewport or hit-test window without walking the entire history.
template<size_t Capacity> size_t firstIntersecting(const std::pair<std::array<Segment,Capacity>,size_t>& notes,double start) noexcept {
    size_t lo=0,hi=notes.second;
    while(lo<hi){const size_t mid=lo+(hi-lo)/2;if(notes.first[mid].end<start)lo=mid+1;else hi=mid;}
    return lo;
}
} // namespace humtune::graph
