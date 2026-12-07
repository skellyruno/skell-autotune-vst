#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace humtune::graph {
// Processor-owned pitch telemetry, not an audio recording. A host-time
// bucket is replaced on replay, so rewinding does not erase the whole take.
// 8192 x 15 ms = 122.88 seconds of noncolliding capture. No callback allocation.
class Capture {
public:
    static constexpr int64_t bucketMs=15;
    static constexpr size_t capacity=8192;
    struct Frame {int64_t ms=-1;float pitch=-1,target=-1,cents=0;};
    Capture():slots(std::make_unique<Slot[]>(capacity)){}
    void clear() noexcept {epoch.fetch_add(1);revision.fetch_add(1);}
    void push(int64_t ms,float hz,float goal,float cents,float confidence,float reference,float level) noexcept {
        if(ms<0||ms>2147483647LL)return;
        const auto generation=epoch.load();const int64_t bucket=ms/bucketMs;
        if(lastEpoch==generation&&lastBucket==bucket)return;
        lastEpoch=generation;lastBucket=bucket;
        const auto midi=[reference](float f){return f>0&&reference>0&&std::isfinite(f)?69.f+12.f*std::log2(f/reference):-1.f;};
        const float note=midi(hz);const bool valid=level>.002f&&confidence>.35f&&note>=0&&note<=127;
        auto& slot=slots[size_t(bucket)%capacity];
        slot.seq.fetch_add(1);slot.ms.store(ms);slot.generation.store(generation);
        slot.pitch.store(valid?note:-1.f);slot.target.store(valid?midi(goal):-1.f);
        slot.cents.store(valid&&std::isfinite(cents)?cents:0.f);slot.seq.fetch_add(1);
        revision.fetch_add(1);
    }
    // Message thread only. Each returned frame is coherent; a frame being
    // written is skipped until the next snapshot. Never lock the producer.
    bool read(std::vector<Frame>& dest,uint64_t& seen) const {
        const auto rev=revision.load();if(rev==seen)return false;
        const auto generation=epoch.load();dest.clear();dest.reserve(capacity);
        for(size_t i=0;i<capacity;++i){const auto& s=slots[i];const auto seq=s.seq.load();
            if(seq&1u||s.generation.load()!=generation)continue;
            Frame f{s.ms.load(),s.pitch.load(),s.target.load(),s.cents.load()};
            if(s.seq.load()==seq&&f.ms>=0)dest.push_back(f);
        }
        if(epoch.load()!=generation){dest.clear();return false;}
        std::sort(dest.begin(),dest.end(),[](auto a,auto b){return a.ms<b.ms;});seen=rev;return true;
    }
private:
    struct Slot{std::atomic<uint64_t> seq{0},generation{0};std::atomic<int64_t> ms{-1};std::atomic<float> pitch{-1},target{-1},cents{0};};
    std::unique_ptr<Slot[]> slots;
    std::atomic<uint64_t> epoch{1},revision{0};
    int64_t lastBucket=-1;uint64_t lastEpoch=0;
};
} // namespace humtune::graph
