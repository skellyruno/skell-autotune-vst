#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace humtune::graph {
struct Segment { double start=0,end=0;int note=-1,frames=0; };
// Times are seconds; end is exclusive. A single ambiguous pitch frame should
// not create a new note. Preserve actual gaps and never join across a seek.
template<size_t Capacity,class SampleAt>
std::pair<std::array<Segment,Capacity>,size_t> segment(size_t count,SampleAt sampleAt,double cadence=0.) noexcept {
    std::array<Segment,Capacity> out{};size_t n=0;
    // Capture buckets have a known cadence even when their first voiced
    // samples arrive irregularly. A missing bucket is not a wider note edge.
    const bool fixed=std::isfinite(cadence)&&cadence>=.005&&cadence<=.040;
    Segment cur;double lastValid=-1,lastTime=-1,step=fixed?cadence:.020;
    int candidate=-1,candidateFrames=0,quietFrames=0;double candidateStart=0,quietStart=-1;
    auto finish=[&](double end){if(cur.frames>=2&&end-cur.start>=.020&&n<Capacity){cur.end=end;out[n++]=cur;}cur={};candidate=-1;candidateFrames=quietFrames=0;quietStart=lastValid=-1;};
    for(size_t i=0;i<count;++i){const auto p=sampleAt(i);if(!std::isfinite(p.time))continue;
        const double dt=lastTime<0?.020:p.time-lastTime;
        if(lastTime>=0&&(dt<=0||dt>.110))finish(lastValid+step*.5);
        if(!fixed&&dt>0&&dt<=.040)step=std::clamp(dt,.005,.040);
        lastTime=p.time;
        if(!std::isfinite(p.pitch)||p.pitch<0||p.pitch>127){
            candidate=-1;candidateFrames=0;
            // A run of explicitly quiet buckets is stronger evidence of a
            // rearticulation than missing pitch alone. Use the same level
            // floor as Capture; keep bridging brief/ambiguous dropouts.
            bool quiet=false;
            if constexpr(requires{p.level;})quiet=std::isfinite(p.level)&&p.level>=0.f&&p.level<=.002f;
            if(quiet){if(quietFrames++==0)quietStart=p.time;}
            else {quietFrames=0;quietStart=-1;}
            if(cur.frames&&(p.time-lastValid>.065||(quietFrames>=3&&p.time-quietStart>=.030-1.e-8)))
                finish(lastValid+step*.5);
            continue;
        }
        quietFrames=0;quietStart=-1;
        const int nearest=int(std::lround(p.pitch));
        if(cur.frames&&p.time-lastValid>.065)finish(lastValid+step*.5);
        if(!cur.frames){cur={std::max(0.,p.time-step*.5),p.time,nearest,1};lastValid=p.time;continue;}
        // A sustained crossing inside the old hysteresis band is a note
        // transition; wide but brief adjacent-note vibrato excursions should
        // not fragment notes. Fast confirmation requires a near-semitone
        // change; smaller crossings still qualify after sustained evidence.
        const double distance=std::abs(p.pitch-cur.note);
        if(distance<.58||nearest==cur.note){candidate=-1;candidateFrames=0;++cur.frames;}
        else {
            if(candidate!=nearest){candidate=nearest;candidateFrames=1;candidateStart=p.time;}
            else ++candidateFrames;
            if((distance>.90&&candidateFrames>=2)||(candidateFrames>=5&&p.time-candidateStart>=.075-1.e-8)){const double boundary=std::max(cur.start,candidateStart-step*.5);const int next=candidate,frames=candidateFrames;finish(boundary);cur={boundary,p.time,next,frames};}
        }
        lastValid=p.time;
    }
    if(cur.frames)finish(lastValid+step*.5);
    return {out,n};
}
} // namespace humtune::graph
