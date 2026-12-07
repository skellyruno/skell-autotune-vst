#pragma once

#include "HumHouseLookAndFeel.h"
#include "PluginProcessor.h"
#include "SkeletonOrb.h"
#include "RuneBowl.h"
#include "PitchGraphView.h"
#include "SignalFeedback.h"
#include <JuceHeader.h>

// Material-themed interface with physical dials, a voiced-activity skeleton orb,
// floating rune chamber, and a full-width scale keyboard.
// Note Stabilizer defaults off; its legacy parameter remains available for saved-session
// compatibility. Input/output gain controls are omitted from this focused interface.

class HumHouseVocalTuneEditor : public juce::AudioProcessorEditor, private juce::Timer {
  public:
    explicit HumHouseVocalTuneEditor(HumHouseVocalTuneProcessor &);
    ~HumHouseVocalTuneEditor() override;

    void paint(juce::Graphics &) override;
    void paintOverChildren(juce::Graphics &) override;
    void resized() override;
    void setGraphMode(bool enabled);
    bool isGraphMode() const noexcept { return graphMode; }

  private:
    void timerCallback() override;

    static constexpr int kDesignW = 700;
    static constexpr int kDesignH = 640;
    float scaleFactor() const { return static_cast<float>(getWidth()) / static_cast<float>(kDesignW); }

    HumHouseVocalTuneProcessor &proc;
    humtune::HumHouseLookAndFeel lnf;
    juce::TooltipWindow tooltipWindow{this, 500};

    SkeletonOrb orb;
    skellytune::feedback::Signal signalFeedback;
    PitchGraphView graph;
    bool graphMode = false;
    void editReferenceFrequency();
    void finishReferenceFrequencyEdit(bool commit);
    juce::TextEditor referenceEditor;
    juce::TextButton appearanceButton{""};
    juce::TextButton settingsButton{""};
    bool lastPowered = true;
    bool themeNotificationPending = false;
    double themeChangedAt = 0;
    double lastAnimationTick = 0;
    double lastOrbRepaint = 0;
    juce::Image backdrop;
    const std::array<skellytune::runes::Particle,skellytune::runes::count> runeSchool=skellytune::runes::school();
    std::array<juce::Image,skellytune::runes::count> runeSprites;
    int runeRasterWidth=0;
    void rebuildRuneSprites();
    void paintBackdrop(juce::Graphics &);
    int appearanceTheme = -1;
    float displayedLegacyFormant = 100.f;
    void applyAppearance();

    // Knobs
    class ReferenceSlider final : public juce::Slider {
    public:
        std::function<void()> onNumericEdit;
        void mouseDown(const juce::MouseEvent& e) override {
            editingClick=e.mods.isPopupMenu();
            if(editingClick){if(onNumericEdit)onNumericEdit();return;}
            juce::Slider::mouseDown(e);
        }
        void mouseDrag(const juce::MouseEvent& e) override {if(!editingClick)juce::Slider::mouseDrag(e);}
        void mouseUp(const juce::MouseEvent& e) override {if(!editingClick)juce::Slider::mouseUp(e);editingClick=false;}
        void mouseDoubleClick(const juce::MouseEvent& e) override {
            if(!e.mods.isPopupMenu())juce::Slider::mouseDoubleClick(e);
        }
        bool keyPressed(const juce::KeyPress& key) override {
            if(key==juce::KeyPress::returnKey){if(onNumericEdit)onNumericEdit();return true;}
            return juce::Slider::keyPressed(key);
        }
    private: bool editingClick=false;
    };
    juce::Slider speedKnob, humanizeKnob, formantKnob;
    ReferenceSlider referenceFreqKnob;

    // Labels for knobs
    juce::Label referenceFreqLabel;
    juce::TextButton referenceDown{"-"}, referenceUp{"+"};
    juce::Label retuneValue, humanizeValue, formantValue;

    // Scale selector (western scales plus optional 24-TET and Maqam modes)
    juce::ComboBox scaleBox;

    juce::ToggleButton enableBtn{"Enabled"};

    // Voice range: the lowest note the tuner follows (lower notes need more delay)
    juce::ComboBox rangeBox;

    // Key (root note) selector
    juce::ComboBox rootNoteBox;
    juce::Label rootNoteLabel;

    // Piano keyboard note buttons (C..B). Lit = the tuner may snap to this note.
    std::array<juce::TextButton, 12> noteButtons;

    // APVTS attachments
    using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttach = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    std::unique_ptr<SliderAttach> speedAtt;
    std::unique_ptr<SliderAttach> humanizeAtt, formantAtt, referenceFreqAtt;
    std::unique_ptr<ButtonAttach> enableAtt;
    std::unique_ptr<ComboAttach> rootNoteAtt;
    int lastDisplayedVoice = -1;
    void refreshVoiceType(int voice);
    int lastAppliedScale = -1;
    int lastAppliedRoot = -1;
    std::array<std::unique_ptr<ButtonAttach>, 12> noteAtts;

    // Pitch display state
    float displayConfidence = 0.0f;
    int displayDetectedMidi = -1;
    int displayTargetMidi = -1;
    float displayInputLevel = 0.0f;

    void setupKnob(juce::Slider &, const juce::String &text, const juce::String &tooltip);
    void applyScaleFromControls();
    int currentScaleType() const;
    int currentRoot() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HumHouseVocalTuneEditor)
};
