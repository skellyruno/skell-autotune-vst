#pragma once
#include "GraphSegmentation.h"

namespace humtune::graph {
// Message-thread-only cache: invalidate whenever captured samples change,
// not on zoom, drag, playhead movement or a saved note edit.
template<size_t Capacity> class PaintCache {
public:
    using Segments=std::pair<std::array<Segment,Capacity>,size_t>;
    void invalidate() noexcept {dirty=true;}
    template<class SampleAt> const Segments& segments(size_t count,SampleAt at) const noexcept {
        if(dirty){
            cached=segment<Capacity>(count,at);
            voiced=0;for(size_t i=0;i<count;++i)if(at(i).pitch>=0)++voiced;
            dirty=false;
        }
        return cached;
    }
    template<class SampleAt> size_t voicedSamples(size_t count,SampleAt at) const noexcept {
        segments(count,at);return voiced;
    }
private:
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
// Sorted, non-overlapping note segments: locate the earliest intersection
// with a viewport or hit-test window without walking the entire history.
template<size_t Capacity> size_t firstIntersecting(const std::pair<std::array<Segment,Capacity>,size_t>& notes,double start) noexcept {
    size_t lo=0,hi=notes.second;
    while(lo<hi){const size_t mid=lo+(hi-lo)/2;if(notes.first[mid].end<start)lo=mid+1;else hi=mid;}
    return lo;
}
} // namespace humtune::graph
