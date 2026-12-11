#pragma once
// Standalone integration of the exact Playground Classic Snap source.
// Shared causal formant colour has no extra audio transport.
#include "SnapCore.h"
#include "shared/CausalFormantShift.hpp"
#include "ResonanceFormantShift.h"
#include "GraphCapture.h"
#include "ScaleQuantizer.h"
#include "KeyEstimator.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace humtune {
class ClassicEngine {
public:
    static constexpr int kNumRanges=6, kDefaultRange=1;
    static constexpr std::array<float,kNumRanges> kRangeMinHz{{70.f,80.f,100.f,130.f,180.f,40.f}};
    void setRootNote(int v) noexcept { root_=((v%12)+12)%12; }
    void setScaleType(int v) noexcept { scale_=ScaleQuantizer::clampType(v); }
    void setRetuneSpeed(float v) noexcept { speed_=100.f*unit(v); }
    void setHumanize(float v) noexcept { human_=unit(v); }
    void setManualTargetMidi(int note) noexcept {setManualCorrection(note,-1,100);}
    void setManualCorrection(int note,int speedMs,int strength,int cents=0,int formant=-13,skellytune::classic::NoteContour contour={}) noexcept {
        manualMidi_=note>=24&&note<=107?note:-1;
        manualSpeed_=manualMidi_>=0?std::clamp(speedMs,-1,100):-1;
        manualStrength_=manualMidi_>=0?std::clamp(strength,0,100):100;
        manualCents_=manualMidi_>=0?std::clamp(cents,-50,50):0;
        manualFormant_=manualMidi_>=0?std::clamp(formant,-13,12):-13;
        manualContour_=manualMidi_>=0&&contour.acceptable()?contour:skellytune::classic::NoteContour{};
    }
    static float humanizeCents(float amount,float age) noexcept {
        const float x=std::clamp((age-.10f)/.40f,0.f,1.f);
        return 18.f*unit(amount)*x*x*(3.f-2.f*x);
    }
    void setFlexTune(float v) noexcept { flex_=unit(v); }
    void setGlideMilliseconds(float v) noexcept { glide_=std::clamp(std::isfinite(v)?v:0.f,0.f,500.f); }
    void setReferenceFreq(float v) noexcept { reference_=std::clamp(std::isfinite(v)?v:440.f,400.f,480.f); }
    void setNoteStabilizer(bool v) noexcept { stabilize_=v; }
    void setRangeProtection(bool v) noexcept { protectRange_=v; }
    void setVoiceRange(int v) noexcept { range_=std::clamp(v,0,kNumRanges-1); }
    void setEnabled(bool v) noexcept { enabled_=v; }
    void setFormantShiftSemitones(float v) noexcept { formant_=std::clamp(std::isfinite(v)?v:0.f,-4.f,4.f); }
    void setWideFormantSemitones(float v) noexcept { wideFormant_=std::clamp(std::isfinite(v)?v:0.f,-12.f,12.f); }
    void setCustomScale(const std::array<bool,12>& v) noexcept { mask_=v; custom_=true; }
    void clearCustomScale() noexcept { custom_=false; }

    void prepare(double rate,int) {
        rate_=std::clamp(std::isfinite(rate)?rate:48000.,8000.,192000.);
        core_.prepare(rate_,2);
        colour_.prepare(rate_,true);
        wideColour_.prepare(rate_);
        for(auto& lane:dry_)lane.assign(size_t(std::ceil(.050*rate_))+2,0.f);
        pos_=0; fade_=0.f; pitchBlend_=1.f; fadeStep_=1.f/float(std::max(1,int(std::lround(.006*rate_))));
        latency_=0;
        detected_.store(0.f);target_.store(-1);fineTargetHz_.store(0.f);confidence_.store(0.f);cents_.store(0.f);referenceReadback_.store(reference_);
        key_.reset();keySamples_=0;publishKey();
        prepared_=true;
        refreshMask();
        configure();
        latency_=core_.actualDelaySamples();
        core_.reset();
    }
    int getLatencySamples() const noexcept { return latency_; }
    float getDetectedHz() const noexcept { return detected_.load(std::memory_order_relaxed); }
    float getConfidence() const noexcept { return confidence_.load(std::memory_order_relaxed); }
    double effectiveHumanizeCents() const noexcept {return core_.effectiveHumanizeCents();}
    float getCorrectionCents() const noexcept { return cents_.load(std::memory_order_relaxed); }
    int getTargetMidiNote() const noexcept { return target_.load(std::memory_order_relaxed); }
    float getTargetMidiFloat() const noexcept {
        const float hz=fineTargetHz_.load(std::memory_order_relaxed);
        return hz>0.f?69.f+12.f*std::log2(hz/referenceReadback_.load(std::memory_order_relaxed)):float(getTargetMidiNote());
    }
    int getDetectedMidiNote() const noexcept {
        const float hz=getDetectedHz(),ref=referenceReadback_.load(std::memory_order_relaxed);
        return hz>0.f?int(std::lround(69.+12.*std::log2(double(hz)/ref))):-1;
    }
    float getTargetHz() const noexcept {
        const float fine=fineTargetHz_.load(std::memory_order_relaxed);if(fine>0.f)return fine;
        const int note=getTargetMidiNote();
        return note>=0?referenceReadback_.load(std::memory_order_relaxed)*std::exp2(float(note-69)/12.f):0.f;
    }
    KeyEstimator::Estimate getAutoKeyEstimate() const noexcept {
        KeyEstimator::Estimate e;
        e.root=keyRoot_.load();e.minor=keyMinor_.load();e.confidence=keyConfidence_.load();
        e.evidenceSeconds=keyEvidence_.load();e.profileScore=keyScore_.load();e.scoreMargin=keyMargin_.load();
        e.distinctPitchClasses=keyDistinct_.load();e.valid=keyValid_.load();return e;
    }
    void process(float* const* io,int channels,int frames,graph::Capture* capture=nullptr,double startMs=-1.) {
        if(!prepared_||!io||channels<1||channels>2||frames<=0||!io[0]||(channels==2&&!io[1]))return;
        // Establish the scale and reference before calculating block policy.
        // The actual core parameters are applied once per 128-sample chunk.
        refreshMask();
        referenceReadback_.store(reference_,std::memory_order_relaxed);
        const bool pitchActive=activeMask_!=0||manualMidi_>=0;
        const bool formantActive=std::abs(formant_)>1.e-5f||std::abs(effectiveFormant())>1.e-5f;
        const bool wet=enabled_&&(pitchActive||formantActive);
        const auto capacity=dry_[0].size();
        const auto delay=size_t(latency_);
        const float pitchTarget=pitchActive?1.f:0.f,targetGain=wet?1.f:0.f;
        for(int offset=0;offset<frames;){
            const int count=std::min(128,frames-offset);
            float* q[2]{io[0]+offset,channels==2?io[1]+offset:nullptr};
            std::array<std::array<float,128>,2> raw{};
            for(int c=0;c<channels;++c)for(int i=0;i<count;++i){
                const float x=q[c][i];q[c][i]=raw[size_t(c)][size_t(i)]=std::isfinite(x)?std::clamp(x,-32.f,32.f):0.f;
            }
            configure(startMs>=0.?startMs+offset*1000./rate_:-1.);
            core_.process(q,channels,count);
            for(int i=0;i<count;++i){
                // Native delay is smaller than the prepared ring. Avoid a
                // variable integer division in every sample of every instance.
                const auto read=pos_>=delay?pos_-delay:capacity-(delay-pos_);
                for(int c=0;c<channels;++c)dry_[size_t(c)][pos_]=raw[size_t(c)][size_t(i)];
                // An empty piano mask is truly unpitched. Independent formant
                // colour uses the latency-aligned dry signal, with a short
                // blend when pitch correction is enabled or disabled.
                pitchBlend_+=std::clamp(pitchTarget-pitchBlend_,-fadeStep_,fadeStep_);
                const auto source=[&](int c){const float w=q[c][i],d=dry_[size_t(c)][read];
                    return pitchBlend_==1.f?w:pitchBlend_==0.f?d:d+(w-d)*pitchBlend_;};
                const auto legacy=colour_.process(source(0),channels==2?source(1):source(0));
                const auto y=wideColour_.process(legacy[0],legacy[1]);
                q[0][i]=y[0];if(channels==2)q[1][i]=y[1];
                fade_+=std::clamp(targetGain-fade_,-fadeStep_,fadeStep_);
                for(int c=0;c<channels;++c){
                    const float d=dry_[size_t(c)][read],w=std::isfinite(q[c][i])?q[c][i]:d;
                    q[c][i]=fade_==1.f?w:fade_==0.f?d:d+(w-d)*fade_;
                }
                if(++pos_==capacity)pos_=0;
            }
            const auto t=core_.telemetry();
            const float hz=t.voiced?t.inHz:0.f;
            const float midi=hz>0?69.f+12.f*std::log2(hz/reference_):-1.f;
            const float conf=t.voiced?t.conf:0.f;
            detected_.store(enabled_?hz:0.f,std::memory_order_relaxed);
            confidence_.store(enabled_?conf:0.f,std::memory_order_relaxed);
            target_.store(enabled_&&pitchActive&&t.voiced?t.targetNote:-1,std::memory_order_relaxed);
            fineTargetHz_.store(enabled_&&pitchActive&&t.voiced&&(manualCents_!=0||manualContour_.active())?t.targetHz:0.f,std::memory_order_relaxed);
            cents_.store(enabled_&&pitchActive&&t.voiced?float(1200.*std::log2(std::max(1.e-6,core_.currentRatio())))*fade_:0.f,std::memory_order_relaxed);
            const double seconds=double(count)/rate_;
            key_.advanceTime(seconds);
            if(midi>0)key_.observePitch(midi,conf,seconds);
            keySamples_+=count;if(keySamples_>=int(rate_*.1)){keySamples_=0;publishKey();}
            offset+=count;
            if(capture&&startMs>=0.){
                const double stamp=startMs+offset*1000./rate_;
                float level=0.f;
                for(int c=0;c<channels;++c)for(int j=0;j<count;++j)level=std::max(level,std::abs(raw[size_t(c)][size_t(j)]));
                if(stamp<=2147483647.)capture->push(int64_t(std::llround(stamp)),enabled_?hz:0.f,getTargetHz(),getCorrectionCents(),enabled_?conf:0.f,reference_,level);
            }
        }
    }
private:
    static float unit(float v) noexcept {return std::clamp(std::isfinite(v)?v:0.f,0.f,1.f);}
    float effectiveFormant() const noexcept{return manualFormant_==-13?wideFormant_:float(manualFormant_);}
    void refreshMask() noexcept {
        const auto notes=custom_?mask_:ScaleQuantizer::approximateMask(scale_,root_);
        activeMask_=0;for(int i=0;i<12;++i)if(notes[size_t(i)])activeMask_|=uint16_t(1u<<i);
    }
    void configure(double contourClock=-1.) {
        snap::Params p;
        p.mode=0;p.latencyMs=0.;p.mask=activeMask_;p.refHz=reference_;
        p.manualMidi=manualMidi_;p.manualCents=manualCents_;p.contour=manualContour_;p.contourClockMs=contourClock;
        p.humanize=0.;
        p.sustainHumanize=manualMidi_>=0||activeMask_==0?0.:human_;
        p.sustainRetuneBaseMs=manualMidi_>=0?0.:std::max(stabilize_?8.f:0.f,speed_);
        p.retuneMs=std::max(stabilize_?8.f:0.f,speed_)+glide_;
        if(manualMidi_>=0&&manualSpeed_>=0)p.retuneMs=manualSpeed_;
        p.minHz=protectRange_?80.:kRangeMinHz[size_t(range_)];
        const float hz=getDetectedHz(),targetHz=getTargetHz();
        const float error=hz>0.f&&targetHz>0.f?std::abs(float(1200.*std::log2(double(hz)/targetHz))):0.f;
        const float radius=6.f+42.f*(1.f-flex_),width=12.f+18.f*(1.f-flex_);
        const float x=std::clamp((error-radius)/width,0.f,1.f);
        p.amount=manualMidi_>=0?float(manualStrength_)*.01f:activeMask_==0?0.f:1.f-flex_*x*x*(3.f-2.f*x);
        core_.setParams(p);
        referenceReadback_.store(reference_,std::memory_order_relaxed);
        colour_.setSemitones(formant_);
        wideColour_.setSemitones(effectiveFormant());
    }
    void publishKey() noexcept {
        const auto e=key_.estimate();keyRoot_.store(e.root);keyMinor_.store(e.minor);
        keyConfidence_.store(e.confidence);keyEvidence_.store(e.evidenceSeconds);keyScore_.store(e.profileScore);
        keyMargin_.store(e.scoreMargin);keyDistinct_.store(e.distinctPitchClasses);keyValid_.store(e.valid);
    }
    snap::Engine core_;
    int manualMidi_=-1,manualSpeed_=-1,manualStrength_=100,manualCents_=0,manualFormant_=-13;
    skellytune::classic::NoteContour manualContour_{};
    skell::research::CausalFormantShift colour_;
    ResonanceFormantShift wideColour_;
    float wideFormant_=0.f;
    KeyEstimator key_;
    std::array<std::vector<float>,2> dry_;
    size_t pos_=0;
    double rate_=48000.;
    float speed_=0.f,human_=0.f,flex_=0.f,glide_=0.f,reference_=440.f,formant_=0.f,fade_=0.f,pitchBlend_=1.f,fadeStep_=1.f;
    int root_=0,scale_=0,range_=kDefaultRange,latency_=0,keySamples_=0;
    bool protectRange_=true,enabled_=true,stabilize_=false,custom_=false,prepared_=false;
    uint16_t activeMask_=0;
    std::array<bool,12> mask_{};
    std::atomic<float> detected_{0.f},confidence_{0.f},cents_{0.f},referenceReadback_{440.f},fineTargetHz_{0.f};
    std::atomic<int> target_{-1},keyRoot_{0},keyDistinct_{0};
    std::atomic<bool> keyMinor_{false},keyValid_{false};
    std::atomic<float> keyConfidence_{0.f},keyEvidence_{0.f},keyScore_{0.f},keyMargin_{0.f};
};
} // namespace humtune
