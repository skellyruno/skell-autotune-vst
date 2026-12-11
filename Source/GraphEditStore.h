#pragma once
#include "PitchEditTimeline.hpp"
#include "NoteContour.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <limits>
#include <memory>

namespace humtune {
// Writer is serialized by the processor's existing editWriter. The audio
// callback reads one coherent fixed-size snapshot, never locks or allocates.
class GraphEditStore {
public:
    // Local extension of the original timeline record. Old three-field
    // records retain inherited retune and full manual strength.
    struct Record {
        int64_t startMs=-1,endMs=-1;
        int targetMidi=-1,speedMs=-1,strength=100,cents=0,formant=-13;
        skellytune::classic::NoteContour contour{};
        bool operator==(const Record&) const noexcept=default;
        bool valid() const noexcept {return skelly::PitchEditRecord{startMs,endMs,targetMidi}.valid();}
    };
    static constexpr int capacity=192; // OG owns its capacity; shared legacy timeline unchanged.
    static constexpr int historyCapacity=32;
    struct Snapshot {
        std::array<Record,capacity> records{};
        int count=0;
        Record editAt(double ms) const noexcept {
            if(ms<0||!std::isfinite(ms))return {};
            for(int i=count-1;i>=0;--i){const auto& r=records[size_t(i)];if(ms>=r.startMs&&ms<r.endMs)return r;}
            return {};
        }
        int targetAt(double ms) const noexcept {return editAt(ms).targetMidi;}
        int framesUntilBoundary(double blockMs,int offset,int remaining,double rate) const noexcept {
            if(count==0||blockMs<0||!std::isfinite(blockMs)||!std::isfinite(rate)||rate<=0||remaining<=0)return remaining;
            const double now=blockMs+double(offset)*1000./rate;
            double next=blockMs+double(offset+remaining)*1000./rate;
            for(int i=0;i<count;++i){const auto& r=records[size_t(i)];for(auto boundary:{r.startMs,r.endMs})if(double(boundary)>now&&double(boundary)<next)next=double(boundary);}
            return std::clamp(int(std::ceil((next-blockMs)*rate/1000.-offset-1.e-7)),1,remaining);
        }
    };
    // Cache the exact interval between edit boundaries. Stable playback avoids
    // rescanning all edits on every tiny host block, including legacy overlaps.
    // The processor invalidates on each newly published snapshot.
    struct PlaybackCursor {
        void invalidate() noexcept {valid=false;}
        Record resolve(const Snapshot& s,double ms) noexcept {
            if(!std::isfinite(ms)||ms<0.){invalidate();return {};}
            if(valid&&ms>=lower&&ms<upper)return record;
            lower=-std::numeric_limits<double>::infinity();upper=std::numeric_limits<double>::infinity();record={};
            for(int i=0;i<s.count;++i){const auto& r=s.records[size_t(i)];
                for(auto boundary:{r.startMs,r.endMs}){const double t=double(boundary);if(t<=ms)lower=std::max(lower,t);else upper=std::min(upper,t);}
                if(ms>=r.startMs&&ms<r.endMs)record=r;
            }
            valid=true;return record;
        }
        int framesUntilBoundary(double blockMs,int offset,int remaining,double rate) const noexcept {
            if(!valid||remaining<=0||blockMs<0.||!std::isfinite(blockMs)||!std::isfinite(rate)||rate<=0.)return remaining;
            const double next=std::min(upper,blockMs+double(offset+remaining)*1000./rate);
            return std::clamp(int(std::ceil((next-blockMs)*rate/1000.-offset-1.e-7)),1,remaining);
        }
    private:
        Record record{};double lower=0.,upper=0.;bool valid=false;
    };
    static bool acceptable(Record r) noexcept{return skelly::PitchEditTimeline::acceptable({r.startMs,r.endMs,r.targetMidi})&&r.targetMidi>=24&&r.targetMidi<=107&&r.speedMs>=-1&&r.speedMs<=100&&r.strength>=0&&r.strength<=100&&r.cents>=-50&&r.cents<=50&&r.formant>=-13&&r.formant<=12&&r.contour.acceptable();}
    // All writer methods are called under the processor's writer lock.
    bool add(Record r) noexcept {
        if(!acceptable(r))return false;
        Snapshot next;
        // New edits replace only the intersecting time region. Preserve both
        // uncovered tails; reject if full instead of dropping old corrections.
        for(int i=0;i<current.count;++i){auto old=current.records[size_t(i)];
            if(old.endMs<=r.startMs||old.startMs>=r.endMs){if(!append(next,old))return false;continue;}
            if(old.startMs<r.startMs&&!append(next,{old.startMs,r.startMs,old.targetMidi,old.speedMs,old.strength,old.cents,old.formant,old.contour}))return false;
            if(old.endMs>r.endMs&&!append(next,{r.endMs,old.endMs,old.targetMidi,old.speedMs,old.strength,old.cents,old.formant,old.contour}))return false;
        }
        if(!append(next,r))return false;
        return commit(next);
    }
    // One atomic transaction for saved and newly selected notes. A record
    // with targetMidi=-1 expects an empty interval; all saved records must
    // still match exactly. Never overwrite an unselected edit.
    bool replaceGroup(const Snapshot& originals,const Snapshot& replacements) noexcept {
        const int n=originals.count;
        if(n<1||n>capacity||replacements.count!=n)return false;
        auto next=current;
        for(int i=0;i<n;++i){
            const auto old=originals.records[size_t(i)],r=replacements.records[size_t(i)];
            const bool fresh=old.targetMidi==-1;
            if((!fresh&&!acceptable(old))||!acceptable(r)||old.startMs!=r.startMs||old.endMs!=r.endMs)return false;
            for(int j=0;j<i;++j){const auto prior=originals.records[size_t(j)];if(prior.startMs<old.endMs&&prior.endMs>old.startMs)return false;}
            int slot=-1;
            for(int j=0;j<current.count;++j){const auto existing=current.records[size_t(j)];
                if(existing.startMs>=old.endMs||existing.endMs<=old.startMs)continue;
                if(fresh||existing!=old||slot>=0)return false;
                slot=j;
            }
            if(fresh){if(!append(next,r))return false;}
            else {if(slot<0)return false;next.records[size_t(slot)]=r;}
        }
        return commit(next);
    }
    // An empty replacement is an explicit reset of saved corrections only.
    // Validate every expected record before mutating history; overlapping
    // legacy edits are rejected rather than revealing hidden corrections.
    bool eraseGroup(const Snapshot& originals) noexcept {
        if(originals.count<1||originals.count>capacity)return false;
        std::array<bool,capacity> remove{};
        for(int i=0;i<originals.count;++i){const auto old=originals.records[size_t(i)];
            if(!acceptable(old))return false;
            int slot=-1;
            for(int j=0;j<current.count;++j){const auto& r=current.records[size_t(j)];
                if(r.startMs>=old.endMs||r.endMs<=old.startMs)continue;
                if(r!=old||slot>=0||remove[size_t(j)])return false;
                slot=j;
            }
            if(slot<0)return false;
            remove[size_t(slot)]=true;
        }
        Snapshot next;
        for(int i=0;i<current.count;++i)if(!remove[size_t(i)])append(next,current.records[size_t(i)]);
        return commit(next);
    }
    bool eraseAt(int64_t at) noexcept {
        const int i=find(at);if(i<0)return false;auto next=current;
        for(int j=i;j+1<next.count;++j)next.records[size_t(j)]=next.records[size_t(j+1)];
        next.records[size_t(--next.count)]={};return commit(next);
    }
    bool splitAt(int64_t at) noexcept {
        const int i=find(at);if(i<0||!canSplit(current.records[size_t(i)],at,current.count))return false;
        auto next=current;auto& r=next.records[size_t(i)];
        const Record right{at,r.endMs,r.targetMidi,r.speedMs,r.strength,r.cents,r.formant,r.contour};r.endMs=at;
        // Insert adjacent in the original precedence order, including old sessions.
        for(int j=next.count;j>i+1;--j)next.records[size_t(j)]=next.records[size_t(j-1)];
        next.records[size_t(i+1)]=right;++next.count;return commit(next);
    }
    // Shared menu preflight and transaction rules: do not advertise joins
    // which would fail or merge a different overlapping legacy edit.
    static int joinPartner(const Snapshot& edits,int i) noexcept {
        if(i<0||i>=edits.count||edits.count>capacity)return -1;
        const auto a=edits.records[size_t(i)];int other=-1;
        for(int j=0;j<edits.count;++j){const auto b=edits.records[size_t(j)];if(j!=i&&a.targetMidi==b.targetMidi&&a.speedMs==b.speedMs&&a.strength==b.strength&&a.cents==b.cents&&a.formant==b.formant&&a.contour==b.contour&&a.endMs==b.startMs){other=j;break;}}
        if(other<0)return -1;
        const auto b=edits.records[size_t(other)];const Record merged{a.startMs,b.endMs,a.targetMidi,a.speedMs,a.strength,a.cents,a.formant,a.contour};
        if(!acceptable(merged))return -1;
        for(int j=0;j<edits.count;++j){const auto r=edits.records[size_t(j)];if(j!=i&&j!=other&&r.startMs<merged.endMs&&r.endMs>merged.startMs)return -1;}
        return other;
    }
    static bool canSplit(Record r,int64_t at,int count) noexcept {
        return acceptable(r)&&count>=0&&count<capacity&&at>=r.startMs+30&&at<=r.endMs-30;
    }
    bool joinAt(int64_t at) noexcept {
        const int i=find(at),other=joinPartner(current,i);if(other<0)return false;
        const auto a=current.records[size_t(i)],b=current.records[size_t(other)];
        const Record merged{a.startMs,b.endMs,a.targetMidi,a.speedMs,a.strength,a.cents,a.formant,a.contour};
        Snapshot next;for(int j=0;j<current.count;++j)if(j!=i&&j!=other)append(next,current.records[size_t(j)]);
        append(next,merged);return commit(next);
    }
    bool undo() noexcept {if(undoCount==0)return false;push(*redoHistory,redoCount,current);current=(*undoHistory)[size_t(--undoCount)];publish();return true;}
    bool redo() noexcept {if(redoCount==0)return false;push(*undoHistory,undoCount,current);current=(*redoHistory)[size_t(--redoCount)];publish();return true;}
    // Preserve legacy saved record order (later wins), without creating undo history.
    void restore(Snapshot s) noexcept {Snapshot clean;for(int i=0;i<std::clamp(s.count,0,capacity);++i)if(acceptable(s.records[size_t(i)]))append(clean,s.records[size_t(i)]);current=clean;undoCount=redoCount=0;publish();}
    Snapshot writerSnapshot() const noexcept{return current;}
    // GUI reads and audio use atomics, no UB from concurrent non-atomic copies.
    // A failed read leaves the caller's previous complete snapshot intact.
    bool read(Snapshot& dest,uint64_t& seen) const noexcept {
        const auto before=revision.load();if((before&1u)||before==seen)return false;
        Snapshot fresh;fresh.count=publishedCount.load();
        if(fresh.count<0||fresh.count>capacity)return false;
        for(int i=0;i<fresh.count;++i){const auto& slot=published[size_t(i)];fresh.records[size_t(i)]={slot.start.load(),slot.end.load(),slot.note.load(),slot.speed.load(),slot.strength.load(),slot.cents.load(),slot.formant.load(),slot.contour.load()};}
        if(revision.load()!=before)return false;
        dest=fresh;seen=before;return true;
    }
    Record get(int slot) const noexcept {
        if(slot<0||slot>=capacity)return {};
        const auto before=revision.load();if(before&1u)return {};
        const int i=slot-(capacity-publishedCount.load());
        if(i<0||i>=capacity)return {};
        const auto& p=published[size_t(i)];Record r{p.start.load(),p.end.load(),p.note.load(),p.speed.load(),p.strength.load(),p.cents.load(),p.formant.load(),p.contour.load()};
        return revision.load()==before&&acceptable(r)?r:Record{};
    }
private:
    static bool append(Snapshot& s,Record r) noexcept {if(s.count>=capacity)return false;s.records[size_t(s.count++)]=r;return true;}
    static bool equal(Record a,Record b) noexcept{return a.startMs==b.startMs&&a.endMs==b.endMs&&a.targetMidi==b.targetMidi&&a.speedMs==b.speedMs&&a.strength==b.strength&&a.cents==b.cents&&a.formant==b.formant&&a.contour==b.contour;}
    int find(int64_t at) const noexcept {for(int i=current.count-1;i>=0;--i){auto r=current.records[size_t(i)];if(at>=r.startMs&&at<r.endMs)return i;}return -1;}
    static void push(std::array<Snapshot,historyCapacity>& h,int& n,const Snapshot& s) noexcept {if(n==historyCapacity){for(int i=1;i<n;++i)h[size_t(i-1)]=h[size_t(i)];--n;}h[size_t(n++)]=s;}
    bool commit(const Snapshot& next) noexcept {if(next.count==current.count&&std::equal(next.records.begin(),next.records.begin()+next.count,current.records.begin(),equal))return false;push(*undoHistory,undoCount,current);redoCount=0;current=next;publish();return true;}
    void publish() noexcept {
        // Sequentially consistent atomics intentionally make the bounded
        // snapshot protocol portable. No spinning reader or realtime lock.
        revision.fetch_add(1);for(int i=0;i<current.count;++i){auto& p=published[size_t(i)];const auto r=current.records[size_t(i)];p.start.store(r.startMs);p.end.store(r.endMs);p.note.store(r.targetMidi);p.speed.store(r.speedMs);p.strength.store(r.strength);p.cents.store(r.cents);p.formant.store(r.formant);p.contour.store(r.contour);}
        publishedCount.store(current.count);revision.fetch_add(1);
    }
    struct AtomicContour {
        std::atomic<int64_t> anchor{-1};std::atomic<int> center{0},slope{0},drift{0},variation{0};
        std::atomic<int64_t> curveStart{-1},curveEnd{-1};
        // Pack four signed cent offsets per atomic word; a dense curve costs
        // nine atomic loads rather than 33. Generation checks still own coherence.
        std::atomic<int> curvePoints{skellytune::classic::TargetCurve::count};
        std::array<std::atomic<uint64_t>,(skellytune::classic::TargetCurve::capacity+3)/4> knots{};
        std::atomic<int64_t> vibratoStart{-1},vibratoEnd{-1};
        std::atomic<int> vibratoRate{55},vibratoDepth{0};
        skellytune::classic::NoteContour load() const noexcept{
            skellytune::classic::NoteContour c{anchor.load(),center.load(),slope.load(),drift.load(),variation.load()};
            c.curve.start=curveStart.load();c.curve.end=curveEnd.load();
            c.curve.points=curvePoints.load();
            for(size_t i=0;i<knots.size();++i){const auto word=knots[i].load();
                for(size_t j=0;j<4&&4*i+j<c.curve.cents.size();++j)c.curve.cents[4*i+j]=int((word>>(16*j))&0xffffu)-200;}
            c.vibrato={vibratoStart.load(),vibratoEnd.load(),vibratoRate.load(),vibratoDepth.load()};
            return c;
        }
        void store(skellytune::classic::NoteContour c) noexcept{
            anchor.store(c.anchorMs);center.store(c.centerCents);slope.store(c.slopeCentsPerSec);drift.store(c.drift);variation.store(c.variation);
            curveStart.store(c.curve.start);curveEnd.store(c.curve.end);
            curvePoints.store(c.curve.points);
            for(size_t i=0;i<knots.size();++i){uint64_t word=0;
                for(size_t j=0;j<4&&4*i+j<c.curve.cents.size();++j)word|=uint64_t(c.curve.cents[4*i+j]+200)<<(16*j);
                knots[i].store(word);}
            vibratoStart.store(c.vibrato.start);vibratoEnd.store(c.vibrato.end);vibratoRate.store(c.vibrato.rateTenths);vibratoDepth.store(c.vibrato.depth);
        }
    };
    struct AtomicRecord{std::atomic<int64_t> start{-1},end{-1};std::atomic<int> note{-1},speed{-1},strength{100},cents{0},formant{-13};AtomicContour contour;};
    static_assert(std::atomic<int64_t>::is_always_lock_free&&std::atomic<int>::is_always_lock_free,"Graph requires lock-free native atomics");
    Snapshot current;
    // Allocate the larger fixed undo buffers once, outside the callback.
    using History=std::array<Snapshot,historyCapacity>;
    std::unique_ptr<History> undoHistory=std::make_unique<History>(),redoHistory=std::make_unique<History>();
    int undoCount=0,redoCount=0;
    std::array<AtomicRecord,capacity> published{};
    std::atomic<int> publishedCount{0};std::atomic<uint64_t> revision{0};
};
} // namespace humtune
