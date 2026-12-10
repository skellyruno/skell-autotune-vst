#pragma once
#include "GraphOverview.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace humtune::graph {
// Processor-owned pitch telemetry, not an audio recording. A host-time
// bucket is replaced on replay, so rewinding does not erase the whole take.
// 16384 x 15 ms = 245.76 seconds of noncolliding capture. No callback allocation.
class Capture {
public:
    static constexpr int64_t bucketMs=15;
    static constexpr size_t capacity=16384;
    static constexpr double windowSeconds=double(capacity*bucketMs)*.001;
    static constexpr double maxViewSeconds=246.;
    struct Frame {int64_t ms=-1;float pitch=-1,target=-1,cents=0,level=0;};
    Capture():slots(std::make_unique<Slot[]>(capacity)){}
    void clear() noexcept {epoch.fetch_add(1);revision.fetch_add(1);}
    // Audio producer only: distinguish a new pass from a contiguous block.
    // Retain unrelated buckets, but never carry a previous pass's first pitch
    // or peak into the first bucket after a stop, seek or capture disable.
    void beginBlock(double startMs,int frames,double rate,bool capturing) noexcept {
        if(!capturing||!std::isfinite(startMs)||startMs<0.||startMs>2147483647.||
           !std::isfinite(rate)||rate<=0.||frames<0){
            nextBlockMs=-1.;blockRate=0.;lastBucket=-1;return;
        }
        if(frames==0)return;
        const double tolerance=std::max(.05,1500./rate);
        if(nextBlockMs<0.||rate!=blockRate||std::abs(startMs-nextBlockMs)>tolerance)
            lastBucket=-1;
        nextBlockMs=startMs+double(frames)*1000./rate;blockRate=rate;
    }
    void push(int64_t ms,float hz,float goal,float cents,float confidence,float reference,float level) noexcept {
        if(ms<0||ms>2147483647LL)return;
        const auto generation=epoch.load();const int64_t bucket=ms/bucketMs;
        // Keep the first voiced observation, not necessarily the first hop.
        // A backward seek must invalidate deduplication even in the same bucket.
        const bool same=lastEpoch==generation&&lastBucket==bucket&&ms>=lastMs;
        lastMs=ms;
        const float peak=capturePeak(level);
        const bool raised=same&&peak>lastPeak;
        lastPeak=same?std::max(lastPeak,peak):peak;
        const auto updatePeak=[&]{
            if(!raised)return;
            auto& slot=slots[size_t(bucket)%capacity];
            slot.seq.fetch_add(1);slot.level.store(lastPeak);slot.seq.fetch_add(1);
            revision.fetch_add(1);
        };
        if(same&&lastValid){updatePeak();return;}
        const auto midi=[reference](float f){
            if(!std::isfinite(f)||!std::isfinite(reference)||f<=0||reference<=0)return -1.f;
            const float n=69.f+12.f*std::log2(f/reference);
            return n>=0&&n<=127?n:-1.f;
        };
        const bool eligible=std::isfinite(level)&&std::isfinite(confidence)&&level>.002f&&confidence>.35f;
        const float note=eligible?midi(hz):-1.f;
        const bool valid=note>=0;
        if(same&&!valid){updatePeak();return;}
        lastEpoch=generation;lastBucket=bucket;lastValid=valid;
        auto& slot=slots[size_t(bucket)%capacity];
        slot.seq.fetch_add(1);slot.ms.store(ms);slot.generation.store(generation);
        slot.pitch.store(valid?note:-1.f);slot.target.store(valid?midi(goal):-1.f);
        slot.cents.store(valid&&std::isfinite(cents)?cents:0.f);slot.level.store(lastPeak);slot.seq.fetch_add(1);
        // A page becomes visible only after its first frame is published.
        const auto page=(size_t(bucket)%capacity)/pageSize;
        if(pageEpoch[page].load(std::memory_order_relaxed)!=generation)pageEpoch[page].store(generation);
        revision.fetch_add(1);
    }
    // Message thread only. Each returned frame is coherent; a frame being
    // written is skipped until the next snapshot. Never lock the producer.
    bool read(std::vector<Frame>& dest,uint64_t& seen) const {
        const auto rev=revision.load();if(rev==seen)return false;
        const auto generation=epoch.load();dest.clear();dest.reserve(capacity);
        for(size_t page=0;page<pageEpoch.size();++page){
            if(pageEpoch[page].load()!=generation)continue;
            for(size_t i=page*pageSize;i<(page+1)*pageSize;++i){const auto& s=slots[i];const auto seq=s.seq.load();
            if(seq&1u||s.generation.load()!=generation)continue;
            Frame f{s.ms.load(),s.pitch.load(),s.target.load(),s.cents.load(),s.level.load()};
            if(s.seq.load()==seq&&f.ms>=0)dest.push_back(f);
            }
        }
        if(epoch.load()!=generation){dest.clear();return false;}
        // Slot order is already chronological until the ring wraps. The
        // common single-wrap case needs only a rotation, not a full sort.
        const auto earlier=[](const Frame& a,const Frame& b){return a.ms<b.ms;};
        const auto split=std::is_sorted_until(dest.begin(),dest.end(),earlier);
        if(split!=dest.end()){
            if(dest.back().ms<dest.front().ms&&std::is_sorted(split,dest.end(),earlier))
                std::rotate(dest.begin(),split,dest.end());
            else std::sort(dest.begin(),dest.end(),earlier);
        }
        seen=rev;return true;
    }
private:
    struct Slot{std::atomic<uint64_t> seq{0},generation{0};std::atomic<int64_t> ms{-1};std::atomic<float> pitch{-1},target{-1},cents{0},level{0};};
    static constexpr size_t pageSize=256;
    static_assert(capacity%pageSize==0);
    std::array<std::atomic<uint64_t>,capacity/pageSize> pageEpoch{};
    std::unique_ptr<Slot[]> slots;
    std::atomic<uint64_t> epoch{1},revision{0};
    double nextBlockMs=-1.,blockRate=0.;
    int64_t lastBucket=-1,lastMs=-1;uint64_t lastEpoch=0;bool lastValid=false;float lastPeak=0.f;
};
} // namespace humtune::graph
