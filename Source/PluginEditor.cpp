#include "PluginEditor.h"
#include <cmath>
#include "SkellyTuneRunes.h"

namespace {
const juce::StringArray kNoteNames{"C",  "C#", "D",  "D#", "E",  "F",
                                   "F#", "G",  "G#", "A",  "A#", "B"};

// Which piano keys are "black"
constexpr bool isBlackKey(int idx) {
  return idx == 1 || idx == 3 || idx == 6 || idx == 8 || idx == 10;
}

class SettingsRow final : public juce::PopupMenu::CustomComponent {
public:
  SettingsRow(juce::String label, bool checked, std::function<void()> action,
              juce::Colour textColour, float scale)
      : CustomComponent(false), caption(std::move(label)), active(checked),
        colour(textColour), zoom(scale) {
    button.setTitle(caption);
    button.setAccessible(true);
    button.onClick = [this, action = std::move(action)] {
      action();
      active = !active;
      repaint();
    };
    addAndMakeVisible(button);
  }
  void getIdealSize(int& width, int& height) override {
    const juce::Font font(juce::FontOptions(juce::jmax(11.5f,14*zoom)));
    width = juce::jmax(170,juce::roundToInt(158*zoom),
        juce::roundToInt(humtune::measureLabel(font,caption)+38*zoom+4));
    height = juce::jmax(24,juce::roundToInt(29*zoom));
  }
  void resized() override { button.setBounds(getLocalBounds()); }
  void paintOverChildren(juce::Graphics& g) override {
    auto area = getLocalBounds().reduced(juce::roundToInt(8 * zoom), 1);
    if (button.isOver() || button.hasKeyboardFocus(false)) {
      g.setColour(colour.withAlpha(.12f));
      g.fillRoundedRectangle(area.toFloat(), 4.0f);
    }
    g.setColour(colour);
    g.setFont(juce::Font(juce::FontOptions(juce::jmax(11.5f,14 * zoom))));
    auto mark = area.removeFromRight(juce::roundToInt(18 * zoom)).toFloat();
    g.drawFittedText(caption, area, juce::Justification::centredLeft, 1, .88f);
    if (active) {
      const auto c = mark.getCentre();
      juce::Path check;
      check.startNewSubPath(c.x - 5 * zoom, c.y);
      check.lineTo(c.x - 1 * zoom, c.y + 4 * zoom);
      check.lineTo(c.x + 6 * zoom, c.y - 4 * zoom);
      g.strokePath(check, juce::PathStrokeType(1.8f * zoom));
    }
  }
private:
  struct RowButton final : juce::Button {
    RowButton() : Button("Setting") {}
    void paintButton(juce::Graphics&, bool, bool) override {}
  } button;
  juce::String caption;
  bool active;
  juce::Colour colour;
  float zoom;
};

} // namespace

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------
HumHouseVocalTuneEditor::HumHouseVocalTuneEditor(HumHouseVocalTuneProcessor &p)
    : AudioProcessorEditor(p), proc(p) {
  setOpaque(true);
  setLookAndFeel(&lnf);
  addMouseListener(this,true);
  enableBtn.getProperties().set("powerButton", true);

  addAndMakeVisible(orb);
  graph.setName("Live pitch graph");
  graph.onEdit=[this](humtune::GraphEditStore::Record edit){return proc.addGraphEdit(edit);};
  graph.onGroup=[this](const auto& before,const auto& after){return proc.replaceGraphGroup(before,after);};
  graph.onUndo=[this]{return proc.undoGraphEdit();};
  graph.onRedo=[this]{return proc.redoGraphEdit();};
  graph.onClearCapture=[this]{proc.clearGraphCapture();};
  graph.onSplit=[this](int64_t at){return proc.splitGraphEdit(at);};
  graph.onJoin=[this](int64_t at){return proc.joinGraphEdit(at);};
  graph.onErase=[this](int64_t at){return proc.eraseGraphEdit(at);};
  graph.getEdit=[this](int slot){return proc.graphEdit(slot);};
  addChildComponent(graph);
  auto &apvts = proc.getAPVTS();
  // --- Knobs ---
  setupKnob(speedKnob, "RETUNE SPEED",
            "How fast the pitch snaps to the note. Turn right for faster.\n0 = "
            "instant (hard tune), 100 = "
            "slow and natural.");
  setupKnob(humanizeKnob, "HUMANIZE",
            "Preserves up to 18 cents of expression on held notes; new notes retain fast correction.");
  setupKnob(formantKnob, "FORMANT SHIFT",
            "Shift vocal resonance independently of the tuned note. "
            "Turn left / down for deeper, darker tone; right / up for higher, brighter tone. "
            "0 st is neutral; double-click to reset.");
  formantKnob.setDoubleClickReturnValue(true, 0.0);
  formantKnob.setMouseDragSensitivity(150);
  formantKnob.setNumDecimalPlacesToDisplay(1);
  formantKnob.setTitle("Formant shift: deeper to brighter (wide offset)");
  formantKnob.getProperties().set("bipolarDial", true);
  formantKnob.getProperties().set("blackDial", true);

  setupKnob(referenceFreqKnob, "PITCH REF",
            "What frequency the note A4 is tuned to. 440 Hz is the standard.");
  referenceFreqKnob.setTextValueSuffix(" Hz");
  referenceFreqKnob.setSliderStyle(juce::Slider::LinearVertical);
  referenceFreqKnob.setSliderSnapsToMousePosition(false);
  referenceFreqKnob.setWantsKeyboardFocus(true);
  referenceFreqKnob.setTooltip("Drag up/down to adjust. Double-click resets to 440 Hz. Right-click or Enter to type a frequency.");
  referenceFreqKnob.onNumericEdit=[this]{editReferenceFrequency();};
  referenceEditor.setName("A4 numeric entry");
  referenceEditor.setMultiLine(false);
  referenceEditor.setReturnKeyStartsNewLine(false);
  referenceEditor.setInputRestrictions(7,"0123456789.");
  referenceEditor.setJustification(juce::Justification::centred);
  referenceEditor.onReturnKey=[this]{finishReferenceFrequencyEdit(true);};
  referenceEditor.onEscapeKey=[this]{finishReferenceFrequencyEdit(false);};
  referenceEditor.onFocusLost=[this]{finishReferenceFrequencyEdit(true);};
  addChildComponent(referenceEditor);
  referenceFreqKnob.getProperties().set("referenceReadout", true);
  referenceFreqKnob.setScrollWheelEnabled(true);
  referenceFreqKnob.setNumDecimalPlacesToDisplay(1);
  referenceFreqKnob.setDoubleClickReturnValue(true, 440.0);
  referenceFreqKnob.setColour(juce::Slider::textBoxBackgroundColourId,
                              lnf.palette.bgDark);
  referenceFreqKnob.setColour(juce::Slider::textBoxTextColourId,
                              lnf.palette.textValue);
  referenceFreqKnob.setColour(juce::Slider::textBoxOutlineColourId,
                              lnf.palette.accentDeep);
  referenceFreqLabel.setText("A4 REFERENCE", juce::dontSendNotification);
  referenceFreqLabel.setJustificationType(juce::Justification::centredLeft);
  referenceFreqLabel.setColour(juce::Label::textColourId, lnf.palette.textDim);
  addAndMakeVisible(referenceFreqLabel);

  speedAtt = std::make_unique<SliderAttach>(apvts, "retune", speedKnob);
  speedKnob.setDoubleClickReturnValue(true, 0.0);
  humanizeAtt = std::make_unique<SliderAttach>(apvts, "humanize", humanizeKnob);
  formantAtt = std::make_unique<SliderAttach>(apvts, "formantShiftWide", formantKnob);
  formantValue.setName("Formant shift number");
  formantValue.getProperties().set("compactReadout",true);
  formantValue.setBorderSize(juce::BorderSize<int>(0));
  formantValue.setJustificationType(juce::Justification::centred);
  formantValue.setInterceptsMouseClicks(false, false);
  addAndMakeVisible(formantValue);
  formantKnob.onValueChange = [this] {
    const double value = formantKnob.getValue();
    const auto amount = (value > 0.05 ? juce::String("+") : juce::String())
                       + juce::String(value, 1) + " st";
    formantValue.setText(amount, juce::dontSendNotification);
  };
  formantKnob.onValueChange();
  referenceFreqAtt =
      std::make_unique<SliderAttach>(apvts, "referenceFreq", referenceFreqKnob);
  for (auto* step : {&referenceDown, &referenceUp}) {
    const bool up = step == &referenceUp;
    step->setTitle(up ? "Raise A4 reference" : "Lower A4 reference");
    step->getProperties().set("referenceStep", true);
    step->getProperties().set("a4StackedStep", true);
    step->setName(up ? "A4 increase" : "A4 decrease");
    step->onClick = [this, up] {
      const auto interval = referenceFreqKnob.getInterval();
      referenceFreqKnob.setValue(referenceFreqKnob.getValue() + (up ? interval : -interval),
                                 juce::sendNotificationSync);
    };
    addAndMakeVisible(*step);
  }
  for (auto* value : {&retuneValue, &humanizeValue}) {
    value->setJustificationType(juce::Justification::centred);
    value->setInterceptsMouseClicks(false, false);
    value->getProperties().set("majorReadout", true);
    value->setName(value == &retuneValue ? "Retune number" : "Humanize number");
    addAndMakeVisible(*value);
  }
  speedKnob.onValueChange = [this] {
    retuneValue.setText(juce::String(juce::roundToInt(100 * (1 - speedKnob.getValue()))),
                        juce::dontSendNotification);
  };
  humanizeKnob.onValueChange = [this] {
    humanizeValue.setText(juce::String(juce::roundToInt(100 * humanizeKnob.getValue())),
                          juce::dontSendNotification);
    orb.humanize = static_cast<float>(humanizeKnob.getValue());
    orb.repaint();
  };
  speedKnob.onValueChange();
  humanizeKnob.onValueChange();

  // Expose only the requested seven scales, without renumbering persisted IDs.
  for (int i : humtune::RootKeyPicker::visibleScales)
    scaleBox.addItem(humtune::ScaleQuantizer::name(i), i + 1);
  scaleBox.addSeparator();
  scaleBox.addItem("Custom",1000);
  scaleBox.setTextWhenNothingSelected("-");
  refreshScaleReadout(proc.hasSelection(HumHouseVocalTuneProcessor::ScaleSelected)?currentScaleType():-1);
  scaleBox.onChange = [this]() {
    if(scaleBox.getSelectedId()==1000){
      proc.chooseCustomScale();
      applyScaleFromControls();return;
    }
    chooseNamedScale(scaleBox.getSelectedId()-1);
  };
  scaleBox.onPreview=[this](int id){previewScale=id>0&&id<1000?id-1:-1;previewNotes(previewRoot,previewScale);};
  scaleBox.setName("Scale selector");
  addAndMakeVisible(scaleBox);

  enableBtn.setName("Plugin power");
  enableBtn.setTooltip("Turn pitch correction on or off.");
  addAndMakeVisible(enableBtn);
  enableAtt = std::make_unique<ButtonAttach>(apvts, "enabled", enableBtn);
  enableBtn.onClick=[this]{refreshPowerVisuals(enableBtn.getToggleState());};

  // --- Voice range: the lowest note the tuner follows. Lower notes need more
  // delay. ---
  rangeBox.addItem("Soprano", 5);
  rangeBox.addItem("Alto / Tenor", 3);
  rangeBox.addItem("Low Male", 2);
  rangeBox.setTextWhenNothingSelected("-");
  rangeBox.setTooltip(
      "Soprano: 180 Hz; Alto/Tenor: 100 Hz; Low Male: 80 Hz. A new "
      "selection uses "
      "its own range.");
  rangeBox.setName("Voice range");
  addAndMakeVisible(rangeBox);
  refreshVoiceType(
      proc.hasSelection(HumHouseVocalTuneProcessor::VoiceSelected)?
      static_cast<int>(proc.getAPVTS().getRawParameterValue("range")->load()):-1);
  rangeBox.onChange = [this] {
    const int choice = rangeBox.getSelectedId() - 1;
    if (choice != 1 && choice != 2 && choice != 4)
      return;
    auto *parameter = proc.getAPVTS().getParameter("range");
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(
        parameter->convertTo0to1(static_cast<float>(choice)));
    parameter->endChangeGesture();
    proc.chooseSelection(HumHouseVocalTuneProcessor::VoiceSelected,true);
    refreshVoiceType(choice);
    // An explicit new voice selection must use that voice's actual floor.
    // Existing sessions retain their stored low-note protection until edited.
    if (auto *protection = proc.getAPVTS().getParameter("rangeProtection")) {
      protection->beginChangeGesture();
      protection->setValueNotifyingHost(0.0f);
      protection->endChangeGesture();
    }
  };

  // --- Key (root note) ---
  rootNoteBox.addItemList(kNoteNames, 1);
  rootNoteBox.getProperties().set("keyReadout", true);
  rootNoteBox.addSeparator();rootNoteBox.addItem("None",1000);
  rootNoteBox.setTextWhenNothingSelected("-");
  rootNoteBox.setFlats(proc.getPreferFlats());
  graph.setFlats(proc.getPreferFlats());
  rootNoteBox.onSpellingChanged=[this](bool flats){proc.setPreferFlats(flats);graph.setFlats(flats);updatePianoLabels(flats);};
  rootNoteBox.onPreview=[this](int pc){previewRoot=pc;previewNotes(previewRoot,previewScale);};
  rootNoteBox.setSelectedId(proc.hasSelection(HumHouseVocalTuneProcessor::KeySelected)?currentRoot()+1:0,juce::dontSendNotification);
  rootNoteBox.setTooltip("Select a key in the Flats or Sharps grid. Spelling does not change pitch. None clears the key.");
  rootNoteBox.setName("Root note");
  addAndMakeVisible(rootNoteBox);
  rootNoteLabel.setText("KEY", juce::dontSendNotification);
  rootNoteLabel.setJustificationType(juce::Justification::centredRight);
  rootNoteLabel.setColour(juce::Label::textColourId, lnf.palette.textDim);
  addAndMakeVisible(rootNoteLabel);
  rootNoteBox.onChange=[this]{
    const int id=rootNoteBox.getSelectedId();
    if(id==1000){proc.chooseSelection(HumHouseVocalTuneProcessor::KeySelected,false);applyScaleFromControls();return;}
    if(id<1||id>12)return;
    if(auto* parameter=proc.getAPVTS().getParameter("rootNote")){
      parameter->beginChangeGesture();
      parameter->setValueNotifyingHost(parameter->convertTo0to1(float(id-1)));
      parameter->endChangeGesture();
    }
    proc.chooseSelection(HumHouseVocalTuneProcessor::KeySelected,true);
    applyScaleFromControls();
  };

  // Host automation and GUI edits keep the piano projection in sync with the
  // scale/key.
  lastAppliedScale = proc.hasSelection(HumHouseVocalTuneProcessor::ScaleSelected)?currentScaleType():-1;
  lastAppliedRoot = proc.hasSelection(HumHouseVocalTuneProcessor::KeySelected)?currentRoot():-1;

  lastCustom=proc.usesCustomScale();
  // --- Piano keys: lit = the tuner may snap to this note ---
  for (int i = 0; i < 12; ++i) {
    auto &btn = noteButtons[static_cast<size_t>(i)];
    btn.setButtonText(humtune::RootKeyPicker::noteName(i,proc.getPreferFlats()));
    btn.setName("Piano key " + kNoteNames[i]);
    btn.setClickingTogglesState(true);
    btn.setToggleState(false, juce::dontSendNotification);
    btn.setTooltip("Click to allow or block this note.\nDimmed keys are excluded; "
                   "green indicators mark allowed notes.");
    // Tell the look-and-feel to draw this as a piano key (1 = white, 2 = black)
    btn.getProperties().set("pianoKey", isBlackKey(i) ? 2 : 1);
    addAndMakeVisible(btn);

    noteAtts[static_cast<size_t>(i)] =
        std::make_unique<ButtonAttach>(apvts, "note" + juce::String(i), btn);
    btn.onUserEdit=[this]{
      // A manually edited mask can return to a named scale only on an exact
      // match at the selected root; no heuristic changes to pitch targets.
      if(proc.hasSelection(HumHouseVocalTuneProcessor::KeySelected)){
        std::array<bool,12> mask{};for(size_t k=0;k<mask.size();++k)mask[k]=noteButtons[k].getToggleState();
        for(int scale:humtune::RootKeyPicker::visibleScales)if(mask==humtune::ScaleQuantizer::approximateMask(scale,currentRoot())){chooseNamedScale(scale);return;}
      }
      proc.chooseCustomScale();applyScaleFromControls();
    };
  }


  // Readable at the design size, with proportional resizing.
  setResizable(true, true);
  setResizeLimits(420, 384, 1050, 960);
  if (auto *c = getConstrainer())
    c->setFixedAspectRatio(static_cast<double>(kDesignW) /
                           static_cast<double>(kDesignH));
  setSize(476, 435);

  appearanceButton.setName("Cycle theme");
  appearanceButton.setTooltip("Skell emblem — click to cycle themes.");
  appearanceButton.getProperties().set("themeEmblem", true);
  appearanceButton.setMouseClickGrabsKeyboardFocus(false);
  appearanceButton.setWantsKeyboardFocus(false);
  addAndMakeVisible(appearanceButton);
  appearanceButton.onClick = [this] {
    proc.setUiTheme((proc.getUiTheme() + 1) % 5);
    themeNotificationPending = true;
    themeChangedAt = juce::Time::getMillisecondCounterHiRes();
    applyAppearance();
  };
  settingsButton.setName("Settings");
  settingsButton.setTooltip("Classic and motion settings. Formant shift adds no fixed audio delay.");
  settingsButton.getProperties().set("settingsGear", true);
  addAndMakeVisible(settingsButton);
  settingsButton.onClick = [this] {
    juce::PopupMenu menu;
    menu.setLookAndFeel(&lnf);
    const auto safe = juce::Component::SafePointer<HumHouseVocalTuneEditor>(this);
    menu.addItem(11, "Classic: native minimum", false, true);
    menu.addItem("Graph", true, graphMode,
        [safe] { if(safe!=nullptr) safe->setGraphMode(!safe->isGraphMode()); });
    menu.addCustomItem(3, std::make_unique<SettingsRow>("Reduce motion", proc.getReducedMotion(),
        [safe] {
          if (safe == nullptr) return;
          safe->proc.setReducedMotion(!safe->proc.getReducedMotion());
          safe->proc.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
        }, lnf.palette.bodyText, scaleFactor()));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&settingsButton)
                           .withParentComponent(this));
  };
  applyAppearance();
  refreshPowerVisuals(enableBtn.getToggleState());
  lastAnimationTick = juce::Time::getMillisecondCounterHiRes();
  startTimerHz(30);
}

HumHouseVocalTuneEditor::~HumHouseVocalTuneEditor() {
  stopTimer();
  removeMouseListener(this);
  referenceEditor.onFocusLost=nullptr;
  referenceEditor.onReturnKey=nullptr;
  referenceEditor.onEscapeKey=nullptr;
  finishReferenceFrequencyEdit(false);
  juce::PopupMenu::dismissAllActiveMenus();
  if (themeNotificationPending)
    proc.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
  setLookAndFeel(nullptr);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
void HumHouseVocalTuneEditor::setupKnob(juce::Slider &knob,
                                        const juce::String &text,
                                        const juce::String &tooltip) {
  knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  knob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
  knob.setMouseDragSensitivity(220);
  knob.setName(text);
  knob.setTooltip(tooltip);
  addAndMakeVisible(knob);
}

void HumHouseVocalTuneEditor::refreshVoiceType(int voice) {
  lastDisplayedVoice = voice;
  rangeBox.setTooltip(voice==5?
      "Legacy extended Low Male range retained from this project or host automation.":
      "Soprano: 180 Hz; Alto/Tenor: 100 Hz; Low Male: 80 Hz. A new selection uses its own range.");
  if(voice<0)rangeBox.setSelectedId(0,juce::dontSendNotification);
  // Preserve the existing range-5 state and automation, but fold its
  // display into Low Male. Refresh must never write a host parameter.
  else if (voice == 5)
    rangeBox.setSelectedId(2, juce::dontSendNotification);
  else if (voice == 1 || voice == 2 || voice == 4)
    rangeBox.setSelectedId(voice + 1, juce::dontSendNotification);
  else
    rangeBox.setText("Legacy range " + juce::String(voice + 1),
                     juce::dontSendNotification);
}

int HumHouseVocalTuneEditor::currentScaleType() const {
  const int extension =
      static_cast<int>(*proc.getAPVTS().getRawParameterValue("scaleExtension"));
  return extension > 0 ? extension + 2
                       : static_cast<int>(*proc.getAPVTS().getRawParameterValue(
                             "scaleType"));
}

int HumHouseVocalTuneEditor::currentRoot() const {
  return static_cast<int>(*proc.getAPVTS().getRawParameterValue("rootNote"));
}

void HumHouseVocalTuneEditor::updatePianoLabels(bool flats){
  for(int i=0;i<12;++i)noteButtons[size_t(i)].setButtonText(humtune::RootKeyPicker::noteName(i,flats));
}
void HumHouseVocalTuneEditor::previewNotes(int root,int scale){
  std::array<bool,12> mask{};
  if(root>=0||scale>=0){
    if(root<0)root=currentRoot();
    if(scale<0&&!proc.usesCustomScale()&&proc.hasSelection(HumHouseVocalTuneProcessor::ScaleSelected))scale=currentScaleType();
    if(root>=0&&scale>=0)mask=humtune::ScaleQuantizer::approximateMask(scale,root);
    else if(root>=0)mask[size_t(root)]=true;
  }
  for(size_t i=0;i<mask.size();++i){auto& key=noteButtons[i];if(bool(key.getProperties().getWithDefault("preview",false))!=mask[i]){key.getProperties().set("preview",mask[i]);key.repaint();}}
}
void HumHouseVocalTuneEditor::chooseNamedScale(int scale){
  if(!humtune::RootKeyPicker::isVisibleScale(scale))return;
  auto& state=proc.getAPVTS();
  if(scale<3){if(auto* p=state.getParameter("scaleType"))p->setValueNotifyingHost(p->convertTo0to1(float(scale)));
    if(auto* p=state.getParameter("scaleExtension"))p->setValueNotifyingHost(p->convertTo0to1(0.f));}
  else if(auto* p=state.getParameter("scaleExtension"))p->setValueNotifyingHost(p->convertTo0to1(float(scale-2)));
  proc.chooseSelection(HumHouseVocalTuneProcessor::ScaleSelected,true);applyScaleFromControls();
}
void HumHouseVocalTuneEditor::refreshScaleReadout(int scale) {
  if(proc.usesCustomScale()){scaleBox.setSelectedId(1000,juce::dontSendNotification);scaleBox.setTooltip("Custom piano mask. Choose a named scale to replace it.");return;}
  if(scale>=0&&!humtune::RootKeyPicker::isVisibleScale(scale)){
    const juce::String name=humtune::ScaleQuantizer::name(scale);
    scaleBox.setText("Legacy: "+name,juce::dontSendNotification);
    scaleBox.setTooltip("Restored legacy scale: "+name+". Choose a current scale to replace it.");
  }else{
    scaleBox.setSelectedId(scale+1,juce::dontSendNotification);
    scaleBox.setTooltip("Choose a named scale or Custom to retain the piano mask.");
  }
}

void HumHouseVocalTuneEditor::applyScaleFromControls() {
  const int scale=proc.hasSelection(HumHouseVocalTuneProcessor::ScaleSelected)?currentScaleType():-1;
  const int root=proc.hasSelection(HumHouseVocalTuneProcessor::KeySelected)?currentRoot():-1;
  proc.refreshNamedScaleKeys();
  lastAppliedScale=scale;lastAppliedRoot=root;lastCustom=proc.usesCustomScale();
  refreshScaleReadout(scale);
  rootNoteBox.setSelectedId(root+1,juce::dontSendNotification);
  repaint();
}

// The message-thread timer observes root/scale automation. No editor listener
// posts message-queue work from a host's audio-thread parameter callback.

// ---------------------------------------------------------------------------
// Material appearance shared by the editor and child controls
// ---------------------------------------------------------------------------
void HumHouseVocalTuneEditor::applyAppearance() {
  appearanceTheme = proc.getUiTheme();
  lnf.setTheme(appearanceTheme);
  for (auto* value : {&retuneValue, &humanizeValue})
    value->setColour(juce::Label::textColourId,
                     lnf.palette.textValue);
  formantValue.setColour(juce::Label::textColourId, lnf.palette.textValue);
  orb.accent = lnf.palette.orbTint;
  orb.metalHigh = lnf.palette.metalHigh;
  orb.metalLow = lnf.palette.metalLow;
  rootNoteLabel.setColour(juce::Label::textColourId, lnf.palette.bodyText);
  referenceFreqLabel.setColour(juce::Label::textColourId, lnf.palette.bodyText);
  referenceFreqKnob.setColour(juce::Slider::textBoxTextColourId,
                              lnf.palette.textValue);
  referenceFreqKnob.setColour(juce::Slider::textBoxOutlineColourId,
                              lnf.palette.edge);
  backdrop = {};
  appearanceButton.setTooltip("Cycle theme: " + juce::StringArray{"Graphite","Steel","Forest","Bronze","Red"}[appearanceTheme]);
  sendLookAndFeelChange();
  orb.repaint();
  graph.setAccent(appearanceTheme==1?lnf.palette.accentBright:lnf.palette.orbTint);
  graph.setMaterial(lnf.palette.graphBackground,lnf.palette.edge);
  repaint();
}

void HumHouseVocalTuneEditor::mouseDown(const juce::MouseEvent& e){
  if(referenceEditor.isVisible()&&e.eventComponent!=&referenceEditor&&!referenceEditor.isParentOf(e.eventComponent)
     && !(e.mods.isPopupMenu()&&(e.eventComponent==&referenceFreqKnob||referenceFreqKnob.isParentOf(e.eventComponent))))
    finishReferenceFrequencyEdit(true);
}
void HumHouseVocalTuneEditor::editReferenceFrequency() {
  if(!referenceFreqKnob.isEnabled()||graphMode)return;
  referenceEditor.setBounds(referenceFreqKnob.getBounds());
  referenceEditor.setFont(juce::Font(juce::FontOptions(juce::jmax(10.5f,14.5f*scaleFactor())).withStyle("Bold")));
  referenceEditor.setColour(juce::TextEditor::backgroundColourId, lnf.palette.bgDark);
  referenceEditor.setColour(juce::TextEditor::textColourId, lnf.palette.textValue);
  referenceEditor.setColour(juce::TextEditor::outlineColourId, lnf.palette.edge);
  referenceEditor.setColour(juce::TextEditor::focusedOutlineColourId, lnf.palette.accentBright);
  referenceEditor.setText(juce::String(referenceFreqKnob.getValue(),1),false);
  referenceEditor.setVisible(true);
  referenceEditor.toFront(true);
  referenceEditor.grabKeyboardFocus();
  referenceEditor.selectAll();
}

void HumHouseVocalTuneEditor::finishReferenceFrequencyEdit(bool commit) {
  if(!referenceEditor.isVisible())return;
  const auto value=referenceEditor.getText().trim();
  referenceEditor.setVisible(false);
  if(!commit||value.isEmpty()||!value.containsOnly("0123456789.")||value.indexOfChar('.')!=value.lastIndexOfChar('.'))return;
  const double hz=value.getDoubleValue();
  if(std::isfinite(hz)&&hz>=400.&&hz<=480.)
    referenceFreqKnob.setValue(hz,juce::sendNotificationSync);
}

void HumHouseVocalTuneEditor::refreshPowerVisuals(bool powered){
  if(!powered)finishReferenceFrequencyEdit(false);
  for(auto* knob:{&speedKnob,&humanizeKnob,&formantKnob}){knob->getProperties().set("tuneBypassed",!powered);knob->repaint();}
  graph.setBypassed(!powered);
  orb.bypassed=!powered;orb.reducedMotion=!powered||proc.getReducedMotion();
  if(!powered){orb.activity=0.f;orb.motionLevel=0.f;orb.pitchLock=0.f;orb.correctionEnergy=0.f;}
  orb.repaint();repaint();
}
void HumHouseVocalTuneEditor::setGraphMode(bool enabled) {
  finishReferenceFrequencyEdit(false);
  graphMode=enabled;
  for(auto* c:std::array<juce::Component*,10>{&orb,&speedKnob,&humanizeKnob,&formantKnob,
      &referenceFreqKnob,&retuneValue,&humanizeValue,&formantValue,&referenceUp,&referenceDown})
    c->setVisible(!enabled);
  for(auto& key:noteButtons)key.setVisible(!enabled);
  graph.setVisible(enabled);
  if(enabled)graph.toFront(false);
  repaint();
}

void HumHouseVocalTuneEditor::timerCallback() {
  if (!isShowing()) return;
  const auto now = juce::Time::getMillisecondCounterHiRes();
  const float elapsed = static_cast<float>(juce::jlimit(0.0, .08, (now - lastAnimationTick) * .001));
  lastAnimationTick = now;
  if (themeNotificationPending && now - themeChangedAt >= 180) {
    themeNotificationPending = false;
    proc.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
  }

  const int previousDetected = displayDetectedMidi;
  const int previousTarget = displayTargetMidi;
  const bool powered = enableBtn.getToggleState();
  const bool powerChanged = powered != lastPowered;
  if (powerChanged) {
    lastPowered = powered;
    // Bypass is audible, not a modal lockout. Keep settings and graph editable.
    refreshPowerVisuals(powered);
  }

  displayConfidence = powered ? proc.getConfidence() : 0;
  displayDetectedMidi = powered ? proc.getDetectedMidiNote() : -1;
  displayTargetMidi = powered ? proc.getTargetMidiNote() : -1;
  displayInputLevel = powered ? proc.getInputLevel() : 0;
  const float wantedGlow=powered&&!proc.getReducedMotion()?std::sqrt(juce::jlimit(0.f,1.f,displayInputLevel*3.5f)):0.f;
  knobFeedback+=(wantedGlow-knobFeedback)*(1.f-std::exp(-elapsed/.10f));
  if(wantedGlow==0.f&&knobFeedback<.025f)knobFeedback=0.f;
  if(std::abs(knobFeedback-lastGlow)>.018f||(knobFeedback==0.f&&lastGlow!=0.f)){
    lastGlow=knobFeedback;
    for(auto* knob:{&speedKnob,&humanizeKnob,&formantKnob}){knob->getProperties().set("signalGlow",knobFeedback);if(!graphMode)knob->repaint();}
  }
  graph.setBypassed(!powered);
  if(graphMode){const auto stamp=proc.getGraphHostMs();
    if(stamp>=0)graph.syncCapture(proc.getGraphCapture(),stamp,proc.isGraphTransportPlaying());
    else if(powered)graph.push(proc.getDetectedHz(),proc.getTargetHz(),proc.getCorrectionCents(),
        displayConfidence,static_cast<float>(referenceFreqKnob.getValue()),displayInputLevel,elapsed);
  }
  signalFeedback.update(proc.getDetectedHz(),proc.getTargetHz(),proc.getCorrectionCents(),
      displayConfidence,displayInputLevel,displayDetectedMidi,displayTargetMidi,elapsed,powered);
  orb.correctionEnergy=signalFeedback.correction;
  orb.pitchLock=signalFeedback.locked;
  orb.hasPitchFeedback=true;
  const float legacyFormant=proc.getAPVTS().getRawParameterValue("formantShift")->load();
  if(std::abs(legacyFormant-displayedLegacyFormant)>.05f){
    displayedLegacyFormant=legacyFormant;
    auto tooltip=juce::String("Wide formant shift: -12 to +12 st. Double-click resets this offset.");
    if(std::abs(legacyFormant)>.05f)tooltip+=" Existing legacy shift: "+juce::String(legacyFormant,1)+" st (preserved).";
    formantKnob.setTooltip(tooltip);
  }
  const int voice=proc.hasSelection(HumHouseVocalTuneProcessor::VoiceSelected)?
      static_cast<int>(proc.getAPVTS().getRawParameterValue("range")->load()):-1;
  // A ComboBox change callback is asynchronous. Refresh only on a real
  // parameter change, so a timer tick cannot replace a pending user selection.
  if (voice != lastDisplayedVoice)
    refreshVoiceType(voice);
  // Reflect host automation and presets. Only rewrite the keyboard when the
  // named scale or root actually changes, so a user's manual key mask is not
  // overwritten.
  const int scaleVal=proc.hasSelection(HumHouseVocalTuneProcessor::ScaleSelected)?currentScaleType():-1;
  const int root=proc.hasSelection(HumHouseVocalTuneProcessor::KeySelected)?currentRoot():-1;
  if(scaleVal!=lastAppliedScale||root!=lastAppliedRoot||lastCustom!=proc.usesCustomScale())applyScaleFromControls();
  // Closed selector hover previews the current key/scale too. Popup hover
  // owns the preview until dismissal, and never changes APVTS note values.
  if(!rootNoteBox.isPopupActive()&&!scaleBox.popupOpen()){
    const int hoverRoot=rootNoteBox.isMouseOver(true)&&root>=0?root:-1;
    const int hoverScale=scaleBox.isMouseOver(true)&&scaleVal>=0&&!proc.usesCustomScale()?scaleVal:-1;
    if(previewRoot!=hoverRoot||previewScale!=hoverScale){previewRoot=hoverRoot;previewScale=hoverScale;previewNotes(previewRoot,previewScale);}
  }

  if (appearanceTheme != proc.getUiTheme())
    applyAppearance();
  rootNoteBox.setFlats(proc.getPreferFlats());
  graph.setFlats(proc.getPreferFlats());
  const bool motion = powered && !proc.getReducedMotion();
  const bool motionChanged = orb.reducedMotion == motion;
  orb.bypassed = !powered;
  orb.reducedMotion = !motion;
  const float active = motion && displayInputLevel > .002f
                           ? std::sqrt(juce::jlimit(0.0f, 1.0f, displayInputLevel * 3.5f))
                           : 0.0f;
  const float oldActivity = orb.activity;
  orb.activity += (1.0f - std::exp(-elapsed / (active > oldActivity ? .025f : .12f)))
                  * (active - oldActivity);
  if (!motion || orb.activity < .003f)
    orb.activity = 0;
  orb.motionLevel = orb.activity * (.6f + .4f * juce::jlimit(0.0f, 1.0f, displayConfidence));
  orb.phase = std::fmod(orb.phase + .49 * elapsed * (3.0 + 20.0 * orb.activity),
                        juce::MathConstants<double>::twoPi * 100.0);
  orb.intensity = .75f + .25f * static_cast<float>(speedKnob.getValue());
  if (motion)
    orb.sweepPhase = std::fmod(orb.sweepPhase + 1.55 * elapsed * (.42 + 1.2 * speedKnob.getValue()
                                        + 1.75 * orb.activity) * (signalFeedback.direction < -.08f ? -1.0 : 1.0),
                               juce::MathConstants<double>::twoPi);
  // Near-idle sweep stays visible at 15 Hz, while audio can animate at 30 Hz.
  if (!graphMode && (powerChanged || motionChanged || (motion &&
      now - lastOrbRepaint >= (orb.activity > 0.015f ? 30.0 : 65.0)))) {
    lastOrbRepaint = now;
    orb.repaint();
    repaint(juce::Rectangle<float>(24, 382, 652, 56)
                .transformedBy(juce::AffineTransform::scale(scaleFactor()))
                .getSmallestIntegerContainer());
  }

  const float illumination = .3f + .77f * orb.activity;
  if (std::abs(illumination - lnf.illumination) >= .025f || powerChanged || motionChanged) {
    lnf.illumination = illumination;
    lnf.flare = orb.activity;
    lnf.lightPhase = static_cast<float>(orb.phase);
    // The cached ceramic dial no longer consumes illumination or flare.
    // Do not redraw three static knobs on each voice-envelope change.
  }

  for (int i = 0; i < 12; ++i) {
    auto &key = noteButtons[static_cast<size_t>(i)];
    const bool target = displayTargetMidi >= 0 && i == displayTargetMidi % 12;
    const bool oldTarget = previousTarget >= 0 && i == previousTarget % 12;
    const bool markerMoved = previousDetected != displayDetectedMidi
        && ((previousDetected >= 0 && i == previousDetected % 12)
            || (displayDetectedMidi >= 0 && i == displayDetectedMidi % 12));
    if (target != oldTarget)
      key.getProperties().set("target", target);
    if (target != oldTarget || markerMoved)
      key.repaint();
  }
}

// ---------------------------------------------------------------------------
// Paint (everything is drawn in design coordinates and scaled)
// ---------------------------------------------------------------------------
void HumHouseVocalTuneEditor::paintBackdrop(juce::Graphics &g) {
  const float scale = scaleFactor();
  const auto &p = lnf.palette;
  // Requested all-black background: solid #000000 in every theme.
  // Retain physical finish ONLY inside the actual material panels.
  g.setColour(juce::Colours::black);
  g.fillAll();
  g.addTransform(juce::AffineTransform::scale(scale));
  auto text = [&](juce::String value, int x, int y, int w, int h, float size,
                  juce::Colour colour,
                  juce::Justification align = juce::Justification::centred) {
    g.setColour(colour);
    // Physical-pixel font floor at compact zoom; decorative tiny captions
    // remain subordinate. Fitted single lines respect their design boxes.
    const float floor=(size>=10.f?8.7f:6.8f)/scale;
    const float fitted=juce::jmin(float(h)-.5f,juce::jmax(size,floor));
    g.setFont(juce::Font(juce::FontOptions(fitted).withStyle("Bold")));
    g.drawFittedText(value, x, y, w, h, align, 1, .82f);
  };
  auto panel = [&](juce::Rectangle<float> bounds, juce::Colour fill,
                   float radius) {
    g.setColour(juce::Colours::black.withAlpha(.12f));
    g.fillRoundedRectangle(bounds.translated(0, 2), radius);
    juce::ColourGradient satin(fill.darker(.24f), bounds.getX(), bounds.getY(),
                               fill.darker(.10f), bounds.getX(), bounds.getBottom(), false);
    satin.addColour(.09,fill.interpolatedWith(juce::Colours::white,.022f));
    satin.addColour(.68,fill);
    g.setGradientFill(satin);
    g.fillRoundedRectangle(bounds, radius);
    // Fine bead-blasted satin: deterministic, irregular low-amplitude grain.
    // Cached in the backdrop at display resolution, no periodic stripes.
    if(bounds.getHeight()>200.f){
      static const auto grain=[] {
        juce::Image im(juce::Image::ARGB,256,128,true);
        juce::Image::BitmapData pixels(im,juce::Image::BitmapData::writeOnly);
        std::uint32_t seed=0x82be491du;
        for(int y=0;y<128;++y)for(int x=0;x<256;++x){
          seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
          const auto a=static_cast<juce::uint8>((seed>>24)%8);
          pixels.setPixelColour(x,y,(seed&1?juce::Colours::white:juce::Colours::black).withAlpha(a));
        }
        return im;
      }();
      juce::Graphics::ScopedSaveState clippedPanel(g);
      juce::Path clip;clip.addRoundedRectangle(bounds.reduced(1.f),radius-1.f);
      g.reduceClipRegion(clip);
      g.setTiledImageFill(grain,0,0,.50f);g.fillPath(clip);
    }
    g.setColour(juce::Colour(0xff050605));
    g.drawRoundedRectangle(bounds, radius, 1.5f);
    juce::ColourGradient edgeLight(p.metalHigh.withAlpha(.17f),0,bounds.getY(),p.metalHigh.withAlpha(.035f),0,bounds.getBottom(),false);
    g.setGradientFill(edgeLight);
    g.drawRoundedRectangle(bounds.reduced(1.25f),radius-1.f,.85f);
    g.setColour(juce::Colours::black.withAlpha(.32f));
    g.drawLine(bounds.getX()+radius,bounds.getY()+2.f,bounds.getRight()-radius,bounds.getY()+2.f,1.4f);
  };
  // One shared geometry serves all four materials.
  g.setColour(juce::Colour(0xff202220).interpolatedWith(p.edge,p.materialMix));
  g.drawRoundedRectangle(1, 1, kDesignW - 2, kDesignH - 2, 12, 1);
  for (auto point :
       {juce::Point<float>(13, 13), juce::Point<float>(687, 13),
        juce::Point<float>(13, kDesignH - 13), juce::Point<float>(687, kDesignH - 13)}) {
    juce::ColourGradient screw(p.metalHigh, point.x - 5, point.y - 5,
                               p.metalLow, point.x + 5, point.y + 5, false);
    g.setGradientFill(screw);
    g.fillEllipse(point.x - 5, point.y - 5, 10, 10);
    g.setColour(p.bgDark);
    g.drawLine(point.x - 2, point.y + 2, point.x + 2, point.y - 2, 1);
  }
  // Open header: no nested panel behind the wordmark.
  // A single uppercase word; hard two-tone break at the SKELLY/TUNE
  // glyph boundary, so TUNE is green without adding a space.
  const juce::Font brandFont(juce::FontOptions(juce::jmax(17.f,11.f/scale)).withStyle("Bold"));
  g.setFont(brandFont);
  const float skellyWidth = humtune::measureLabel(brandFont,"SKELLY");
  const float fullWidth = humtune::measureLabel(brandFont,"SKELLYTUNE");
  const float colourSplit = fullWidth > 0.0f
      ? juce::jlimit(.01f, .99f, skellyWidth / fullWidth) : .60f;
  juce::ColourGradient logo(p.textBright, 72, 32,
                            p.accentBright, 72 + fullWidth, 32, false);
  logo.addColour(juce::jmax(0.0f, colourSplit - .002f), p.textBright);
  logo.addColour(juce::jmin(1.0f, colourSplit + .002f), p.accentBright);
  g.setGradientFill(logo);
  g.drawText("SKELLYTUNE", 72, 23, 148, 26,
             juce::Justification::centredLeft, false);
  text("PITCH CORRECTION", 73, 48, 142, 14, 9, p.textDim,
       juce::Justification::centredLeft);

  panel({24, 84, 652, 286}, p.surface, 12);
  // Broad light falloff across the recessed metal face, not an exterior
  // glow. Restrict the finish to the interior; retain true-black chassis.
  {
    juce::Graphics::ScopedSaveState surfaceState(g);
    juce::Path inset;inset.addRoundedRectangle(26.f,86.f,648.f,282.f,10.f);
    g.reduceClipRegion(inset);
    juce::ColourGradient broadLight(p.metalHigh.withAlpha(.030f+.035f*p.materialMix),190,100,
        p.metalHigh.withAlpha(0.f),620,365,true);
    g.setGradientFill(broadLight);g.fillPath(inset);
    juce::ColourGradient falloff(juce::Colours::transparentBlack,350,175,
        juce::Colours::black.withAlpha(.21f),350,368,false);
    g.setGradientFill(falloff);g.fillPath(inset);
    // The shared recessed panel frame owns the edge; no duplicate border.
  }
  text("RETUNE", 36, 138, 160, 20, 14, p.bodyText.interpolatedWith(p.textDim,.42f));
  text("HUMANIZE", 504, 138, 160, 20, 14, p.bodyText.interpolatedWith(p.textDim,.42f));
  text("KEY", 386, 4, 52, 20, 11, p.textDim, juce::Justification::centredLeft);
  text("SCALE", 450, 4, 154, 20, 11, p.textDim,
       juce::Justification::centredLeft);
  text("INPUT TYPE", 234, 4, 140, 20, 11, p.textDim,
       juce::Justification::centredLeft);
  // One glass instrument chamber. No graph, octave captions or pitch
  // badges. Controls remain readable above the floating rune school.
  {
    juce::Graphics::ScopedSaveState chamber(g);
    const juce::Rectangle<float> tank(24,382,652,56);
    juce::Path wall;wall.addRoundedRectangle(tank,6.f);
    g.setColour(juce::Colour(0xff010402));g.fillPath(wall);
    g.reduceClipRegion(wall);
    // Dark rear wall with curved thickness, pale glass shoulder and
    // green caustic on the floor. Only the cached backdrop draws these.
    juce::ColourGradient volume(p.chamberTint,350,384,
        juce::Colour(0xff010503),350,438,false);
    volume.addColour(.35,juce::Colour(0xff020906));
    volume.addColour(.77,juce::Colour(0xff07150b));
    g.setGradientFill(volume);g.fillPath(wall);
    for(const auto region : {skellytune::runes::left,skellytune::runes::right}) {
      const juce::Rectangle<float> r(region.x,region.y,region.w,region.h);
      juce::ColourGradient caustic(p.accent.withAlpha(.075f),r.getCentreX(),r.getBottom()+2,
          juce::Colours::transparentBlack,r.getCentreX(),r.getCentreY()-8,true);
      g.setGradientFill(caustic);g.fillEllipse(r.expanded(4,0));
      juce::Path shelf;
      shelf.startNewSubPath(r.getX(),r.getBottom()-5);
      shelf.cubicTo(r.getX()+r.getWidth()*.27f,r.getBottom()+2,
                   r.getX()+r.getWidth()*.77f,r.getBottom()+1,r.getRight(),r.getBottom()-6);
      g.setColour(p.accent.withAlpha(.085f));g.strokePath(shelf,juce::PathStrokeType(1.f));
      // A few subtle fixed internal bubbles give scale without another grid.
      for(int i=0;i<5;++i) {
        const float x=r.getX()+r.getWidth()*(.08f+.175f*i),y=r.getY()+r.getHeight()*(.34f+.10f*(i%3));
        const float d=2.0f+(i%3)*.9f;
        g.setColour(juce::Colour(0xffb9efc8).withAlpha(.085f));
        g.drawEllipse(x,y,d,d,.55f);
      }
    }
    juce::ColourGradient glassLip(juce::Colour(0xffc8e5cd).withAlpha(.25f),350,383,
        juce::Colours::transparentBlack,350,395,false);
    g.setGradientFill(glassLip);g.fillRoundedRectangle(tank.reduced(1.f),5.f);
    g.setColour(p.metalHigh.withAlpha(.20f));
    g.drawRoundedRectangle(tank.reduced(1.7f),4.5f,.8f);
    // A shallow dark control bed connects the Formant knob to its readout;
    // feather into the glass instead of adding another decorative ring.
    juce::ColourGradient bed(juce::Colour(0xff0b110d),350,410,
        juce::Colours::transparentBlack,443,410,true);
    g.setGradientFill(bed);g.fillRoundedRectangle({239.f,385.f,205.f,49.f},7.f);
    g.setColour(juce::Colour(0xff090b09));g.drawRoundedRectangle(tank,6.f,1.2f);
  }
  text("FORMANT", 245, 399, 70, 22, 12.f, p.bodyText.interpolatedWith(p.textDim,.35f));
  text("A4", 464, 386, 33, 22, 11.f, p.textDim);
  // The piano itself is the note selector; no redundant heading or wasted row.
  panel({24, 446, 652, 168}, p.bgDark.interpolatedWith(p.bgPanel,p.materialMix), 8);
}

void HumHouseVocalTuneEditor::paint(juce::Graphics &g) {
  if (!backdrop.isValid()) {
    const float displayScale = juce::Component::getApproximateScaleFactorForComponent(this);
    const float rasterScale = juce::jlimit(1.0f, 1.5f, displayScale);
    backdrop = juce::Image(juce::Image::RGB, juce::roundToInt(getWidth() * rasterScale),
                           juce::roundToInt(getHeight() * rasterScale), true);
    juce::Graphics imageGraphics(backdrop);
    imageGraphics.addTransform(juce::AffineTransform::scale(rasterScale));
    paintBackdrop(imageGraphics);
  }
  g.setOpacity(1.f);
  g.drawImage(backdrop, getLocalBounds().toFloat());
  if(graphMode)return;
  const auto scale=scaleFactor();
  const auto physical=[scale](skellytune::runes::Region r){
    return juce::Rectangle<float>(r.x*scale,r.y*scale,r.w*scale,r.h*scale).getSmallestIntegerContainer();
  };
  if(!g.getClipBounds().intersects(physical({24,382,652,56})))return;
  if(runeRasterWidth!=getWidth())rebuildRuneSprites();
  // Cached, individually rotated glyphs at this editor size. Render
  // only small sprite blits, with independent drift and apparent depth.
  for(int bank=0;bank<2;++bank) {
    juce::Graphics::ScopedSaveState glass(g);
    const auto area=bank?skellytune::runes::right:skellytune::runes::left;
    g.reduceClipRegion(physical(area));
    for(int i=bank?skellytune::runes::leftCount:0;
        i<(bank?skellytune::runes::count:skellytune::runes::leftCount);++i) {
      const auto& glyph=runeSprites[static_cast<size_t>(i)];
      if(!glyph.isValid())continue;
      const auto s=skellytune::runes::sample(runeSchool[static_cast<size_t>(i)],
                                            orb.phase,orb.activity,orb.reducedMotion||orb.bypassed);
      const float distance=bank?(s.x-area.x):(area.x+area.w-s.x);
      const float feather=juce::jlimit(.38f,1.f,distance/35.f);
      const float position=(runeSchool[static_cast<size_t>(i)].x)/area.w;
      const float response=signalFeedback.runeGain(bank,position);
      g.setOpacity(s.opacity*juce::jlimit(.15f,1.f,response)*feather);
      g.drawImageAt(glyph,juce::roundToInt(s.x*scale-glyph.getWidth()*.5f),
                          juce::roundToInt(s.y*scale-glyph.getHeight()*.5f));
    }
  }
}

void HumHouseVocalTuneEditor::rebuildRuneSprites() {
  const auto atlas=juce::ImageCache::getFromMemory(
      SkellyTuneRunes::rune_atlas_png,SkellyTuneRunes::rune_atlas_pngSize);
  if(!atlas.isValid())return;
  const float scale=scaleFactor();
  for(size_t i=0;i<runeSprites.size();++i) {
    const auto& p=runeSchool[i];
    const auto tile=atlas.getClippedImage({(p.glyph%8)*32,(p.glyph/8)*32,32,32});
    const float d=juce::jmax(3.f,p.diameter*scale);
    const int n=juce::jmax(5,juce::roundToInt(d*1.55f)+2);
    runeSprites[i]=juce::Image(juce::Image::ARGB,n,n,true);
    juce::Graphics sprite(runeSprites[i]);
    const auto green=juce::Colour(skellytune::brand::green);
    const auto tint=juce::Colour(0xff779b83).interpolatedWith(
        i%9==0?juce::Colour(0xffc4b8f4):(i%7==0?juce::Colour(0xffa4edcd):green),p.depth);
    sprite.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    const auto transform=[&](float magnification){
      return juce::AffineTransform::translation(-16.f,-16.f)
        .scaled(d*magnification/32.f).rotated(p.tilt).translated(n*.5f,n*.5f);
    };
    if(p.depth>.70f) {
      sprite.setColour(tint.withAlpha(.16f));
      sprite.drawImageTransformed(tile,transform(1.20f),true);
    }
    sprite.setColour(tint.interpolatedWith(juce::Colours::white,.08f+.34f*p.depth));
    sprite.drawImageTransformed(tile,transform(1.f),true);
  }
  runeRasterWidth=getWidth();
}

void HumHouseVocalTuneEditor::paintOverChildren(juce::Graphics &g) {
  g.addTransform(juce::AffineTransform::scale(scaleFactor()));
  if(graphMode)return;
  if (displayDetectedMidi >= 0 && enableBtn.getToggleState()) {
    const auto bounds =
        noteButtons[static_cast<size_t>(displayDetectedMidi % 12)]
            .getBounds()
            .toFloat() /
        scaleFactor();
    g.setColour(lnf.palette.heatCold);
    g.drawEllipse(bounds.getCentreX() - 4, bounds.getBottom() - 34, 8, 8, 1.8f);
  }
  if (!enableBtn.getToggleState()) {
    g.setColour(lnf.palette.textDim);
    g.setFont(juce::Font(juce::FontOptions(10.f).withStyle("Bold")));
    g.drawText("BYPASSED", 242, 345, 216, 18, juce::Justification::centred);
  }
}

void HumHouseVocalTuneEditor::resized() {
  backdrop = {};
  const float scale = scaleFactor();
  lnf.setScale(scale);
  auto rect = [scale](int x, int y, int w, int h) {
    return juce::Rectangle<int>(
        juce::roundToInt(x * scale), juce::roundToInt(y * scale),
        juce::roundToInt(w * scale), juce::roundToInt(h * scale));
  };
  // 152 * 0.90 = 136.8. Both analog knobs shrink 10% while retaining
  // their original centers, UI value readouts and APVTS mapping.
  speedKnob.setBounds(rect(47, 162, 137, 137));
  humanizeKnob.setBounds(rect(516, 162, 137, 137));
  retuneValue.setBounds(rect(40, 300, 152, 26));
  humanizeValue.setBounds(rect(508, 300, 152, 26));
  formantKnob.setBounds(rect(324, 384, 52, 52));
  formantValue.setBounds(rect(384, 398, 58, 24));
  orb.setBounds(rect(222, 102, 256, 256));
  graph.setBounds(rect(12,74,676,554));
  rootNoteBox.setBounds(rect(382, 26, 62, 30));
  scaleBox.setBounds(rect(450, 26, 154, 30));
  referenceFreqKnob.setBounds(rect(510, 385, 118, 24));
  referenceEditor.setBounds(referenceFreqKnob.getBounds());
  referenceUp.setBounds(rect(642, 385, 18, 18));   // square +
  referenceDown.setBounds(rect(642, 409, 18, 18)); // square -
  referenceFreqLabel.setVisible(false);
  rootNoteLabel.setVisible(false);
  appearanceButton.setBounds(rect(30, 22, 36, 38));
  settingsButton.setBounds(rect(619, 24, 32, 32));
  enableBtn.setBounds(rect(655, 24, 32, 32));
  rangeBox.setBounds(rect(234, 26, 140, 30));
  const int natural[] = {0, 2, 4, 5, 7, 9, 11}, sharps[] = {1, 3, 6, 8, 10},
            positions[] = {0, 1, 3, 4, 5};
  const auto edge = [&](int i) {
    return juce::roundToInt((29 + i * 642.0f / 7) * scale);
  };
  for (int i = 0; i < 7; ++i)
    noteButtons[static_cast<size_t>(natural[i])].setBounds(
        edge(i), juce::roundToInt(455 * scale), edge(i + 1) - edge(i) - 1,
        juce::roundToInt(150 * scale));
  for (int i = 0; i < 5; ++i) {
    auto &key = noteButtons[static_cast<size_t>(sharps[i])];
    key.setBounds(edge(positions[i] + 1) - juce::roundToInt(24 * scale),
                  juce::roundToInt(455 * scale), juce::roundToInt(48 * scale),
                  juce::roundToInt(98 * scale));
    key.toFront(false);
  }
}
