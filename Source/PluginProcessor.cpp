#include "PluginProcessor.h"
#include "PluginEditor.h"

// Note names for combo-box choices
static const juce::StringArray kNoteNames {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------
const std::vector<HumHouseVocalTuneProcessor::Preset>&
HumHouseVocalTuneProcessor::getPresets()
{
    static const std::vector<Preset> presets =
    {
        // name,                   speed, human, scale, stab,  formant, range
        // (speed here: 0 = instant, 1 = slowest)
        { "Hard Snap (T-Pain)",    0.00f, 0.00f, 2,    false, true,    -1 },
        { "Sharp Correct",         0.05f, 0.00f, 0,    false, true,    -1 },
        { "Natural Correct",       0.25f, 0.15f, 0,    false, true,    -1 },
        { "Gentle Touch",          0.50f, 0.30f, 0,    false, true,    -1 },
        { "Subtle Polish",         0.70f, 0.40f, 0,    false, true,    -1 },
        { "Robotic",               0.00f, 0.00f, 2,    false, false,   -1 },
        { "Live Performance",      0.15f, 0.10f, 0,    false, true,     2 },
        { "R&B Smooth",            0.10f, 0.05f, 1,    false, true,    -1 },
        { "Pop Vocal",             0.08f, 0.02f, 0,    false, true,    -1 },
        { "Trap Vocal",            0.00f, 0.00f, 1,    false, true,    -1 },
        { "Gospel Sustain",        0.20f, 0.10f, 0,    false, true,    -1 },
        { "Lo-Fi Drift",           0.60f, 0.50f, 2,    false, true,    -1 },
        // Preserve factory program index and historical name; all programs now use
        // the same fixed low-latency MetaTune 2.5 path.
        { "Studio Max (Standard)",   0.00f, 0.00f, 0,    false, true,    -1 },
    };
    return presets;
}

// ---------------------------------------------------------------------------
// Parameter layout
// ---------------------------------------------------------------------------
juce::AudioProcessorValueTreeState::ParameterLayout
HumHouseVocalTuneProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Existing retune host automation: 1 = instant, 0 = slowest.
    // Clockwise raises this stored parameter and speeds up correction.
    // The UI displays 100 * (1 - retune): 0 = instant, 100 = slow.
    // Do not invert this knob or alter its saved-session semantics.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"retune", 1}, "Retune Speed",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"humanize", 1}, "Humanize",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    // Flex-Tune is additive and defaults to zero so existing sessions keep their sound.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"flexTune", 1}, "Flex-Tune",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    // Independent target portamento; zero is deliberately neutral for legacy sessions.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"glide", 1}, "Target Glide",
        juce::NormalisableRange<float>(0.0f, 500.0f, 1.0f), 0.0f, "ms"));

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"rootNote", 1}, "Root Note", 0, 11, 0));

    // Keep the historical 0..2 Scale Type parameter untouched for saved sessions and
    // host automation. New scale families are selected through a separate extension ID.
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"scaleType", 1}, "Scale Type", 0, 2, 0));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"scaleExtension", 1}, "Scale Extension", 0,
        humtune::ScaleQuantizer::kNumScales - 3, 0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"referenceFreq", 1}, "Reference Frequency",
        juce::NormalisableRange<float>(400.0f, 480.0f, 0.1f), 440.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"noteStabilizer", 1}, "Note Stabilizer", false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"formantPreserve", 1}, "Formant Preserve", false));

    // Independent vocal-tract colour shift. The zero default is intentionally
    // neutral so prior sessions retain the existing sound until this is adjusted.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"formantShift", 1}, "Formant Shift",
        juce::NormalisableRange<float>(-4.0f, 4.0f, 0.1f), 0.0f, "st"));

    // Voice range: the lowest note the tuner follows. Lower notes need more delay.
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"range", 1}, "Voice Range", 0, humtune::ClassicEngine::kNumRanges - 1,
        humtune::ClassicEngine::kDefaultRange));

    // Default ON: selected high-voice ranges must not silently discard the
    // fundamental of a low/mid voice. Users can turn it OFF for the original
    // shorter transport delay on truly high voices. Existing IDs are untouched.
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"rangeProtection", 1}, "Catch Low Notes", true));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"enabled", 1}, "Enabled", true));

    // Hidden from the current editor but retained so older sessions/automation remain valid.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"inputGain", 1}, "Input Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"outputGain", 1}, "Output Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));

    // No note is enabled in a fresh instance. Root/scale parameter ranges
    // remain exactly as before for old projects and host automation.
    for (int i = 0; i < 12; ++i)
    {
        auto id = "note" + juce::String(i);
        auto name = kNoteNames[i] + " On";
        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{id, 1}, name, false));
    }

    // Append rather than renumber the old parameter inventory. The legacy ±4 st
    // control retains its exact normalized host mapping and sound.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"formantShiftWide", 1}, "Formant Shift (Wide)",
        juce::NormalisableRange<float>(-12.f, 12.f, .1f), 0.f, "st"));
    return { params.begin(), params.end() };
}

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------
HumHouseVocalTuneProcessor::HumHouseVocalTuneProcessor()
    : AudioProcessor(BusesProperties()
          .withInput ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    cacheParameterRefs();
    registerPresetTracking(true);
    skellKeyLink_.join();
    startTimerHz(5);
}

HumHouseVocalTuneProcessor::~HumHouseVocalTuneProcessor()
{
    stopTimer();
    skellKeyLink_.leave();
    cancelPendingUpdate();
    registerPresetTracking(false);
}

void HumHouseVocalTuneProcessor::timerCallback()
{
    if (!skellKeyLink_.requested())
        skellKeyLink_.join();
    skellcore::world::MusicalTuning tuning;
    std::uint32_t version = 0;
    if (!skellKeyLink_.latestMusicalTuning(tuning, version)) {
        lastAppliedSkellKey_ = 0;
        return;
    }
    const auto contents = skellcore::world::packMusicalTuning(tuning, 1);
    if (contents == lastAppliedSkellKey_) return;

    // The piano is itself automatable: respect a custom note selection.
    // If the user left its keys matching the previous named scale, update
    // them to the newly received named scale too.
    const int oldRoot = int(parameterRefs.rootNote->load(std::memory_order_relaxed));
    const int extension = int(parameterRefs.scaleExtension->load(std::memory_order_relaxed));
    const int oldScale = extension > 0 ? extension + 2 :
        int(parameterRefs.scaleType->load(std::memory_order_relaxed));
    const auto expected = humtune::ScaleQuantizer::approximateMask(oldScale, oldRoot);
    bool manualPiano = false;
    if(customScaleRequested.load(std::memory_order_acquire))
        for (int i=0; i<12; ++i)
            manualPiano |= (parameterRefs.notes[size_t(i)]->load(std::memory_order_relaxed) > 0.5f)
                         != expected[size_t(i)];

    const auto setIfChanged = [this](const char* id, float value, float epsilon) {
        auto* p = apvts.getParameter(id);
        const auto* current = apvts.getRawParameterValue(id);
        if (p && current && std::abs(current->load(std::memory_order_relaxed)-value)>epsilon) {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(value));
            p->endChangeGesture();
        }
    };
    setIfChanged("rootNote", float(tuning.root), 0.01f);
    setIfChanged("scaleType", float(tuning.mode), 0.01f);
    setIfChanged("scaleExtension", 0.0f, 0.01f);
    setIfChanged("referenceFreq",
                 float(std::round(tuning.a4Hz()*10.0)/10.0), 0.051f);
    if (!manualPiano)
        applyScaleToKeys(tuning.mode, tuning.root);
    else {
        selectionFlags.fetch_or(KeySelected|ScaleSelected,std::memory_order_release);
        customScaleRequested.store(true,std::memory_order_release);
    }
    lastAppliedSkellKey_ = contents;
}

void HumHouseVocalTuneProcessor::parameterChanged(const juce::String& id, float)
{
    // Called from either the host's automation thread or a UI thread.
    // An atomic write is safe and does not allocate or block the audio callback.
    currentPreset.store(-1, std::memory_order_relaxed);
    if (id == "rootNote" || id == "scaleType" || id == "scaleExtension")
    {
        selectionFlags.fetch_or(id=="rootNote"?KeySelected:ScaleSelected,std::memory_order_release);
        // Explicit Custom has no named scale; changing its root label must
        // not replace or clear the user's manually chosen pitch classes.
        if(id!="rootNote"||hasSelection(ScaleSelected))customScaleRequested.store(false,std::memory_order_release);
    }
    else if(id=="range")
        selectionFlags.fetch_or(VoiceSelected,std::memory_order_release);
    else if (id.length() >= 5 && id[0] == 'n' && id[1] == 'o'
             && id[2] == 't' && id[3] == 'e' && id[4] >= '0' && id[4] <= '9'
             && !syncingNamedScaleKeys.load(std::memory_order_acquire))
        customScaleRequested.store(true, std::memory_order_release);
}

void HumHouseVocalTuneProcessor::registerPresetTracking(bool add)
{
    static constexpr const char* kParameters[] = {
        "retune", "humanize", "flexTune", "glide", "rootNote", "scaleType",
        "scaleExtension", "referenceFreq", "noteStabilizer", "formantPreserve",
        "formantShift", "range", "rangeProtection", "enabled", "inputGain", "outputGain", "formantShiftWide"
    };
    for (const auto* id : kParameters)
    {
        if (add) apvts.addParameterListener(id, this);
        else apvts.removeParameterListener(id, this);
    }
    for (int note = 0; note < 12; ++note)
    {
        const auto id = "note" + juce::String(note);
        if (add) apvts.addParameterListener(id, this);
        else apvts.removeParameterListener(id, this);
    }
}

void HumHouseVocalTuneProcessor::cacheParameterRefs()
{
    parameterRefs.retune = apvts.getRawParameterValue("retune");
    parameterRefs.humanize = apvts.getRawParameterValue("humanize");
    parameterRefs.flexTune = apvts.getRawParameterValue("flexTune");
    parameterRefs.glide = apvts.getRawParameterValue("glide");
    parameterRefs.rootNote = apvts.getRawParameterValue("rootNote");
    parameterRefs.scaleType = apvts.getRawParameterValue("scaleType");
    parameterRefs.scaleExtension = apvts.getRawParameterValue("scaleExtension");
    parameterRefs.referenceFreq = apvts.getRawParameterValue("referenceFreq");
    parameterRefs.noteStabilizer = apvts.getRawParameterValue("noteStabilizer");
    parameterRefs.formantPreserve = apvts.getRawParameterValue("formantPreserve");
    parameterRefs.formantShift = apvts.getRawParameterValue("formantShift");
    parameterRefs.formantShiftWide = apvts.getRawParameterValue("formantShiftWide");
    parameterRefs.range = apvts.getRawParameterValue("range");
    parameterRefs.rangeProtection = apvts.getRawParameterValue("rangeProtection");
    parameterRefs.enabled = apvts.getRawParameterValue("enabled");
    parameterRefs.inputGain = apvts.getRawParameterValue("inputGain");
    parameterRefs.outputGain = apvts.getRawParameterValue("outputGain");

    for (int i = 0; i < static_cast<int>(parameterRefs.notes.size()); ++i)
    {
        const auto id = "note" + juce::String(i);
        parameterRefs.notes[static_cast<size_t>(i)] = apvts.getRawParameterValue(id);
    }
}

// ---------------------------------------------------------------------------
// Prepare / Process
// ---------------------------------------------------------------------------
void HumHouseVocalTuneProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setRangeProtection(parameterRefs.rangeProtection->load(std::memory_order_relaxed) > 0.5f);
    engine.setVoiceRange(static_cast<int>(parameterRefs.range->load(std::memory_order_relaxed)));
    engine.setFormantShiftSemitones(parameterRefs.formantShift->load(std::memory_order_relaxed));
    engine.setWideFormantSemitones(parameterRefs.formantShiftWide->load(std::memory_order_relaxed));
    graphSampleRate=sampleRate;
    graphHostMs.store(-1,std::memory_order_relaxed);
    graphPlaying.store(false,std::memory_order_relaxed);
    graphCapture.beginBlock(-1.,0,sampleRate,false);
    engine.prepare(sampleRate, samplesPerBlock);
    inputGainRamp.prepare(sampleRate,juce::Decibels::decibelsToGain(parameterRefs.inputGain->load(std::memory_order_relaxed)));
    outputGainRamp.prepare(sampleRate,juce::Decibels::decibelsToGain(parameterRefs.outputGain->load(std::memory_order_relaxed)));
    reportedLatency = engine.getLatencySamples();
    setLatencySamples(reportedLatency);

}

void HumHouseVocalTuneProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                                juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // Read parameters
    // Read cached atomics with relaxed ordering: values are independent scalar controls,
    // and no pointer/map/string work is needed inside the audio callback.
    const float retune     = parameterRefs.retune->load(std::memory_order_relaxed); // 1 = fastest
    const float hum        = parameterRefs.humanize->load(std::memory_order_relaxed);
    const float flexTune   = parameterRefs.flexTune->load(std::memory_order_relaxed);
    const float glideMs    = parameterRefs.glide->load(std::memory_order_relaxed);
    const int root         = static_cast<int>(parameterRefs.rootNote->load(std::memory_order_relaxed));
    const int legacyScale  = static_cast<int>(parameterRefs.scaleType->load(std::memory_order_relaxed));
    const int extension    = static_cast<int>(parameterRefs.scaleExtension->load(std::memory_order_relaxed));
    const int scale        = extension > 0 ? extension + 2 : legacyScale;
    const float refFreq    = parameterRefs.referenceFreq->load(std::memory_order_relaxed);
    const bool stab        = parameterRefs.noteStabilizer->load(std::memory_order_relaxed) > 0.5f;
    const float formantShift = parameterRefs.formantShift->load(std::memory_order_relaxed);
    const int range        = static_cast<int>(parameterRefs.range->load(std::memory_order_relaxed));
    const bool rangeProtection = parameterRefs.rangeProtection->load(std::memory_order_relaxed) > 0.5f;
    const bool on          = parameterRefs.enabled->load(std::memory_order_relaxed) > 0.5f;
    const float inGainDb   = parameterRefs.inputGain->load(std::memory_order_relaxed);
    const float outGainDb  = parameterRefs.outputGain->load(std::memory_order_relaxed);

    // The piano keys are the scale
    std::array<bool, 12> keyMask;
    for (int i = 0; i < 12; ++i)
    {
        keyMask[static_cast<size_t>(i)] =
            parameterRefs.notes[static_cast<size_t>(i)]->load(std::memory_order_relaxed) > 0.5f;
    }

    engine.setRootNote(root);
    engine.setScaleType(scale);
    engine.setRetuneSpeed(1.0f - retune);      // the engine works in "0 = instant"
    engine.setHumanize(hum);
    engine.setFlexTune(flexTune);
    engine.setGlideMilliseconds(glideMs);
    engine.setReferenceFreq(refFreq);
    engine.setNoteStabilizer(stab);
    engine.setFormantShiftSemitones(formantShift);
    engine.setWideFormantSemitones(parameterRefs.formantShiftWide->load(std::memory_order_relaxed));
    engine.setRangeProtection(rangeProtection);
    engine.setVoiceRange(range);
    engine.setEnabled(on);

    // Host key/scale automation must work even while the editor is closed. Only
    // an explicit piano-key edit owns the custom mask. A stale keyboard projection
    // from the previous named key cannot silently override the new target scale.
    const unsigned selected=getSelectionFlags();
    if (customScaleRequested.load(std::memory_order_acquire))
        engine.setCustomScale(keyMask);
    else if ((selected & (KeySelected|ScaleSelected))==(KeySelected|ScaleSelected))
        engine.clearCustomScale();
    else
        engine.setCustomScale({});

    // Input gain
    float inGain = juce::Decibels::decibelsToGain(inGainDb);
    inputGainRamp.setTarget(inGain);
    inputGainRamp.process(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),buffer.getNumSamples());

    // Measure input level
    {
        float peak = 0.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            peak = std::max(peak, buffer.getMagnitude(ch, 0, buffer.getNumSamples()));
        inputLevel.store(peak);
    }

    // Use the same absolute host clock and edit-boundary helper as Playground.
    double hostMs=-1;
    bool playing=false;
    if(auto* head=getPlayHead())if(auto pos=head->getPosition()){
        playing=pos->getIsPlaying();
        if(auto seconds=pos->getTimeInSeconds())
            if(std::isfinite(*seconds)&&*seconds>=0&&*seconds<=2147483.647)
                hostMs=*seconds*1000.;
        if(hostMs<0)if(auto samples=pos->getTimeInSamples()){
            const double ms=double(*samples)*1000./graphSampleRate;
            if(std::isfinite(ms)&&ms>=0.&&ms<=2147483647.)
                hostMs=ms;
        }
    }
    const double editClock=playing?hostMs:-1.;
    if(pitchEdits.read(audioGraphEdits,audioGraphRevision))audioGraphCursor.invalidate();
    const int channels=buffer.getNumChannels(), frames=buffer.getNumSamples();
    graphCapture.beginBlock(hostMs,frames,graphSampleRate,on&&playing&&channels>=1&&channels<=2);
    if(channels>=1&&channels<=2)for(int offset=0;offset<frames;){
        const double stamp=editClock<0?-1.:editClock+offset*1000./graphSampleRate;
        const auto edit=audioGraphCursor.resolve(audioGraphEdits,stamp);
        engine.setManualCorrection(edit.targetMidi,edit.speedMs,edit.strength,edit.cents,edit.formant,edit.contour);
        const int count=audioGraphCursor.framesUntilBoundary(editClock,offset,frames-offset,graphSampleRate);
        float* segment[]={buffer.getWritePointer(0,offset),channels==2?buffer.getWritePointer(1,offset):nullptr};
        engine.process(segment,channels,count,on&&playing&&hostMs>=0?&graphCapture:nullptr,stamp);offset+=count;
    }
    graphHostMs.store(hostMs<0?-1:static_cast<int64_t>(std::llround(hostMs+(playing?frames*1000./graphSampleRate:0.))),std::memory_order_relaxed);
    graphPlaying.store(playing,std::memory_order_relaxed);
    // Native fixed sample delay is set in prepareToPlay; no latency automation.

    // Output gain
    float outGain = juce::Decibels::decibelsToGain(outGainDb);
    outputGainRamp.setTarget(outGain);
    outputGainRamp.process(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),buffer.getNumSamples());

    // Measure output level
    {
        float peak = 0.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            peak = std::max(peak, buffer.getMagnitude(ch, 0, buffer.getNumSamples()));
        outputLevel.store(peak);
    }
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------
int HumHouseVocalTuneProcessor::getNumPrograms()
{
    return static_cast<int>(getPresets().size());
}

void HumHouseVocalTuneProcessor::setCurrentProgram (int index)
{
    const auto& presets = getPresets();
    if (index < 0 || index >= static_cast<int>(presets.size()))
        return;

    // Set after broadcasting preset controls so the selector reflects this profile.
    currentPreset.store(-1, std::memory_order_relaxed);
    const auto& p = presets[static_cast<size_t>(index)];

    auto set = [&](const juce::String& id, float val)
    {
        if (auto* param = apvts.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(val));
    };

    set("retune",          1.0f - p.speed);
    set("humanize",        p.humanize);
    set("scaleType",       static_cast<float>(p.scaleType));
    set("scaleExtension",  0.0f);
    applyScaleToKeys(p.scaleType, static_cast<int>(*apvts.getRawParameterValue("rootNote")));
    set("noteStabilizer",  p.stabilizer ? 1.0f : 0.0f);
    set("formantPreserve", p.formantPreserve ? 1.0f : 0.0f);
    if (p.range >= 0) {
        selectionFlags.fetch_or(VoiceSelected,std::memory_order_release);
        set("range",       static_cast<float>(p.range));
    }
    // These controls were added after the original factory profiles. A preset
    // must not unexpectedly inherit a prior preset's Glide or Flex-Tune state.
    set("flexTune", 0.0f);
    set("glide", 0.0f);
    set("formantShift", 0.0f);
    set("formantShiftWide", 0.0f);
    currentPreset.store(index, std::memory_order_relaxed);
}

humtune::KeyEstimator::Estimate HumHouseVocalTuneProcessor::applyAutoKeyEstimate()
{
    const auto estimate = engine.getAutoKeyEstimate();
    if (!estimate.valid)
        return estimate;

    auto set = [this](const juce::String& id, float value)
    {
        if (auto* parameter = apvts.getParameter(id))
            parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    };

    // Auto-key intentionally selects the familiar 12-TET Major/Minor modes only;
    // microtonal or custom-scale choices remain user-controlled when this button is not used.
    set("rootNote", static_cast<float>(estimate.root));
    set("scaleType", estimate.minor ? 1.0f : 0.0f);
    set("scaleExtension", 0.0f);
    applyScaleToKeys(estimate.minor ? 1 : 0, estimate.root);
    return estimate;
}

void HumHouseVocalTuneProcessor::chooseSelection(Selection flag,bool selected)
{
    if(selected)selectionFlags.fetch_or(flag,std::memory_order_release);
    else selectionFlags.fetch_and(~unsigned(flag),std::memory_order_release);
    if(flag!=VoiceSelected&&!(flag==KeySelected&&usesCustomScale()&&!hasSelection(ScaleSelected))){
        customScaleRequested.store(false,std::memory_order_release);
        refreshNamedScaleKeys();
    }
    currentPreset.store(-1,std::memory_order_relaxed);
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
}

void HumHouseVocalTuneProcessor::chooseCustomScale()
{
    // Custom explicitly retains the current piano mask. Never clear it.
    selectionFlags.fetch_and(~unsigned(ScaleSelected),std::memory_order_release);
    customScaleRequested.store(true,std::memory_order_release);
    currentPreset.store(-1,std::memory_order_relaxed);
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
}

void HumHouseVocalTuneProcessor::applyScaleToKeys (int scaleType, int root)
{
    selectionFlags.fetch_or(KeySelected|ScaleSelected,std::memory_order_release);
    customScaleRequested.store(false,std::memory_order_release);
    syncingNamedScaleKeys.store(true,std::memory_order_release);
    const auto mask=humtune::ScaleQuantizer::approximateMask(scaleType,root);
    for (int i = 0; i < 12; ++i)
        if (auto* param = apvts.getParameter("note" + juce::String(i)))
            param->setValueNotifyingHost(mask[static_cast<size_t>(i)] ? 1.0f : 0.0f);
    syncingNamedScaleKeys.store(false, std::memory_order_release);
}

void HumHouseVocalTuneProcessor::refreshNamedScaleKeys()
{
    if(customScaleRequested.load(std::memory_order_acquire))return;
    const auto selected=getSelectionFlags();
    const int extension=int(parameterRefs.scaleExtension->load(std::memory_order_relaxed));
    const int scale=extension>0?extension+2:int(parameterRefs.scaleType->load(std::memory_order_relaxed));
    const int root=int(parameterRefs.rootNote->load(std::memory_order_relaxed));
    const auto mask=(selected&(KeySelected|ScaleSelected))==(KeySelected|ScaleSelected)
        ?humtune::ScaleQuantizer::approximateMask(scale,root):std::array<bool,12>{};
    syncingNamedScaleKeys.store(true,std::memory_order_release);
    for(size_t i=0;i<mask.size();++i)
        if((parameterRefs.notes[i]->load(std::memory_order_relaxed)>.5f)!=mask[i])
            if(auto* parameter=apvts.getParameter("note"+juce::String(int(i))))
                parameter->setValueNotifyingHost(mask[i]?1.f:0.f);
    syncingNamedScaleKeys.store(false,std::memory_order_release);
}

const juce::String HumHouseVocalTuneProcessor::getProgramName (int index)
{
    const auto& presets = getPresets();
    if (index < 0 || index >= static_cast<int>(presets.size()))
        return {};
    return presets[static_cast<size_t>(index)].name;
}

// ---------------------------------------------------------------------------
// State save / restore
// ---------------------------------------------------------------------------
void HumHouseVocalTuneProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("appearanceTheme",getUiTheme(),nullptr);
    state.setProperty("preferFlats",getPreferFlats(),nullptr);
    state.setProperty("reducedMotion",getReducedMotion(),nullptr);
    // Parameter values are host-managed; program identity is editor metadata.
    // Store it outside the parameter list to preserve existing automation IDs.
    state.setProperty("factoryProgramIndex", currentPreset.load(std::memory_order_relaxed), nullptr);
    state.setProperty("customScaleEnabled", customScaleRequested.load(std::memory_order_acquire), nullptr);
    state.setProperty("selectionFlags",int(getSelectionFlags()),nullptr);
    if(auto previous=state.getChildWithName("GRAPH_EDITS");previous.isValid())
        state.removeChild(previous,nullptr);
    juce::ValueTree edits("GRAPH_EDITS");edits.setProperty("version",7,nullptr);
    {const juce::ScopedLock lock(editWriter);
    const auto snapshot=pitchEdits.writerSnapshot();
    for(int i=0;i<snapshot.count;++i){
        auto e=snapshot.records[size_t(i)];if(!e.valid())continue;
        juce::ValueTree item("NOTE");item.setProperty("start",juce::var(juce::int64(e.startMs)),nullptr);
        item.setProperty("end",juce::var(juce::int64(e.endMs)),nullptr);item.setProperty("midi",e.targetMidi,nullptr);
        item.setProperty("speedMs",e.speedMs,nullptr);item.setProperty("strength",e.strength,nullptr);
        item.setProperty("cents",e.cents,nullptr);item.setProperty("formant",e.formant,nullptr);
        item.setProperty("contourAnchor",juce::int64(e.contour.anchorMs),nullptr);
        item.setProperty("contourCenter",e.contour.centerCents,nullptr);item.setProperty("contourSlope",e.contour.slopeCentsPerSec,nullptr);
        item.setProperty("driftRetention",e.contour.drift,nullptr);item.setProperty("variationRetention",e.contour.variation,nullptr);
        if(e.contour.curve.valid()){
            item.setProperty("curveStart",juce::int64(e.contour.curve.start),nullptr);item.setProperty("curveEnd",juce::int64(e.contour.curve.end),nullptr);
            const auto& c=e.contour.curve;
            // Retain nine legacy samples for older readers, while v7 retains all points.
            for(int k=0;k<c.count;++k)item.setProperty(juce::Identifier("curve"+juce::String(k)),c.cents[size_t(k*(c.points-1)/(c.count-1))],nullptr);
            if(c.points==c.capacity){item.setProperty("curvePoints",c.points,nullptr);
                for(int k=0;k<c.points;++k)item.setProperty(juce::Identifier("curveDense"+juce::String(k)),c.cents[size_t(k)],nullptr);}
        }
        if(e.contour.vibrato.valid()){
            const auto& v=e.contour.vibrato;
            item.setProperty("vibratoStart",juce::int64(v.start),nullptr);item.setProperty("vibratoEnd",juce::int64(v.end),nullptr);
            item.setProperty("vibratoRate",v.rateTenths,nullptr);item.setProperty("vibratoDepth",v.depth,nullptr);
        }
        edits.appendChild(item,nullptr);
    }
    }
    state.appendChild(edits,nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void HumHouseVocalTuneProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType()))
    {
        auto restored = juce::ValueTree::fromXml(*xml);
        // Old states may contain either retired latency switch. Strip both rather
        // than resurrecting an obsolete setting or serializing it again.
        for (const char* retired : {"lowLatencyMode", "lowLatencyFastHop"})
        {
            restored.removeProperty(juce::Identifier(retired), nullptr);
            for (int i = restored.getNumChildren() - 1; i >= 0; --i)
                if (restored.getChild(i).getProperty("id").toString() == retired)
                    restored.removeChild(i, nullptr);
        }
        // Older projects did not save program identity. Avoid falsely showing
        // Studio Max for an arbitrary restored collection of parameter values.
        const int index = static_cast<int>(restored.getProperty("factoryProgramIndex", -1));
        setUiTheme(static_cast<int>(restored.getProperty("appearanceTheme",0)));
        preferFlats.store(static_cast<bool>(restored.getProperty("preferFlats",false)),std::memory_order_relaxed);
        setReducedMotion(static_cast<bool>(restored.getProperty("reducedMotion",false)));
        // Old states must not inherit a previous instance-wide offset.
        if (!restored.getChildWithProperty("id", "formantShiftWide").isValid()) {
            juce::ValueTree neutral("PARAM");
            neutral.setProperty("id", "formantShiftWide", nullptr);
            neutral.setProperty("value", 0.f, nullptr);
            restored.appendChild(neutral, nullptr);
        }
        {
            const juce::ScopedLock lock(editWriter);humtune::GraphEditStore::Snapshot snapshot;
            const auto edits=restored.getChildWithName("GRAPH_EDITS");
            for(int i=0;i<std::min(edits.getNumChildren(),humtune::GraphEditStore::capacity);++i){
                const auto item=edits.getChild(i);
                humtune::GraphEditStore::Record record{static_cast<juce::int64>(item.getProperty("start",-1)),
                    static_cast<juce::int64>(item.getProperty("end",-1)),static_cast<int>(item.getProperty("midi",-1)),
                    static_cast<int>(item.getProperty("speedMs",-1)),static_cast<int>(item.getProperty("strength",100)),
                    static_cast<int>(item.getProperty("cents",0)),static_cast<int>(item.getProperty("formant",-13)),
                    {static_cast<juce::int64>(item.getProperty("contourAnchor",-1)),static_cast<int>(item.getProperty("contourCenter",0)),
                    static_cast<int>(item.getProperty("contourSlope",0)),static_cast<int>(item.getProperty("driftRetention",0)),static_cast<int>(item.getProperty("variationRetention",0))}};
                auto& curve=record.contour.curve;
                curve.start=static_cast<juce::int64>(item.getProperty("curveStart",-1));curve.end=static_cast<juce::int64>(item.getProperty("curveEnd",-1));
                for(int k=0;k<skellytune::classic::TargetCurve::count;++k)curve.cents[size_t(k)]=static_cast<int>(item.getProperty(juce::Identifier("curve"+juce::String(k)),0));
                if(!curve.acceptable())curve={};
                if(static_cast<int>(item.getProperty("curvePoints",0))==curve.capacity&&curve.valid()){
                    auto dense=curve;dense.points=dense.capacity;
                    for(int k=0;k<dense.points;++k)dense.cents[size_t(k)]=static_cast<int>(item.getProperty(juce::Identifier("curveDense"+juce::String(k)),201));
                    if(dense.valid())curve=dense;
                }
                auto& v=record.contour.vibrato;
                v={static_cast<juce::int64>(item.getProperty("vibratoStart",-1)),static_cast<juce::int64>(item.getProperty("vibratoEnd",-1)),static_cast<int>(item.getProperty("vibratoRate",55)),static_cast<int>(item.getProperty("vibratoDepth",0))};
                if(!v.acceptable())v={};
                if(humtune::GraphEditStore::acceptable(record))snapshot.records[size_t(snapshot.count++)]=record;
            }
            pitchEdits.restore(snapshot);
            if(edits.isValid())restored.removeChild(edits,nullptr);
        }
        graphCapture.clear();
        apvts.replaceState(restored);
        // Old sessions inferred a custom mask from any mismatch. Retain that
        // playback behavior. New sessions explicitly distinguish a manual piano
        // mask from a stale display projection after editor-closed automation.
        const int extension = static_cast<int>(parameterRefs.scaleExtension->load());
        const int scale = extension > 0 ? extension + 2
            : static_cast<int>(parameterRefs.scaleType->load());
        const int root = static_cast<int>(parameterRefs.rootNote->load());
        std::array<bool, 12> mask;
        for (size_t i = 0; i < mask.size(); ++i)
            mask[i] = parameterRefs.notes[i]->load() > 0.5f;
        const bool legacyCustom = mask != humtune::ScaleQuantizer::approximateMask(scale, root);
        const bool hasSelectionState=restored.hasProperty("selectionFlags");
        selectionFlags.store(unsigned(int(restored.getProperty("selectionFlags",7)))&7u,std::memory_order_release);
        bool custom=static_cast<bool>(restored.getProperty("customScaleEnabled",legacyCustom));
        // Pre-neutral builds treated an all-off custom piano as the named
        // scale, not silence. Preserve that legacy behavior on migration.
        if(!hasSelectionState&&!std::any_of(mask.begin(),mask.end(),[](bool v){return v;}))custom=false;
        customScaleRequested.store(custom,std::memory_order_release);
        // Restore identity last: parameter listeners may mark the replacement
        // custom while the host applies its saved values.
        currentPreset.store(index >= 0 && index < getNumPrograms() ? index : -1,
                            std::memory_order_relaxed);
    }
}

// ---------------------------------------------------------------------------
// Editor factory
// ---------------------------------------------------------------------------
bool HumHouseVocalTuneProcessor::addGraphEdit(humtune::GraphEditStore::Record edit) {
    if(!humtune::GraphEditStore::acceptable(edit))return false;
    {const juce::ScopedLock lock(editWriter);if(!pitchEdits.add(edit))return false;}
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));return true;
}
bool HumHouseVocalTuneProcessor::replaceGraphGroup(const humtune::GraphEditStore::Snapshot& originals,const humtune::GraphEditStore::Snapshot& replacements){
    {const juce::ScopedLock lock(editWriter);if(!(replacements.count==0?pitchEdits.eraseGroup(originals):pitchEdits.replaceGroup(originals,replacements)))return false;}
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));return true;
}
bool HumHouseVocalTuneProcessor::undoGraphEdit(){
    {const juce::ScopedLock lock(editWriter);if(!pitchEdits.undo())return false;}
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));return true;
}
bool HumHouseVocalTuneProcessor::redoGraphEdit(){
    {const juce::ScopedLock lock(editWriter);if(!pitchEdits.redo())return false;}
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));return true;
}
bool HumHouseVocalTuneProcessor::splitGraphEdit(int64_t at){
    {const juce::ScopedLock lock(editWriter);if(!pitchEdits.splitAt(at))return false;}
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));return true;
}
bool HumHouseVocalTuneProcessor::joinGraphEdit(int64_t at){
    {const juce::ScopedLock lock(editWriter);if(!pitchEdits.joinAt(at))return false;}
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));return true;
}
bool HumHouseVocalTuneProcessor::eraseGraphEdit(int64_t at){
    {const juce::ScopedLock lock(editWriter);if(!pitchEdits.eraseAt(at))return false;}
    updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));return true;
}

juce::AudioProcessorEditor* HumHouseVocalTuneProcessor::createEditor()
{
    refreshNamedScaleKeys();
    return new HumHouseVocalTuneEditor(*this);
}

// ---------------------------------------------------------------------------
// Plugin instantiation
// ---------------------------------------------------------------------------
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HumHouseVocalTuneProcessor();
}
