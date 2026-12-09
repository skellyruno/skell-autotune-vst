#pragma once

#include "ClassicEngine.h"
#include "GraphEditStore.h"
#include "GraphCapture.h"
#include "GainRamp.h"
#include <JuceHeader.h>
#include <SkellCore/WorldLink.h>
#include <array>
#include <atomic>

class HumHouseVocalTuneProcessor : public juce::AudioProcessor,
                                     private juce::AsyncUpdater,
                                     private juce::AudioProcessorValueTreeState::Listener,
                                     private juce::Timer
{
public:
    HumHouseVocalTuneProcessor();
    ~HumHouseVocalTuneProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool   acceptsMidi()  const override { return false; }
    bool   producesMidi() const override { return false; }
    bool   isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int  getNumPrograms() override;
    // JUCE VST3 exposes a normalized program parameter when count > 1.
    // -1 is valid internal metadata, but never a valid host program index.
    // Keep legacy program count/order and normalized host mapping unchanged.
    int getCurrentProgram() override { return std::max(0,getLegacyProgramIdentity()); }
    int getLegacyProgramIdentity() const noexcept {return currentPreset.load(std::memory_order_relaxed);}
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    bool getPreferFlats() const noexcept {return preferFlats.load(std::memory_order_relaxed);}
    void setPreferFlats(bool value) {
        if(preferFlats.exchange(value,std::memory_order_relaxed)!=value)
            updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    }
    int getUiTheme() const { return uiTheme.load(std::memory_order_relaxed); }
    void setUiTheme(int value)
    {
        uiTheme.store(juce::jlimit(0, 4, value), std::memory_order_relaxed);
    }
    bool getReducedMotion() const { return reducedMotion.load(std::memory_order_relaxed); }
    void setReducedMotion(bool value)
    {
        reducedMotion.store(value, std::memory_order_relaxed);
    }

    // Published by the audio callback; -1 means the host clock is unavailable.
    int64_t getGraphHostMs() const noexcept { return graphHostMs.load(std::memory_order_relaxed); }
    bool isGraphTransportPlaying() const noexcept { return graphPlaying.load(std::memory_order_relaxed); }
    const humtune::graph::Capture& getGraphCapture() const noexcept {return graphCapture;}
    void clearGraphCapture() noexcept {graphCapture.clear();}
    humtune::GraphEditStore::Record graphEdit(int slot) const noexcept {return pitchEdits.get(slot);}
    bool addGraphEdit(humtune::GraphEditStore::Record edit);
    bool replaceGraphGroup(const humtune::GraphEditStore::Snapshot&,const humtune::GraphEditStore::Snapshot&);
    bool undoGraphEdit();
    bool redoGraphEdit();
    bool splitGraphEdit(int64_t at);
    bool joinGraphEdit(int64_t at);
    bool eraseGraphEdit(int64_t at);
    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    humtune::KeyEstimator::Estimate getAutoKeyEstimate() const { return engine.getAutoKeyEstimate(); }
    humtune::KeyEstimator::Estimate applyAutoKeyEstimate();

    // Classic uses the same 12-semitone mask as the piano. Fractional-scale
    // definitions retain their stored IDs but are projected to semitones.
    static bool isNoteInScale (int scaleType, int root, int note)
    {
        const auto mask = humtune::ScaleQuantizer::approximateMask(scaleType, root);
        const int pc = ((note % 12) + 12) % 12;
        return mask[static_cast<size_t>(pc)];
    }

    // Refresh the piano's 12-semitone projection of the chosen named scale + key.
    void applyScaleToKeys (int scaleType, int root);
    // Non-parameter selection metadata preserves every historical normalized
    // host mapping. Fresh instances start with no named selection.
    enum Selection : unsigned { KeySelected=1u, ScaleSelected=2u, VoiceSelected=4u };
    unsigned getSelectionFlags() const noexcept {return selectionFlags.load(std::memory_order_acquire);}
    bool hasSelection(Selection flag) const noexcept {return (getSelectionFlags() & flag)!=0;}
    void chooseSelection(Selection flag,bool selected);
    void refreshNamedScaleKeys();
    bool usesCustomScale() const noexcept{return customScaleRequested.load(std::memory_order_acquire);}
    void chooseCustomScale();

    // Readbacks for editor
    float getDetectedHz()       const { return engine.getDetectedHz(); }
    float getTargetHz()         const { return engine.getTargetHz(); }
    float getCorrectionCents()  const { return engine.getCorrectionCents(); }
    float getConfidence()       const { return engine.getConfidence(); }
    int   getDetectedMidiNote() const { return engine.getDetectedMidiNote(); }
    int   getTargetMidiNote()   const { return engine.getTargetMidiNote(); }
    float getTargetMidiFloat()  const { return engine.getTargetMidiFloat(); }

    // Input/output levels for meters
    float getInputLevel()  const { return inputLevel.load(); }
    float getOutputLevel() const { return outputLevel.load(); }

    // Note names for display
    static juce::String midiNoteToName (int midiNote)
    {
        if (midiNote < 0) return "";
        static const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        int octave = (midiNote / 12) - 1;
        return juce::String(names[midiNote % 12]) + juce::String(octave);
    }

private:
    void timerCallback() override;
    std::atomic<int> uiTheme {1};
    std::atomic<bool> preferFlats {false};
    std::atomic<bool> reducedMotion {false};
    double graphSampleRate=48000.;
    humtune::GraphEditStore pitchEdits;
    humtune::graph::Capture graphCapture;
    humtune::GraphEditStore::Snapshot audioGraphEdits;
    humtune::GraphEditStore::PlaybackCursor audioGraphCursor;
    uint64_t audioGraphRevision=~uint64_t{0};
    juce::CriticalSection editWriter;
    std::atomic<int64_t> graphHostMs {-1};
    std::atomic<bool> graphPlaying {false};
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void cacheParameterRefs();
    void parameterChanged(const juce::String&, float) override;
    void registerPresetTracking(bool add);

    // Resolve APVTS IDs off the audio thread. In particular, the note-key IDs are
    // dynamic strings; constructing them in processBlock would create avoidable work.
    struct ParameterRefs
    {
        std::atomic<float>* retune = nullptr;
        std::atomic<float>* humanize = nullptr;
        std::atomic<float>* flexTune = nullptr;
        std::atomic<float>* glide = nullptr;
        std::atomic<float>* rootNote = nullptr;
        std::atomic<float>* scaleType = nullptr;
        std::atomic<float>* scaleExtension = nullptr;
        std::atomic<float>* referenceFreq = nullptr;
        std::atomic<float>* noteStabilizer = nullptr;
        std::atomic<float>* formantPreserve = nullptr;
        std::atomic<float>* formantShift = nullptr;
        std::atomic<float>* formantShiftWide = nullptr;
        std::atomic<float>* range = nullptr;
        std::atomic<float>* rangeProtection = nullptr;
        std::atomic<float>* enabled = nullptr;
        std::atomic<float>* inputGain = nullptr;
        std::atomic<float>* outputGain = nullptr;
        std::array<std::atomic<float>*, 12> notes{};
    } parameterRefs;

    // Tells the host about a latency change (must happen on the message thread)
    void handleAsyncUpdate() override { setLatencySamples(pendingLatency.load()); }
    std::atomic<int> pendingLatency { 0 };
    int reportedLatency = 0;

    // Ownership of the piano mask is independent of whether an editor exists.
    // Parameter listeners only write atomics; named-scale key synchronization
    // remains on the message thread. Persist ownership as optional state metadata.
    std::atomic<unsigned> selectionFlags {0};
    std::atomic<bool> customScaleRequested { false };
    std::atomic<bool> syncingNamedScaleKeys { false };

    juce::AudioProcessorValueTreeState apvts;
    // Receiver is always available, but sender must click SEND TO TUNE.
    skellcore::world::WorldLink skellKeyLink_{"skell.tune", "SkellyTune"};
    std::uint64_t lastAppliedSkellKey_ = 0;
    humtune::ClassicEngine engine;
    humtune::GainRamp inputGainRamp,outputGainRamp;

    std::atomic<float> inputLevel  { 0.0f };
    std::atomic<float> outputLevel { 0.0f };

    // -1 means no legacy factory profile currently owns the parameter state.
    std::atomic<int> currentPreset {-1};

    struct Preset
    {
        juce::String name;
        float speed;
        float humanize;
        int   scaleType;
        bool  stabilizer;
        bool  formantPreserve;
        int   range;        // voice range 0..5, or -1 to leave the user's choice alone
    };

    static const std::vector<Preset>& getPresets();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HumHouseVocalTuneProcessor)
};
