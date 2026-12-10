#pragma once
#include "GraphPaintCache.h"
#include "GraphCapture.h"
#include "NoteContour.h"
#include <limits>

namespace humtune::graph {
// Horizontal and vertical follow are independent: manual pitch navigation
// must not strand the timeline. Reset returns to both automatic axes.
struct FollowAxes {
    bool time=true,pitch=true;
    void hold() noexcept {time=false;}
    void panPitch() noexcept {pitch=false;}
    void live() noexcept {time=pitch=true;}
};
// A pitch zoom preserves the pitch beneath the pointer, except at MIDI bounds.
struct PitchRange {int low=48,rows=24;};
inline PitchRange zoomPitch(PitchRange previous,int requested,double fraction) noexcept {
    const int rows=std::clamp(requested,6,48);
    const int oldRows=std::clamp(previous.rows,6,48);
    const int low=std::clamp(previous.low,0,128-oldRows);
    if(!std::isfinite(fraction))return {low,oldRows};
    fraction=std::clamp(fraction,0.,1.);
    return {std::clamp(int(std::lround(low+fraction*(oldRows-rows))),0,128-rows),rows};
}
inline double boundedEnd(double requested,double oldest,double newest,double window) noexcept {
    if(!std::isfinite(requested)||!std::isfinite(oldest)||!std::isfinite(newest)||!std::isfinite(window)||window<=0.)return 0.;
    newest=std::max(oldest,newest);
    return std::clamp(requested,std::min(newest,oldest+window),newest);
}
// Use unrounded timeline time: blank space before time zero is not note zero.
inline double pointerTime(double x,double left,double right,double end,double window) noexcept {
    if(!std::isfinite(x)||!std::isfinite(left)||!std::isfinite(right)||!std::isfinite(end)||!std::isfinite(window)||right<=left||window<=0.)return -1.;
    return end-std::clamp((right-x)/(right-left),0.,1.)*window;
}
// Prefer an actual interval hit, then the nearest pitch, then the closest
// time edge. Never let an earlier note's tolerance steal an adjacent note.
template<size_t Capacity> int noteHit(const std::pair<std::array<Segment,Capacity>,size_t>& notes,double at,int pitch) noexcept {
    if(!std::isfinite(at)||at<0.)return -1;
    int best=-1,bestOutside=2,bestPitch=2;double bestDistance=std::numeric_limits<double>::infinity();
    for(size_t i=firstIntersecting(notes,at-.015);i<notes.second;++i){
        const auto& n=notes.first[i];if(n.start>at+.015)break;
        const int pitchDistance=std::abs(n.note-pitch);if(pitchDistance>1)continue;
        const bool inside=at>=n.start&&at<n.end;
        const double distance=inside?0.:std::min(std::abs(at-n.start),std::abs(at-n.end));
        if(distance>.015)continue;
        const int outside=inside?0:1;
        if(outside<bestOutside||(outside==bestOutside&&(pitchDistance<bestPitch||(pitchDistance==bestPitch&&distance<bestDistance)))){
            best=int(i);bestOutside=outside;bestPitch=pitchDistance;bestDistance=distance;
        }
    }
    return best;
}
// Legacy saved edits can overlap. Audio uses the newest matching interval;
// the mouse must not target a hidden older record at a different pitch.
template<class RecordAt> int savedHit(int capacity,RecordAt recordAt,int64_t stamp,int pitch) noexcept {
    if(stamp<0)return -1;
    for(int i=capacity-1;i>=0;--i){const auto r=recordAt(i);
        if(r.valid()&&stamp>=r.startMs&&stamp<r.endMs)return std::abs(r.targetMidi-pitch)<=1?i:-1;
    }
    return -1;
}
// Measured detector statistics, not resynthesized audio or a vibrato model.
struct NoteStats {size_t frames=0;double center=0.,spreadCents=0.,driftCents=0.,residualCents=0.;bool trendValid=false;skellytune::classic::NoteContour contour{};};
template<class SampleAt> NoteStats noteStats(size_t count,SampleAt at,double start,double end) noexcept {
    NoteStats result;double m2=0.,meanTime=0.,timeM2=0.,cov=0.,first=-1.,last=-1.;
    if(!std::isfinite(start)||!std::isfinite(end)||end<=start)return result;
    for(size_t i=firstVisible(count,at,end,end-start);i<count;++i){
        const auto p=at(i);if(p.time>=end)break;
        if(p.time<start||!std::isfinite(p.pitch)||p.pitch<0.f||p.pitch>127.f)continue;
        ++result.frames;const double delta=p.pitch-result.center;result.center+=delta/result.frames;
        m2+=delta*(p.pitch-result.center);
        const double time=p.time-start,dt=time-meanTime;meanTime+=dt/result.frames;
        timeM2+=dt*(time-meanTime);cov+=dt*(p.pitch-result.center);
        if(first<0.)first=time;
        last=time;
    }
    if(result.frames>1)result.spreadCents=100.*std::sqrt(std::max(0.,m2/result.frames));
    if(result.frames>=5&&last-first>=.12&&timeM2>1.e-10){
        result.trendValid=true;result.driftCents=100.*cov/timeM2*(last-first);
        const double slope=100.*cov/timeM2,anchor=start+meanTime;
        if(std::abs(slope)<=2400.&&anchor>=0.&&anchor<=2147483.647&&result.frames>=.5*(last-first)/.015){
            const auto stamp=int64_t(std::llround(anchor*1000.));
            result.contour={stamp,int(std::clamp(std::llround(result.center*100.+slope*(stamp*.001-anchor)),0ll,12700ll)),int(std::lround(slope)),0,0};
        }
        result.residualCents=100.*std::sqrt(std::max(0.,(m2-cov*cov/timeM2)/result.frames));
    }
    return result;
}
struct FocusWindow {double end=0.,seconds=3.;};
inline FocusWindow focusWindow(double start,double end,double oldest,double newest) noexcept {
    if(!std::isfinite(start)||!std::isfinite(end)||end<start)return {newest,3.};
    const double seconds=std::clamp((end-start)*1.25,.5,Capture::maxViewSeconds);
    const double requested=end-start>seconds?end:(start+end)*.5+seconds*.5;
    return {boundedEnd(requested,oldest,newest,seconds),seconds};
}
} // namespace humtune::graph
