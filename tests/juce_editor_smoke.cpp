// Actual JUCE editor snapshots, plus real-control/appearance checks.
// Runs on Windows CI and the local Linux/Xvfb Quick4 build.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SkeletonOrb.h"
#include "SkeletonMotion.h"
#include "SkellyTuneRunes.h"
#include "HumHouseLookAndFeel.h"
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <chrono>
#include <algorithm>
#include <vector>
#if defined(SKELLYTUNE_WITH_QUICK4)
#include <quick4/Quality.h>
#endif

static int runSmoke(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceGui;
    const auto emblem=juce::Drawable::createFromImageData(SkellyTuneRunes::skell_emblem_png,
        SkellyTuneRunes::skell_emblem_pngSize);
    const auto emblemPixels=juce::ImageCache::getFromMemory(
        SkellyTuneRunes::skell_emblem_png,SkellyTuneRunes::skell_emblem_pngSize);
    if (!emblem || emblem->getDrawableBounds().isEmpty() || !emblemPixels.isValid()
        || emblemPixels.getWidth()!=220 || emblemPixels.getHeight()!=220
        || emblemPixels.getPixelAt(0,0).getAlpha()!=0) {
        std::cerr << "FAIL canonical Skell emblem asset\n"; return 52;
    }
    const auto original=humtune::loadOwnerEmblem();
    const auto trimmed=humtune::trimEmblem(original);
    if(!original.isValid()||original.getWidth()!=220||original.getHeight()!=220||
       trimmed.getWidth()!=186||trimmed.getHeight()!=178)return 70;
    // Asset fidelity: do not reconstruct faces or flood-fill the owner artwork.
    unsigned opaque=0,translucent=0;
    for(int y=0;y<220;++y)for(int x=0;x<220;++x){
        const auto px=original.getPixelAt(x,y);
        if(px!=emblemPixels.getPixelAt(x,y))return 71;
        opaque+=px.getAlpha()==255;
        translucent+=px.getAlpha()>0&&px.getAlpha()<255;
    }
    if(opaque<5000||translucent<500)return 72;
    for(int y=0;y<trimmed.getHeight();++y)for(int x=0;x<trimmed.getWidth();++x)
        if(trimmed.getPixelAt(x,y)!=original.getPixelAt(x+23,y+23))return 73;
    std::cout<<"PASS owner emblem fidelity; clean unengraved dial finish\n";
#if defined(SKELLYTUNE_HAS_BLENDER_ASSETS)
    if (!skellytune::visual::available()) {
        std::cerr << "FAIL: embedded Blender atlas could not be decoded\n";
        return 42;
    }
    auto framesStorage=std::make_unique<skellytune::visual::FigureFrames>();auto& frames=*framesStorage;
    for (const float h : {0.0f, 0.07f, .5f, .93f, 1.0f}) {
        if (!frames.update(h) || !frames.body.isValid() || !frames.head.isValid())
            return 43;
        // Verify the actual integrated rasterizer produces different poses
        // and honors reduced motion, not merely a changing phase number.
        const auto neutral=frames.articulatedBody(1.f,1.f,h,1.3,true);
        if (neutral!=frames.body) return 44;
        const auto moving=frames.articulatedBody(1.f,1.f,h,1.3,false).createCopy();
        const auto other=frames.articulatedBody(1.f,1.f,h,3.4,false);
        int different=0;
        for(int y=0;y<moving.getHeight();y+=2)
            for(int x=0;x<moving.getWidth();x+=2)
                if(moving.getPixelAt(x,y)!=other.getPixelAt(x,y)) ++different;
        if(different<30) return 45;
    }
    std::cout << "PASS embedded Blender atlas and interpolated Humanize states\n";
#endif
    // The removed controls must not be exposed even after loading old state.
    {
        auto legacyStorage=std::make_unique<HumHouseVocalTuneProcessor>();auto& legacy=*legacyStorage;
        auto state=legacy.getAPVTS().copyState();
        for(const char* id : {"lowLatencyMode", "lowLatencyFastHop"}) {
            juce::ValueTree obsolete("PARAM");
            obsolete.setProperty("id",id,nullptr);
            obsolete.setProperty("value",0.f,nullptr);
            state.appendChild(obsolete,nullptr);
        }
        juce::MemoryBlock oldState;
        juce::AudioProcessor::copyXmlToBinary(*state.createXml(),oldState);
        legacy.setStateInformation(oldState.getData(),int(oldState.getSize()));
        auto clean=legacy.getAPVTS().copyState();
        for(const char* id : {"lowLatencyMode", "lowLatencyFastHop"}) {
            if(legacy.getAPVTS().getParameter(id)!=nullptr)return 80;
            if(clean.getChildWithProperty("id",id).isValid())return 81;
        }
        legacy.prepareToPlay(48000.,512);
        const int fixedDelay=legacy.getLatencySamples();
        if(fixedDelay!=10)return 82;
        for(int i=0;i<legacy.getNumPrograms();++i) {
            legacy.setCurrentProgram(i);
            juce::AudioBuffer<float> block(2,127);
            juce::MidiBuffer midi;
            block.clear();
            legacy.processBlock(block,midi);
            if(legacy.getLatencySamples()!=fixedDelay)return 83;
        }
        legacy.releaseResources();
        std::cout<<"PASS retired latency controls, legacy state cleanup and fixed preset PDC\n";
    }
    auto processorStorage=std::make_unique<HumHouseVocalTuneProcessor>();auto& processor=*processorStorage;
    processor.prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (!editor)
    {
        std::cerr << "FAIL: OG SkellyTune editor could not be created\n";
        return 1;
    }

    // Inspect the REAL plugin's retune control, not a synthetic spare slider.
    // Approved mapping: clockwise = faster, host retune 1 = instant,
    // UI readout 0 = instant / 100 = slow, DSP engine uses 1 - retune.
    juce::Slider* speed = nullptr;
    juce::Slider* humanize = nullptr;
    juce::Slider* formant = nullptr;
    juce::Slider* a4Value = nullptr;
    juce::TextButton* plus = nullptr;
    juce::TextButton* minus = nullptr;
    juce::Button* cycleTheme = nullptr;
    juce::Component *range=nullptr,*root=nullptr,*scaleSelector=nullptr,*power=nullptr,*settings=nullptr;
    juce::Label* speedNumber = nullptr;
    juce::Label* humanizeNumber = nullptr;
    juce::Label* formantNumber = nullptr;
    SkeletonOrb* skeleton = nullptr;
    std::array<juce::Button*, 12> piano{};
    for (int i = 0; i < editor->getNumChildComponents(); ++i)
    {
        auto* child = editor->getChildComponent(i);
        if (auto* orb = dynamic_cast<SkeletonOrb*>(child))
            skeleton = orb;
        if (child->getName() == "RETUNE SPEED")
            speed = dynamic_cast<juce::Slider*>(child);
        if (child->getName() == "HUMANIZE")
            humanize = dynamic_cast<juce::Slider*>(child);
        if (child->getName() == "FORMANT SHIFT")
            formant = dynamic_cast<juce::Slider*>(child);
        if (child->getName() == "PITCH REF")
            a4Value = dynamic_cast<juce::Slider*>(child);
        if (child->getName() == "A4 increase")
            plus = dynamic_cast<juce::TextButton*>(child);
        if (child->getName() == "A4 decrease")
            minus = dynamic_cast<juce::TextButton*>(child);
        if (child->getName()=="Voice range") range=child;
        if (child->getName()=="Root note") root=child;
        if (child->getName()=="Scale selector") scaleSelector=child;
        if (child->getName()=="Plugin power") power=child;
        if (child->getName()=="Settings") settings=child;
        if (child->getName() == "Cycle theme")
            cycleTheme = dynamic_cast<juce::Button*>(child);
        if (child->getName() == "Retune number")
            speedNumber = dynamic_cast<juce::Label*>(child);
        if (child->getName() == "Humanize number")
            humanizeNumber = dynamic_cast<juce::Label*>(child);
        if (child->getName() == "Formant shift number")
            formantNumber = dynamic_cast<juce::Label*>(child);
        static const juce::StringArray names{"C", "C#", "D", "D#", "E", "F",
                                              "F#", "G", "G#", "A", "A#", "B"};
        for (int key = 0; key < 12; ++key)
            if (child->getName() == "Piano key " + names[key])
                piano[static_cast<size_t>(key)] = dynamic_cast<juce::Button*>(child);
    }
    auto* storedRetune = processor.getAPVTS().getParameter("retune");
    const auto near = [](double x, double y) { return std::abs(x - y) < 0.00001; };
    if (!speed || !humanize || !formant || !storedRetune
        || !near(storedRetune->getDefaultValue(), 0.0)
        || !near(speed->getDoubleClickReturnValue(), 0.0)
        || !near(speed->getMinimum(), 0.0) || !near(speed->getMaximum(), 1.0)
        || !near(speed->valueToProportionOfLength(0.0), 0.0)
        || !near(speed->valueToProportionOfLength(1.0), 1.0)
        || !near(speed->proportionOfLengthToValue(0.0), 0.0)
        || !near(speed->proportionOfLengthToValue(1.0), 1.0))
    {
        std::cerr << "FAIL: original OG SkellyTune retune control changed\n";
        return 2;
    }
    if (!cycleTheme || !cycleTheme->onClick || !speedNumber || !humanizeNumber || !skeleton
        || !a4Value || !plus || !minus || !range || !root || !scaleSelector || !power || !settings)
    {
        std::cerr << "FAIL: actual theme-cycle button callback missing\n";
        return 3;
    }

    if (!static_cast<bool>(cycleTheme->getProperties().getWithDefault("themeEmblem",false))
        ||cycleTheme->getMouseClickGrabsKeyboardFocus()) return 57;
    for (const auto* note : piano)
        if (!note)
        {
            std::cerr << "FAIL: missing one of the 12 piano notes\n";
            return 15;
        }
    auto* keyCombo=dynamic_cast<juce::ComboBox*>(root);
    auto* scaleCombo=dynamic_cast<juce::ComboBox*>(scaleSelector);
    auto* voiceCombo=dynamic_cast<juce::ComboBox*>(range);
    if(!keyCombo||!scaleCombo||!voiceCombo||keyCombo->getSelectedId()!=0||scaleCombo->getSelectedId()!=0||voiceCombo->getSelectedId()!=0||
       processor.getSelectionFlags()!=0||processor.getLegacyProgramIdentity()!=-1||processor.getCurrentProgram()!=0||processor.getUiTheme()!=1)return 151;
    for(auto* note:piano)if(note->getToggleState())return 152;
    if(!near(humanize->getValue(),0.)||!near(formant->getValue(),0.)||!near(a4Value->getValue(),440.)||speedNumber->getText()!="100")return 153;
    // No selections survive state round-trip. Old sessions without the
    // metadata retain their historical named key/scale/voice semantics.
    {
        juce::MemoryBlock state;processor.getStateInformation(state);
        auto restored=std::make_unique<HumHouseVocalTuneProcessor>();
        restored->setStateInformation(state.getData(),int(state.getSize()));
        if(restored->getSelectionFlags()!=0)return 154;
        auto legacy=processor.getAPVTS().copyState();legacy.removeProperty("selectionFlags",nullptr);
        juce::MemoryBlock old;juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(),old);
        restored->setStateInformation(old.getData(),int(old.getSize()));
        if(restored->getSelectionFlags()!=7)return 155;
    }
    // VST3 uses getCurrentProgram()/(getNumPrograms()-1) for its default.
    // Never return the internal custom-state sentinel to the host.
    if(processor.getNumPrograms()>1){
        const double normalized=double(processor.getCurrentProgram())/(processor.getNumPrograms()-1);
        if(!std::isfinite(normalized)||normalized<0.||normalized>1.)return 176;
    }
    std::cout<<"PASS fresh neutral controls, normalized host program index and legacy selection migration\n";
    speed->setValue(1.0, juce::sendNotificationSync);
    if (speedNumber->getText() != "0")
    {
        std::cerr << "FAIL: retune=1 should read 0 (instant)\n";
        return 16;
    }
    speed->setValue(0.0, juce::sendNotificationSync);
    if (speedNumber->getText() != "100")
    {
        std::cerr << "FAIL: retune=0 should read 100 (slow)\n";
        return 17;
    }
    speed->setValue(speed->getDoubleClickReturnValue(), juce::sendNotificationSync);
    if(speedNumber->getText()!="100")return 153;

    auto* storedFormant = processor.getAPVTS().getRawParameterValue("formantShiftWide");
    auto* legacyFormant=processor.getAPVTS().getParameter("formantShift");
    if(!legacyFormant||!near(legacyFormant->convertFrom0to1(0.f),-4.)||!near(legacyFormant->convertFrom0to1(1.f),4.))return 110;
    if (!storedFormant || !formantNumber || !near(formant->getMinimum(), -12.0)
        || !near(formant->getMaximum(), 12.0) || !near(storedFormant->load(), 0.0)
        || !near(formant->valueToProportionOfLength(-12.0), 0.0)
        || !near(formant->valueToProportionOfLength(0.0), 0.5)
        || !near(formant->valueToProportionOfLength(12.0), 1.0))
        return 30;
    for (const double value : {-12.0, 2.5, 12.0, 0.0}) {
        formant->setValue(value, juce::sendNotificationSync);
        if (!near(storedFormant->load(), value)
            || formantNumber->getText() != ((value > 0 ? juce::String("+") : juce::String())
                    + juce::String(value, 1) + " st")) return 31;
    }
    for (const double value : {1.0, .5, 0.0}) {
        humanize->setValue(value, juce::sendNotificationSync);
        if (!near(skeleton->humanize, value)) return 32;
    }
    // Actual A4 step controls, not just their geometry: verify one step
    // in each direction and exact restoration without modifying the preset.
    if (!plus->onClick || !minus->onClick) return 37;
    if(a4Value->getSliderStyle()!=juce::Slider::LinearVertical||
        !near(a4Value->getDoubleClickReturnValue(),440.))return 111;
    auto* actualEditor=dynamic_cast<HumHouseVocalTuneEditor*>(editor.get());
    if(!actualEditor)return 112;
    actualEditor->setGraphMode(true);
    if(!actualEditor->isGraphMode()||speed->isVisible()||skeleton->isVisible()||!settings->isVisible())return 113;
    actualEditor->setGraphMode(false);
    if(!speed->isVisible()||!skeleton->isVisible())return 114;
    juce::TextEditor* a4Entry=nullptr;
    for(int i=0;i<editor->getNumChildComponents();++i){auto* c=editor->getChildComponent(i);
        if(c->getName()=="A4 numeric entry")a4Entry=dynamic_cast<juce::TextEditor*>(c);}
    if(!a4Entry||!a4Value->keyPressed(juce::KeyPress(juce::KeyPress::returnKey))||!a4Entry->isVisible())return 118;
    a4Entry->setText("432.5",false);a4Entry->onReturnKey();
    if(a4Entry->isVisible()||!near(a4Value->getValue(),432.5))return 119;
    a4Value->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));a4Entry->setText("499.9",false);a4Entry->onReturnKey();
    if(!near(a4Value->getValue(),432.5))return 120;
    a4Value->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));a4Entry->setText("450.0",false);a4Entry->onEscapeKey();
    if(!near(a4Value->getValue(),432.5))return 121;
    a4Value->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));a4Entry->setText("438.5",false);
    {const auto now=juce::Time::getCurrentTime();const juce::Point<float> pos{1.f,1.f};
        const juce::MouseEvent outside(juce::Desktop::getInstance().getMainMouseSource(),pos,juce::ModifierKeys::leftButtonModifier,1.f,0.f,0.f,0.f,0.f,editor.get(),editor.get(),now,pos,now,1,false);
        editor->mouseDown(outside);}
    if(a4Entry->isVisible()||!near(a4Value->getValue(),438.5))return 217;
    a4Value->setValue(a4Value->getDoubleClickReturnValue(),juce::sendNotificationSync);
    std::cout<<"PASS A4 inline numeric edit, invalid entry, cancel and retained reset value\n";
    const double beforeA4 = a4Value->getValue();
    const double stepA4 = a4Value->getInterval();
    if (stepA4 <= 0.0) return 38;
    plus->onClick();
    if (!near(a4Value->getValue(), beforeA4 + stepA4)) return 39;
    minus->onClick();
    if (!near(a4Value->getValue(), beforeA4)) return 40;
    const juce::File outputDir = argc > 1
        ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1])
        : juce::File::getCurrentWorkingDirectory().getChildFile("reports/ui");
    if (!outputDir.createDirectory() && !outputDir.isDirectory())
    {
        std::cerr << "FAIL: screenshot output directory\n";
        return 4;
    }

    // Exercise the exact production popup content (not a mockup), including
    // all 12 pitch-class callbacks, enharmonic label switches and clear.
    auto* picker=dynamic_cast<humtune::RootKeyPicker*>(root);
    if(!picker||scaleCombo->getNumItems()!=8||voiceCombo->getNumItems()!=3)return 165;
    const juce::StringArray expectedScales{"Major","Minor","Chromatic","Major Pentatonic","Minor Pentatonic","Blues","Phrygian","Custom"};
    for(int i=0;i<expectedScales.size();++i)
        if(scaleCombo->getItemText(i)!=expectedScales[i])return 166;
    if(scaleCombo->getItemId(6)!=8||humtune::RootKeyPicker::isVisibleScale(6)||!humtune::RootKeyPicker::isVisibleScale(7))return 174;
    const auto oldSize=editor->getLocalBounds();
    for(const int width:{420,700}){
        editor->setSize(width,juce::roundToInt(width*640./700.));
        picker->setSelectedId(2,juce::sendNotificationSync);
        const auto originalFlags=processor.getSelectionFlags();
        for(const bool flats:{false,true}){
            auto grid=picker->makeGrid([picker](int id){picker->setSelectedId(id,juce::sendNotificationSync);});
            grid->selectSpelling(flats);
            if(picker->usesFlats()!=flats||picker->getSelectedId()!=2||
                processor.getAPVTS().getRawParameterValue("rootNote")->load()!=1.f||
                processor.getSelectionFlags()!=originalFlags)return 167;
            const juce::StringArray names=flats?juce::StringArray{"C",juce::String::fromUTF8("D\xe2\x99\xad"),"D",juce::String::fromUTF8("E\xe2\x99\xad"),"E","F",juce::String::fromUTF8("G\xe2\x99\xad"),"G",juce::String::fromUTF8("A\xe2\x99\xad"),"A",juce::String::fromUTF8("B\xe2\x99\xad"),"B"}:juce::StringArray{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
            for(int pc=0;pc<12;++pc){
                auto& button=grid->noteButton(pc);
                if(button.getButtonText()!=names[pc]||piano[size_t(pc)]->getButtonText()!=names[pc]||!grid->getLocalBounds().contains(button.getBounds()))return 168;
                for(int other=0;other<pc;++other)if(button.getBounds().intersects(grid->noteButton(other).getBounds()))return 169;
            }
            const auto image=grid->createComponentSnapshot(grid->getLocalBounds(),true);
            juce::FileOutputStream file(outputDir.getChildFile(juce::String("skellytune-key-")+(flats?"flats-":"sharps-")+juce::String(width)+".png"));
            juce::PNGImageFormat format;
            if(!image.isValid()||!file.openedOk()||!format.writeImageToStream(image,file))return 170;
            for(int pc=0;pc<12;++pc){
                grid->noteButton(pc).onClick();
                if(!grid->noteButton(pc).getToggleState())return 175;
                if(picker->getSelectedId()!=pc+1||processor.getAPVTS().getRawParameterValue("rootNote")->load()!=float(pc))return 171;
            }
            grid->clearButton().onClick();
            if(picker->getSelectedId()!=0||processor.hasSelection(HumHouseVocalTuneProcessor::KeySelected))return 172;
            picker->setSelectedId(2,juce::sendNotificationSync);
        }
        picker->setSelectedId(humtune::RootKeyPicker::clearId,juce::sendNotificationSync);
        picker->setFlats(false);
    }
    editor->setSize(oldSize.getWidth(),oldSize.getHeight());
    // Spelling preference is UI metadata, not a new automatable parameter.
    {
        const auto rootValue=processor.getAPVTS().getRawParameterValue("rootNote")->load();
        const auto flags=processor.getSelectionFlags();
        picker->setFlats(true);
        if(!processor.getPreferFlats()||processor.getSelectionFlags()!=flags||
            processor.getAPVTS().getRawParameterValue("rootNote")->load()!=rootValue)return 186;
        juce::MemoryBlock state;processor.getStateInformation(state);
        auto restored=std::make_unique<HumHouseVocalTuneProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));
        if(!restored->getPreferFlats()||restored->getSelectionFlags()!=flags||
            restored->getAPVTS().getRawParameterValue("rootNote")->load()!=rootValue)return 187;
        picker->setFlats(false);
    }
    for(auto* note:piano)if(note->getToggleState())return 173;
    std::cout<<"PASS seven exposed scales, production key grid, both spellings and all pitch-class callbacks\n";

    struct Scene { int width; int height; int theme; const char* name; };
    constexpr std::array<Scene, 5> scenes{{
        {420, 384, 0, "small-theme0"},
        {476, 435, 1, "default-theme1"},
        {700, 640, 2, "design-theme2"},
        {1050, 960, 3, "large-theme3"},
        {700, 640, 4, "red-theme4"}
    }};
    std::array<juce::Colour, 5> sampledPanelMaterials{};
#if defined(SKELLYTUNE_WITH_QUICK4)
    auto nativeQuality=quick4::object();
    const auto sourceCommit=juce::SystemStats::getEnvironmentVariable("SKELLYTUNE_SOURCE_COMMIT","local-unrecorded");
    quick4::put(nativeQuality,"source_commit",sourceCommit);
    auto provenance=quick4::object();
    quick4::put(provenance,"source_commit",sourceCommit);
    quick4::put(provenance,"quick4_commit","b0c9aebdb07f7aee6b9b76fb8e0b03b93e757547");
    quick4::put(provenance,"capture","actual JUCE editor, deterministic offscreen states");
    if (!quick4::writeReport(outputDir.getChildFile("quick4-report.json"),provenance)) return 60;
    const auto saveNative=[&] {
        return outputDir.getChildFile("quality-native.json").replaceWithText(juce::JSON::toString(nativeQuality,false));
    };
#endif
    for (const auto& scene : scenes)
    {
        // The editor timer deliberately does not fire while hidden in CI.
        // Changing only processor.setUiTheme() produced four misleading
        // filenames showing the SAME visual theme. Call the actual button
        // callback, which synchronously applies LookAndFeel + repaints.
        for (int attempts = 0;
             attempts < 5 && processor.getUiTheme() != scene.theme;
             ++attempts)
            cycleTheme->onClick();
        if (processor.getUiTheme() != scene.theme)
        {
            std::cerr << "FAIL: actual theme button cannot select "
                      << scene.name << "\n";
            return 5;
        }
        editor->setSize(scene.width, scene.height);
        const int expectedKnob = juce::roundToInt(scene.width * 137.0 / 700.0);
        if (std::abs(speed->getWidth() - expectedKnob) > 1
            || std::abs(speed->getHeight() - expectedKnob) > 1
            || std::abs(humanize->getWidth() - expectedKnob) > 1
            || std::abs(humanize->getHeight() - expectedKnob) > 1)
        {
            std::cerr << "FAIL: 10%-smaller paired rotary geometry at "
                      << scene.name << "\n";
            return 28;
        }
        const float layoutScale = scene.width / 700.0f;
        // Readability is a physical-pixel contract, not only proportional
        // component geometry. Check real LookAndFeel font and menu metrics.
        auto& look=editor->getLookAndFeel();
        const auto* branded=dynamic_cast<const humtune::HumHouseLookAndFeel*>(&look);
        if(!branded||branded->palette.accent.getARGB()!=skellytune::brand::green
            ||branded->palette.accentBright.getARGB()!=skellytune::brand::green
            ||branded->palette.textValue.getARGB()!=skellytune::brand::green
            ||branded->palette.heatWarm.getARGB()!=skellytune::brand::green){
            std::cerr<<"FAIL common brand palette "<<scene.name<<"\n";return 74;
        }
        for(auto* control : {root,range,scaleSelector}) {
            auto* combo=dynamic_cast<juce::ComboBox*>(control);
            if(!combo || look.getComboBoxFont(*combo).getHeight()<9.99f) {
                std::cerr << "FAIL compact selector type " << scene.name << "\n";return 64;
            }
        }
        int menuW=0,menuH=0;
        const juce::String longItem="Classic: resonance formants";
        look.getIdealPopupMenuItemSize(longItem,false,0,menuW,menuH);
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText(look.getPopupMenuFont().boldened(),longItem,0.f,0.f);
        if(look.getPopupMenuFont().getHeight()<11.49f || menuH<24
           || menuW<glyphs.getBoundingBox(0,-1,true).getWidth()+50*layoutScale
           || look.getLabelFont(*formantNumber).getHeight()<9.49f) {
            std::cerr << "FAIL compact popup/readout metrics " << scene.name << "\n";return 65;
        }
        if (std::abs(skeleton->getWidth() - juce::roundToInt(256 * layoutScale)) > 1
            || std::abs(formant->getWidth() - juce::roundToInt(52 * layoutScale)) > 1
            || std::abs(formant->getBounds().getCentreX() - scene.width / 2) > 1
            || formant->getY() < skeleton->getBottom()
            || formant->getY() < juce::roundToInt(382 * layoutScale)
            || formant->getBottom() > juce::roundToInt(438 * layoutScale)
            || !juce::Rectangle<int>(juce::roundToInt(24*layoutScale), juce::roundToInt(382*layoutScale),
                   juce::roundToInt(652*layoutScale), juce::roundToInt(56*layoutScale)).contains(formantNumber->getBounds())
            || formantNumber->getX()-formant->getRight()<juce::roundToInt(6*layoutScale)
            || formant->getBounds().intersects(humanize->getBounds())
            || humanize->getY() != speed->getY()
            || humanizeNumber->getY() != speedNumber->getY()
            || !static_cast<bool>(formant->getProperties().getWithDefault("blackDial", false))
            || std::abs(piano[0]->getHeight() - juce::roundToInt(150 * layoutScale)) > 1
            || std::abs(piano[1]->getHeight() - juce::roundToInt(98 * layoutScale)) > 1) {
            std::cerr << "FAIL: globe, centered Formant, restored Humanize or piano geometry\n";
            return 33;
        }
        if (std::abs(humanizeNumber->getBounds().getCentreX()
                    - humanize->getBounds().getCentreX()) > 1
            || !static_cast<bool>(formant->getProperties().getWithDefault("bipolarDial", false)))
        {
            std::cerr << "FAIL: Humanize alignment or Formant bipolar reference\n";
            return 35;
        }
        if (plus->getX() <= a4Value->getRight()
            || minus->getX() <= a4Value->getRight()
            || plus->getBottom() >= minus->getY()
            || plus->getHeight() >= a4Value->getHeight()
            || minus->getHeight() >= a4Value->getHeight()
            || plus->getX()!=minus->getX()
            || plus->getWidth()!=plus->getHeight()
            || minus->getWidth()!=minus->getHeight()
            || plus->getWidth()!=minus->getWidth()
            || std::abs(plus->getWidth()-juce::roundToInt(18*layoutScale))>1
            || speedNumber->getY()-speed->getBottom()>juce::roundToInt(3*layoutScale)
            || humanizeNumber->getY()-humanize->getBottom()>juce::roundToInt(3*layoutScale)) {
            std::cerr << "FAIL: A4 +/- not stacked at right of frequency\n";
            return 25;
        }
        if (!piano[0] || !piano[1] || piano[0]->getHeight() <= 0
            || piano[1]->getHeight() <= 0
            || piano[0]->getHeight() > juce::roundToInt(scene.height * .24f)
            || std::abs(piano[0]->getY() - juce::roundToInt(455.f * layoutScale)) > 1
            || piano[0]->getY() < formant->getBottom()
            || piano[1]->getY() != piano[0]->getY()
            || piano[11]->getRight() > juce::roundToInt(672.f * layoutScale)
            || piano[1]->getHeight() >= piano[0]->getHeight()
            || speedNumber->getHeight() <= speed->getHeight() / 6)
        {
            std::cerr << "FAIL: compact keyboard/readout geometry at "
                      << scene.name << "\n";
            return 14;
        }

        for (int i = 0; i < editor->getNumChildComponents(); ++i)
        {
            const auto* child = editor->getChildComponent(i);
            if (child->isVisible() && !editor->getLocalBounds().contains(child->getBounds()))
            {
                std::cerr << "FAIL: offscreen editor control at "
                          << scene.name << " / " << child->getName() << "\n";
                return 6;
            }
        }
        const auto image = editor->createComponentSnapshot(
            editor->getLocalBounds(), true);
        if (!image.isValid() || image.getWidth() != scene.width
            || image.getHeight() != scene.height)
        {
            std::cerr << "FAIL: invalid native JUCE editor screenshot at "
                      << scene.name << "\n";
            return 7;
        }

        // The actual frequency text must remain visible with the vertical
        // drag layout, especially at the minimum 420px editor size.
        const auto a4Image=a4Value->createComponentSnapshot(a4Value->getLocalBounds(),true);
        int litA4=0;
        for(int yy=0;yy<a4Image.getHeight();++yy)for(int xx=0;xx<a4Image.getWidth();++xx){
            const auto colour=a4Image.getPixelAt(xx,yy);
            if(colour.getGreen()>130&&colour.getGreen()>colour.getRed()+45&&colour.getGreen()>colour.getBlue()+45)++litA4;
        }
        if(litA4<12){std::cerr<<"FAIL A4 readout clipped at "<<scene.name<<"\n";return 122;}
        std::cout<<"PASS A4 visible numeric readout: "<<scene.name<<", "<<litA4<<" green pixels\n";
        // Sample the illuminated pointer itself (not the perimeter), at each
        // supported size and several real slider values. The inlay must remain
        // legible even at the minimum size and never be lost in the face shading.
        for(auto* dial : {speed,humanize,formant}) {
            const auto saved=dial->getValue();
            juce::Image firstCentre;
            for(const double position : {0.0,.5,1.0}) {
                dial->setValue(dial->proportionOfLengthToValue(position),juce::sendNotificationSync);
                const auto imageDial=dial->createComponentSnapshot(dial->getLocalBounds(),true);
                if(!imageDial.isValid())return 87;
                const int d=juce::jmax(2,juce::roundToInt(juce::jmin(imageDial.getWidth(),imageDial.getHeight())*.12f));
                const auto centre=imageDial.getClippedImage({(imageDial.getWidth()-d)/2,(imageDial.getHeight()-d)/2,d,d});
                if(firstCentre.isValid()){
                    for(int y=0;y<d;++y)for(int x=0;x<d;++x)
                        if(centre.getPixelAt(x,y)!=firstCentre.getPixelAt(x,y)){std::cerr<<"FAIL moving dial centre\n";return 92;}
                }else firstCentre=centre.createCopy();
                const auto params=dial->getRotaryParameters();
                const float a=params.startAngleRadians+float(position)*(params.endAngleRadians-params.startAngleRadians);
                const float radius=float(juce::jmin(imageDial.getWidth(),imageDial.getHeight()))*.445f;
                const float cx=imageDial.getWidth()*.5f,cy=imageDial.getHeight()*.5f;
                const int px=juce::roundToInt(cx+std::sin(a)*radius*.58f),py=juce::roundToInt(cy-std::cos(a)*radius*.58f);
                bool visible=false;
                for(int y=juce::jmax(0,py-2);y<juce::jmin(imageDial.getHeight(),py+3);++y)
                    for(int x=juce::jmax(0,px-2);x<juce::jmin(imageDial.getWidth(),px+3);++x) {
                        const auto ink=imageDial.getPixelAt(x,y);
                        visible |= ink.getGreen()>140 && ink.getGreen()>ink.getRed()+55 && ink.getGreen()>ink.getBlue()+55;
                    }
                if(!visible){std::cerr<<"FAIL inlay contrast "<<scene.name<<" / "<<dial->getName()<<" @ "<<position<<"\n";return 88;}
                // The decorative halo must not illuminate the inactive half
                // of a dial. Sample away from endpoints and the pointer.
                const bool bipolar=bool(dial->getProperties().getWithDefault("bipolarDial",false));
                const double from=bipolar?.5:0.;
                for(const double fraction : {.25,.75}) {
                    const float q=params.startAngleRadians+float(fraction)*(params.endAngleRadians-params.startAngleRadians);
                    const int ax=juce::roundToInt(cx+std::sin(q)*radius*.927f);
                    const int ay=juce::roundToInt(cy-std::cos(q)*radius*.927f);
                    bool on=false;
                    for(int yy=juce::jmax(0,ay-1);yy<juce::jmin(imageDial.getHeight(),ay+2);++yy)
                        for(int xx=juce::jmax(0,ax-1);xx<juce::jmin(imageDial.getWidth(),ax+2);++xx){
                            const auto ink=imageDial.getPixelAt(xx,yy);
                            on |= ink.getGreen()>125 && ink.getGreen()>ink.getRed()+55 && ink.getGreen()>ink.getBlue()+55;
                        }
                    const bool expected=fraction>std::min(from,position)&&fraction<std::max(from,position);
                    if(on!=expected){std::cerr<<"FAIL arc feedback "<<scene.name<<" / "<<dial->getName()<<" @ "<<position<<" fraction "<<fraction<<"\n";return 93;}
                }
            }
            dial->setValue(saved,juce::sendNotificationSync);
        }
        if(speedNumber->findColour(juce::Label::textColourId).getARGB()!=skellytune::brand::green ||
           humanizeNumber->findColour(juce::Label::textColourId).getARGB()!=skellytune::brand::green)return 89;
        std::cout<<"PASS 9 actual knob positions, 18 arc samples and consistent readouts: "<<scene.name<<"\n";
        const auto file = outputDir.getChildFile(
            "skellytune-" + juce::String(scene.name) + ".png");
        juce::FileOutputStream stream(file);
        juce::PNGImageFormat png;
        if (!stream.openedOk() || !png.writeImageToStream(image, stream))
        {
            std::cerr << "FAIL: screenshot PNG write at " << scene.name << "\n";
            return 9;
        }
        stream.flush();
        if (file.getSize() < 1024)
        {
            std::cerr << "FAIL: empty screenshot at " << scene.name << "\n";
            return 10;
        }
#if defined(SKELLYTUNE_WITH_QUICK4)
        // Use the pinned real Quick4 layout inspector, not inferred image boxes.
        std::vector<quick4::Target> targets{
            {"emblem",*cycleTheme},{"range",*range},{"root",*root},{"scale",*scaleSelector},
            {"settings",*settings},{"power",*power},{"retune",*speed},{"humanize",*humanize},
            {"orb",*skeleton},{"retune_value",*speedNumber},{"humanize_value",*humanizeNumber},
            {"formant",*formant},{"formant_value",*formantNumber},{"a4",*a4Value},{"plus",*plus},{"minus",*minus}
        };
        const auto scaled=[&](int x,int y,int w,int h) {
            return juce::Rectangle<int>(juce::roundToInt(x*layoutScale),juce::roundToInt(y*layoutScale),
                juce::roundToInt(w*layoutScale),juce::roundToInt(h*layoutScale));
        };
        targets.emplace_back("rune_chamber_left",*editor,scaled(31,387,204,46));
        targets.emplace_back("rune_chamber_right",*editor,scaled(450,411,179,21));
        std::vector<quick4::LayoutPair> pairs{
            {"emblem","range"},{"range","root"},{"root","scale"},{"scale","settings"},{"settings","power"},
            {"retune","orb"},{"humanize","orb"},{"retune","retune_value"},{"humanize","humanize_value"},
            {"orb","formant"},{"formant","formant_value"},{"formant_value","a4"},
            {"a4","plus"},{"a4","minus"},{"plus","minus"},
            {"rune_chamber_left","formant"},{"rune_chamber_right","formant"},
            {"rune_chamber_right","formant_value"},{"rune_chamber_right","a4"}
        };
        for (int k=0;k<12;++k) {
            const auto id=juce::String("key_")+juce::String(k);
            targets.emplace_back(id,*piano[static_cast<size_t>(k)]);
            pairs.push_back({"formant",id});
            pairs.push_back({"a4",id});
        }
        const auto layout=quick4::inspectLayout(*editor,targets,pairs);
        quick4::put(nativeQuality,("layout_"+juce::String(scene.name)).toRawUTF8(),layout);
        if (!saveNative()) return 61;
        if (!static_cast<bool>(layout.getProperty("passed",false))) {
            std::cerr << "FAIL Quick4 layout " << scene.name << ": " << juce::JSON::toString(layout).toStdString() << "\n";
            return 62;
        }
#endif
        // Compare real component snapshots for allowed and blocked states
        // at every supported size. Restore original state without touching
        // APVTS or the scale selection.
        // Fresh instances must leave all twelve piano keys unlit.
        for(int key=0;key<12;++key){
            auto* button=piano[static_cast<size_t>(key)];
            const bool expected=false;
            if(button->getToggleState()!=expected){std::cerr<<"FAIL neutral note mask "<<key<<"\n";return 95;}
            const auto im=button->createComponentSnapshot(button->getLocalBounds(),true);
            const int ledX=im.getWidth()/2,ledY=im.getHeight()-juce::roundToInt(29.f*layoutScale);
            bool lit=false;
            for(int y=juce::jmax(0,ledY-3);y<juce::jmin(im.getHeight(),ledY+4);++y)
                for(int x=juce::jmax(0,ledX-3);x<juce::jmin(im.getWidth(),ledX+4);++x){
                    auto c=im.getPixelAt(x,y);lit|=c.getGreen()>130&&c.getGreen()>c.getRed()+45&&c.getGreen()>c.getBlue()+45;}
            if(lit!=expected){std::cerr<<"FAIL neutral actual LED "<<key<<"\n";return 96;}
        }
        std::cout<<"PASS all 12 neutral piano LEDs off ("<<scene.name<<")\n";
        // Exercise the actual header components without notifying the APVTS.
        auto* powerButton=dynamic_cast<juce::Button*>(power);
        if(!powerButton)return 97;
        const bool powerSaved=powerButton->getToggleState();
        const auto powerShot=[&](bool state){
            powerButton->setToggleState(state,juce::dontSendNotification);
            return powerButton->createComponentSnapshot(powerButton->getLocalBounds(),true);
        };
        const auto powerOn=powerShot(true),powerOff=powerShot(false);
        powerButton->setToggleState(powerSaved,juce::dontSendNotification);
        const auto gear=settings->createComponentSnapshot(settings->getLocalBounds(),true);
        if(!powerOn.isValid()||!powerOff.isValid()||!gear.isValid())return 97;
        const auto greenCount=[](const juce::Image& im){unsigned count=0;
            for(int yy=0;yy<im.getHeight();++yy)for(int xx=0;xx<im.getWidth();++xx){
                const auto c=im.getPixelAt(xx,yy);
                if(c.getGreen()>125&&c.getGreen()>c.getRed()+55&&c.getGreen()>c.getBlue()+55)++count;
            }return count;};
        unsigned gearPixels=0;
        for(int yy=0;yy<gear.getHeight();++yy)for(int xx=0;xx<gear.getWidth();++xx){
            const auto c=gear.getPixelAt(xx,yy);
            if(c.getRed()>100&&c.getGreen()>100&&c.getBlue()>100)++gearPixels;
        }
        if(greenCount(powerOn)<8||greenCount(powerOff)!=0||gearPixels<12){
            std::cerr<<"FAIL header hardware indicator contrast "<<scene.name<<"\n";return 97;}
        std::cout<<"PASS settings glyph and power on/off indicator contrast: "<<scene.name<<"\n";

        for(int key : {0,1}) {
            auto* button=piano[static_cast<size_t>(key)];
            const bool saved=button->getToggleState();
            button->setToggleState(true,juce::dontSendNotification);
            const auto allowed=button->createComponentSnapshot(button->getLocalBounds(),true);
            button->setToggleState(false,juce::dontSendNotification);
            const auto blocked=button->createComponentSnapshot(button->getLocalBounds(),true);
            button->setToggleState(saved,juce::dontSendNotification);
            if(!allowed.isValid() || !blocked.isValid()) return 58;
            const auto sample=[&](const juce::Image& im) {
                return im.getPixelAt(im.getWidth()/2,im.getHeight()/3).getPerceivedBrightness();
            };
            const auto on=sample(allowed),off=sample(blocked);
            std::cout << "Piano contrast " << scene.name << " key " << key << " allowed=" << on << " blocked=" << off << "\n";
            const int ledX=allowed.getWidth()/2;
            const int ledY=allowed.getHeight()-juce::roundToInt(29.f*layoutScale);
            const auto greenLed=[](juce::Colour c){return c.getGreen()>130&&c.getGreen()>c.getRed()+45&&c.getGreen()>c.getBlue()+45;};
            bool onLed=false,offLed=false;
            for(int y=juce::jmax(0,ledY-3);y<juce::jmin(allowed.getHeight(),ledY+4);++y)
                for(int x=juce::jmax(0,ledX-3);x<juce::jmin(allowed.getWidth(),ledX+4);++x){
                    onLed|=greenLed(allowed.getPixelAt(x,y));offLed|=greenLed(blocked.getPixelAt(x,y));}
            if(!onLed||offLed){std::cerr<<"FAIL piano LED gating "<<scene.name<<" key "<<key<<"\n";return 93;}
            if(!key&&on>.68f){std::cerr<<"FAIL muted silver key brightness\n";return 94;}
            if(on<=off+.015f) {
                std::cerr << "FAIL piano contrast " << scene.name << " key " << key << "\n";
                return 59;
            }
        }
        // The exterior is TRUE black across all four themes.
        const int bgX = juce::roundToInt(scene.width * 10.0 / 700.0);
        const int bgY = juce::roundToInt(scene.height * 225.0 / 640.0);
        const auto outside = image.getPixelAt(bgX, bgY);
        if (outside.getARGB() != juce::Colours::black.getARGB())
        {
            std::cerr << "FAIL: exterior background not pure black at "
                      << scene.name << "\n";
            return 8;
        }
        // Theme differentiation now belongs to near-black material panels,
        // not the shared exterior. Sample between the rotary and the orb.
        const int x = juce::roundToInt(scene.width * 202.0 / 700.0);
        const int y = juce::roundToInt(scene.height * 160.0 / 640.0);
        const auto sample = image.getPixelAt(x, y);
        for (int earlier = 0; earlier < scene.theme; ++earlier)
            if (sample.getARGB() ==
                sampledPanelMaterials[static_cast<size_t>(earlier)].getARGB())
            {
                std::cerr << "FAIL: theme panel material not distinct at "
                          << scene.name << "\n";
                return 29;
            }
        sampledPanelMaterials[static_cast<size_t>(scene.theme)] = sample;

        std::cout << "PASS genuine JUCE editor: " << scene.name
                  << " (" << scene.width << "x" << scene.height
                  << ", distinct theme body=0x" << std::hex
                  << sample.getARGB() << std::dec << ")\n";
    }
    // Same-size actual component captures make material differences auditable.
    editor->setSize(700,640);
    std::array<juce::Colour,5> dialMaterial{}, keyMaterial{}, orbMaterial{};
    for(int theme=0;theme<5;++theme){
        for(int attempt=0;attempt<5&&processor.getUiTheme()!=theme;++attempt)cycleTheme->onClick();
        const auto snapshot=editor->createComponentSnapshot(editor->getLocalBounds(),true);
        auto* look=dynamic_cast<humtune::HumHouseLookAndFeel*>(&editor->getLookAndFeel());
        if(!look||!look->ceramicDial().isValid())return 139;
        auto cap=look->ceramicDial();
        dialMaterial[size_t(theme)]=cap.getPixelAt(cap.getWidth()/2,cap.getHeight()/3);
        keyMaterial[size_t(theme)]=look->palette.keyTint;
        orbMaterial[size_t(theme)]=skeleton->accent;
        for(int prev=0;prev<theme;++prev){
            if(dialMaterial[size_t(prev)]==dialMaterial[size_t(theme)]||keyMaterial[size_t(prev)]==keyMaterial[size_t(theme)]||orbMaterial[size_t(prev)]==orbMaterial[size_t(theme)])return 140;
        }
        juce::FileOutputStream file(outputDir.getChildFile("skellytune-material-theme"+juce::String(theme)+".png"));
        juce::PNGImageFormat format;
        if(!file.openedOk()||!format.writeImageToStream(snapshot,file))return 141;
    }
    std::cout<<"PASS five distinct dial, key and orb material themes\n";
    // Exercise actual selector callbacks, including same-valued C/Major
    // selections, partial selection, clearing, and red state persistence.
    {
        if(processor.getUiTheme()!=4)return 156;
        juce::MemoryBlock state;processor.getStateInformation(state);
        auto restored=std::make_unique<HumHouseVocalTuneProcessor>();restored->setStateInformation(state.getData(),int(state.getSize()));
        if(restored->getUiTheme()!=4||restored->getSelectionFlags()!=0)return 157;
    }
    keyCombo->setSelectedId(1,juce::sendNotificationSync);
    if(!processor.hasSelection(HumHouseVocalTuneProcessor::KeySelected)||processor.hasSelection(HumHouseVocalTuneProcessor::ScaleSelected))return 158;
    for(auto* note:piano)if(note->getToggleState())return 159;
    scaleCombo->setSelectedId(1,juce::sendNotificationSync);
    for(int key=0;key<12;++key){
        const bool expected=key==0||key==2||key==4||key==5||key==7||key==9||key==11;
        if(piano[size_t(key)]->getToggleState()!=expected)return 160;
    }
    auto* scalePreview=dynamic_cast<humtune::PreviewCombo*>(scaleCombo);
    if(!scalePreview||!scalePreview->onPreview||!picker->onPreview)return 218;
    const auto captureEditor=[&](const juce::String& name){
        auto image=editor->createComponentSnapshot(editor->getLocalBounds(),true);
        juce::FileOutputStream stream(outputDir.getChildFile(name));juce::PNGImageFormat png;
        return image.isValid()&&stream.openedOk()&&png.writeImageToStream(image,stream);
    };
    if(cycleTheme->getWantsKeyboardFocus())return 232;
    // Preview D major from C major without changing any parameter/mask.
    picker->onPreview(2);
    for(int k=0;k<12;++k)if(bool(piano[size_t(k)]->getProperties().getWithDefault("preview",false))!=HumHouseVocalTuneProcessor::isNoteInScale(0,2,k)||piano[size_t(k)]->getToggleState()!=HumHouseVocalTuneProcessor::isNoteInScale(0,0,k))return 219;
    if(!captureEditor("skellytune-piano-key-preview.png"))return 233;
    picker->onPreview(-1);scalePreview->onPreview(2);
    for(int k=0;k<12;++k)if(bool(piano[size_t(k)]->getProperties().getWithDefault("preview",false))!=HumHouseVocalTuneProcessor::isNoteInScale(1,0,k))return 220;
    if(!captureEditor("skellytune-piano-scale-preview.png"))return 234;
    scalePreview->onPreview(-1);
    for(auto* note:piano)if(bool(note->getProperties().getWithDefault("preview",false)))return 221;
    auto* altered=dynamic_cast<humtune::PianoKey*>(piano[1]);if(!altered)return 222;
    altered->internalClickCallback(juce::ModifierKeys{});
    if(scaleCombo->getSelectedId()!=1000||!processor.usesCustomScale()||!altered->getToggleState())return 161;
    altered->internalClickCallback(juce::ModifierKeys{});
    if(scaleCombo->getSelectedId()!=1||processor.usesCustomScale()||altered->getToggleState())return 162;
    scaleCombo->setSelectedId(1000,juce::sendNotificationSync);
    if(!processor.usesCustomScale()||!piano[0]->getToggleState()||!piano[4]->getToggleState())return 223;
    keyCombo->setSelectedId(3,juce::sendNotificationSync);
    if(!processor.usesCustomScale()||!piano[0]->getToggleState()||piano[1]->getToggleState())return 228;
    keyCombo->setSelectedId(1,juce::sendNotificationSync);
    // Old range-5 projects keep the exact state and DSP; the selector
    // displays Low Male without exposing a fourth choice or writing state.
    {
        auto legacy=std::make_unique<HumHouseVocalTuneProcessor>();
        auto* rangeParam=legacy->getAPVTS().getParameter("range");
        rangeParam->setValueNotifyingHost(rangeParam->convertTo0to1(5.f));
        legacy->getAPVTS().getParameter("rangeProtection")->setValueNotifyingHost(0.f);
        legacy->chooseSelection(HumHouseVocalTuneProcessor::VoiceSelected,true);
        juce::MemoryBlock state;legacy->getStateInformation(state);
        auto restored=std::make_unique<HumHouseVocalTuneProcessor>();
        restored->setStateInformation(state.getData(),int(state.getSize()));
        std::unique_ptr<juce::AudioProcessorEditor> legacyEditor(restored->createEditor());
        if(!legacyEditor)return 258;
        juce::ComboBox* legacyRange=nullptr;
        for(int i=0;i<legacyEditor->getNumChildComponents();++i){auto* child=legacyEditor->getChildComponent(i);
            if(child->getName()=="Voice range")legacyRange=dynamic_cast<juce::ComboBox*>(child);}
        if(!legacyRange||legacyRange->getNumItems()!=3||legacyRange->getSelectedId()!=2||
           restored->getAPVTS().getRawParameterValue("range")->load()!=5.f||
           restored->getAPVTS().getRawParameterValue("rangeProtection")->load()!=0.f||
           !restored->hasSelection(HumHouseVocalTuneProcessor::VoiceSelected))return 258;
    }
    voiceCombo->setSelectedId(2,juce::sendNotificationSync);
    if(!processor.hasSelection(HumHouseVocalTuneProcessor::VoiceSelected)||voiceCombo->getNumItems()!=3||
       processor.getAPVTS().getRawParameterValue("range")->load()!=1.f||
       processor.getAPVTS().getRawParameterValue("rangeProtection")->load()!=0.f)return 163;
    scaleCombo->setSelectedId(1,juce::sendNotificationSync);
    auto* toggle=dynamic_cast<juce::ToggleButton*>(power);if(!toggle)return 224;
    PitchGraphView* graphView=nullptr;for(int i=0;i<editor->getNumChildComponents();++i)if(auto* pg=dynamic_cast<PitchGraphView*>(editor->getChildComponent(i)))graphView=pg;
    toggle->setToggleState(false,juce::sendNotificationSync);
    if(!graphView||!graphView->isBypassed()||!speed->isEnabled()||!piano[0]->isEnabled()||!skeleton->bypassed)return 225;
    if(!captureEditor("skellytune-bypass-home.png"))return 235;
    const auto retuneBefore=speed->getValue();actualEditor->setGraphMode(true);
    if(!graphView->isBypassed()||speed->getValue()!=retuneBefore)return 226;
    if(!captureEditor("skellytune-bypass-graph.png"))return 236;
    actualEditor->setGraphMode(false);toggle->setToggleState(true,juce::sendNotificationSync);
    if(graphView->isBypassed()||skeleton->bypassed)return 227;
    // The feedback ring is a separate overlay at zero; no fake value arc.
    humanize->setValue(0.,juce::sendNotificationSync);humanize->getProperties().set("signalGlow",0.f);
    const auto quietDial=humanize->createComponentSnapshot(humanize->getLocalBounds(),true);
    humanize->getProperties().set("signalGlow",1.f);
    const auto signalDial=humanize->createComponentSnapshot(humanize->getLocalBounds(),true);
    const auto greenEnergy=[](const juce::Image& im){int64_t total=0;for(int y=0;y<im.getHeight();++y)for(int x=0;x<im.getWidth();++x){const auto c=im.getPixelAt(x,y);total+=std::max(0,int(c.getGreen())-std::max(int(c.getRed()),int(c.getBlue())));}return total;};
    if(!quietDial.isValid()||!signalDial.isValid()||greenEnergy(signalDial)<=greenEnergy(quietDial))return 237;
    if(!captureEditor("skellytune-zero-humanize-feedback.png"))return 238;
    humanize->getProperties().set("signalGlow",0.f);
    // Actual popup row components, using their production painting code.
    for(auto* combo:{scalePreview,dynamic_cast<humtune::PreviewCombo*>(voiceCombo)}){
        if(!combo)return 229;
        const int width=combo->popupWidth();int y=0;
        std::vector<std::unique_ptr<juce::PopupMenu::CustomComponent>> rows;
        for(int i=0;i<combo->getNumItems();++i){auto row=combo->makeRow(i,width);y+=row->getHeight();rows.push_back(std::move(row));}
        // Use CPU-backed surfaces and finish painting before reading pixels.
        // Native GPU images may not expose completed drawing while Graphics
        // is alive. Test visible foreground contrast rather than alpha alone.
        const auto background=combo->findColour(juce::PopupMenu::backgroundColourId).withAlpha(1.f);
        juce::Image menu(juce::Image::RGB,width,y,true,juce::SoftwareImageType{});
        {
            juce::Graphics graphics(menu);graphics.fillAll(background);y=0;
            for(auto& row:rows){
                juce::Image shot(juce::Image::RGB,width,row->getHeight(),true,juce::SoftwareImageType{});
                {juce::Graphics rowGraphics(shot);rowGraphics.fillAll(background);row->paint(rowGraphics);}
                int ink=0;
                for(int py=0;py<shot.getHeight();++py)for(int px=0;px<shot.getWidth();++px){
                    const auto c=shot.getPixelAt(px,py);
                    if(std::abs(int(c.getRed())-background.getRed())+std::abs(int(c.getGreen())-background.getGreen())+std::abs(int(c.getBlue())-background.getBlue())>48)++ink;
                }
                if(ink<5){std::cerr<<"FAIL blank selector row: "<<row->getName()<<"\n";return 230;}
                graphics.drawImageAt(shot,0,y);y+=row->getHeight();
            }
        }
        juce::FileOutputStream stream(outputDir.getChildFile(combo==scalePreview?"skellytune-scale-menu.png":"skellytune-input-menu.png"));juce::PNGImageFormat png;
        if(!stream.openedOk()||!png.writeImageToStream(menu,stream))return 231;
    }
    std::cout<<"PASS preview, Custom recognition, voice selection, graph bypass and red recall\n";
    // A genuine native-JUCE snapshot with injected target/activity state.
    // Used solely to inspect the persistent skull without a note badge,
    // not as evidence of actual audio processing.
    for (int attempt = 0; attempt < 5 && processor.getUiTheme() != 2; ++attempt)
        cycleTheme->onClick();
    if (processor.getUiTheme() != 2)
    {
        std::cerr << "FAIL: could not select visual active-note theme\n";
        return 18;
    }
    editor->setSize(700, 640);
    skeleton->activity = .80f;
    skeleton->motionLevel = .75f;
    skeleton->phase = .31;
    skeleton->sweepPhase = .62;
    skeleton->reducedMotion = false;
    const auto active = editor->createComponentSnapshot(editor->getLocalBounds(), true);
    if (!active.isValid() || active.getWidth() != 700 || active.getHeight() != 640)
    {
        std::cerr << "FAIL: active-note snapshot unavailable\n";
        return 19;
    }
    const auto activeFile = outputDir.getChildFile("skellytune-active-note-visual-test.png");
    juce::FileOutputStream activeStream(activeFile);
    juce::PNGImageFormat png;
    if (!activeStream.openedOk() || !png.writeImageToStream(active, activeStream))
    {
        std::cerr << "FAIL: active-note screenshot write\n";
        return 20;
    }
    activeStream.flush();
    if (activeFile.getSize() < 1024)
    {
        std::cerr << "FAIL: active-note screenshot empty\n";
        return 21;
    }
    std::cout << "PASS real JUCE active-note visual screenshot\n";
    // Real component snapshots prove the static dial isn't regenerated on
    // a changed value or another editor frame.
    const auto* dialLook=dynamic_cast<const humtune::HumHouseLookAndFeel*>(&editor->getLookAndFeel());
    if(!dialLook||!dialLook->ceramicDial().isValid())return 76;
    // Verify the original-style ceramic face and its bounded highlights.
    const auto& coated=dialLook->ceramicDial();
    double lum=0.;unsigned count=0;int maximum=0;
    for(int y=0;y<coated.getHeight();++y)for(int x=0;x<coated.getWidth();++x){
        const auto px=coated.getPixelAt(x,y);
        if(px.getAlpha()==255){
            lum+=.2126*px.getFloatRed()+.7152*px.getFloatGreen()+.0722*px.getFloatBlue();
            maximum=juce::jmax(maximum,int(px.getGreen()));
            ++count;
        }
    }
    if(count<40000||lum/count<.11||lum/count>.32||maximum>115)return 86;
    std::cout<<"PASS radial-brushed cap mean luminance "<<lum/count<<" across "<<count<<" opaque pixels\n";
    const auto dialWarm=speed->createComponentSnapshot(speed->getLocalBounds(),true);
    const auto builds=dialLook->dialCacheBuilds();
    const auto dialRepeat=speed->createComponentSnapshot(speed->getLocalBounds(),true);
    if(!dialWarm.isValid()||!dialRepeat.isValid()||builds!=5||dialLook->dialCacheBuilds()!=builds)return 77;
    // A real control snapshot must change with the value but reuse its
    // ceramic static face. Keep the approved clockwise/faster mapping.
    const auto oldValue=speed->getValue();
    speed->setValue(.38,juce::sendNotificationSync);
    const auto dialMoved=speed->createComponentSnapshot(speed->getLocalBounds(),true);
    if(!dialMoved.isValid()||dialLook->dialCacheBuilds()!=builds)return 84;
    unsigned changed=0;
    for(int y=0;y<dialWarm.getHeight();++y)for(int x=0;x<dialWarm.getWidth();++x)
      if(dialWarm.getPixelAt(x,y)!=dialMoved.getPixelAt(x,y))++changed;
    if(changed<30)return 85;
    speed->setValue(oldValue,juce::sendNotificationSync);
    std::cout<<"PASS clean dial value motion, "<<changed<<" changed pixels without rebuilding face\n";
    const auto runeArea=juce::Rectangle<int>(31,387,204,46);
    const auto firstRunes=active.getClippedImage(runeArea);
    skeleton->phase=9.4;
    const auto nextFrame=editor->createComponentSnapshot(editor->getLocalBounds(),true);
    if(!nextFrame.isValid())return 78;
    unsigned moved=0;
    for(int y=0;y<runeArea.getHeight();++y)for(int x=0;x<runeArea.getWidth();++x)
      if(firstRunes.getPixelAt(x,y)!=nextFrame.getPixelAt(x+runeArea.getX(),y+runeArea.getY()))++moved;
    if(moved<50){std::cerr<<"FAIL floating rune movement\n";return 79;}
    std::cout<<"PASS floating rune chamber changed "<<moved<<" pixels\n";

    // Genuine JUCE lightning image with injected high voiced activity.
    skeleton->activity = .96f;
    skeleton->intensity = 1.0f;
    skeleton->phase = 1.38;
    skeleton->reducedMotion = false;
    {
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true);
        const auto file = outputDir.getChildFile("skellytune-lightning-active.png");
        juce::FileOutputStream stream(file);
        juce::PNGImageFormat writer;
        if (!image.isValid() || !stream.openedOk()
            || !writer.writeImageToStream(image, stream))
            return 26;
        stream.flush();
        if (file.getSize() < 1024) return 27;
    }
    skeleton->activity = .80f;
    // Capture actual JUCE-rendered high/low bounce and an accessibility
    // reduced-motion pose; never replace real screenshots with mockups.
    // These are deterministic injected UI states, not an audio recording.
    auto capturePose = [&](const char* name, double headPhase, bool still) {
        skeleton->phase = headPhase;
        skeleton->reducedMotion = still;
        const auto shot = editor->createComponentSnapshot(editor->getLocalBounds(), true);
        if (!shot.isValid()) return false;
        const auto output = outputDir.getChildFile(juce::String(name) + ".png");
        juce::FileOutputStream stream(output);
        juce::PNGImageFormat encoder;
        if (!stream.openedOk() || !encoder.writeImageToStream(shot, stream))
            return false;
        stream.flush();
        return output.getSize() >= 1024;
    };
    if (!capturePose("skellytune-limb-pose-a", 1.3, false)
        || !capturePose("skellytune-limb-pose-b", 3.4, false)) return 46;
    if (!capturePose("skellytune-head-bounce-high", .94, false)
        || !capturePose("skellytune-head-bounce-low", 2.06, false)
        || !capturePose("skellytune-reduced-motion", .94, true))
    {
        std::cerr << "FAIL: real JUCE bounce/still screenshots unavailable\n";
        return 22;
    }
    for (const double amount : {0.0, 0.5, 1.0}) {
        humanize->setValue(amount, juce::sendNotificationSync);
        const char* name = amount == 0.0 ? "skellytune-humanize-00"
            : (amount == 0.5 ? "skellytune-humanize-50" : "skellytune-humanize-100");
        if (!capturePose(name, .94, false)) return 34;
    }
#if defined(SKELLYTUNE_HAS_BLENDER_ASSETS)
    // Native image regression: electrical spill must not leak its low
    // opacity into the separate head sprite at full Humanize. Check both
    // active and reduced-motion captures, with a forgiving skin-tone ratio.
    const auto redQuartile = [](const juce::Image& img, int x0, int y0, int x1, int y1) {
        std::vector<int> red;
        for (int y=juce::roundToInt(y0*img.getHeight()/280.f);
             y<juce::roundToInt(y1*img.getHeight()/280.f);++y)
            for (int x=juce::roundToInt(x0*img.getWidth()/280.f);
                 x<juce::roundToInt(x1*img.getWidth()/280.f);++x)
                red.push_back(img.getPixelAt(x,y).getRed());
        if(red.empty())return 0;
        std::sort(red.begin(),red.end());
        return red[(red.size()*3)/4];
    };
    for (bool still : {false,true}) {
        skeleton->phase=.94;
        skeleton->activity=.80f;
        skeleton->reducedMotion=still;
        const auto portrait=skeleton->createComponentSnapshot(skeleton->getLocalBounds(),true);
        if (!portrait.isValid()) return 53;
        if (!skeleton->lastOpticsRendered) return 56;
        const int face=redQuartile(portrait,129,48,151,72);
        const int chest=redQuartile(portrait,132,100,148,120);
        std::cout << "Full Humanize red quartile face/chest " << face << "/" << chest
                  << " reduced=" << still << "\n";
        if (face < 60 || chest < 60 || face < .55f*chest) return 54;
        if (!capturePose(still ? "skellytune-humanize-100-still" : "skellytune-humanize-100-opacity", .94, still)) return 55;
    }
    skeleton->reducedMotion=false;
#endif
#if defined(SKELLYTUNE_WITH_QUICK4)
    // Capture real editor animation with the actual Quick4 sequence API.
    // These are injected states, not measurements of display refresh rate.
    humanize->setValue(.5,juce::sendNotificationSync);
    skeleton->activity=.8f; skeleton->motionLevel=.75f;
    const auto sequence=quick4::captureSequence(*editor,outputDir.getChildFile("quick4-animation"),18,
        [&](int frame) { skeleton->phase=frame*.17; skeleton->sweepPhase=frame*.09; });
    quick4::put(nativeQuality,"animation",sequence);
    if (!saveNative() || !static_cast<bool>(sequence.getProperty("passed",false))) return 63;
#endif
#if defined(SKELLYTUNE_HAS_3D_RIG)
    if (!skeleton->has3DRig()) return 47;
    skeleton->experimental3D=true;
    for (const double amount : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        humanize->setValue(amount, juce::sendNotificationSync);
        const char* name=amount==0.0?"skellytune-real3d-00":
            (amount==.25?"skellytune-real3d-25":(amount==0.5?"skellytune-real3d-50":
                (amount==.75?"skellytune-real3d-75":"skellytune-real3d-100")));
        if (!capturePose(name,1.3,false) || !skeleton->last3DRendered || !skeleton->lastOpticsRendered) return 48;
    }
    // Time actual native editor snapshots, including all compositing, with
    // identical phases for the approved renderer and experimental rig.
    // Fixed optical layers must survive ordinary animation and rebuild
    // on a real size change, without depending on a timer or DSP input.
    skeleton->experimental3D=false;
    const auto warmFrame=skeleton->createComponentSnapshot(skeleton->getLocalBounds(),true);
    if(!warmFrame.isValid())return 66;
    const auto beforeCache=skeleton->glassCacheBuilds();
    skeleton->phase+=.31;
    const auto activeFrame=skeleton->createComponentSnapshot(skeleton->getLocalBounds(),true);
    if(!activeFrame.isValid() || skeleton->glassCacheBuilds()!=beforeCache) {
        std::cerr<<"FAIL fixed glass rebuilt for animation\n";return 67;
    }
    editor->setSize(420,384);
    const auto smallGlass=skeleton->createComponentSnapshot(skeleton->getLocalBounds(),true);
    if(!smallGlass.isValid() || skeleton->glassCacheBuilds()<=beforeCache)return 68;
    editor->setSize(700,640);
    const auto restoredGlass=skeleton->createComponentSnapshot(skeleton->getLocalBounds(),true);
    if(!restoredGlass.isValid())return 69;
    juce::String timing("renderer,humanize,p50_ms,p95_ms,max_ms\n");
    for(bool real3D : {false,true}) {
        skeleton->experimental3D=real3D;
        for(double amount : {0.0,.5,1.0}) {
            humanize->setValue(amount,juce::sendNotificationSync);
            skeleton->activity=.9f;skeleton->motionLevel=.85f;skeleton->reducedMotion=false;
            std::vector<double> samples; samples.reserve(40);
            for(int i=0;i<44;++i) {
                skeleton->phase=.2*i;
                const auto start=std::chrono::steady_clock::now();
                const auto frame=editor->createComponentSnapshot(editor->getLocalBounds(),true,1.f);
                const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                if(!frame.isValid()||(real3D&&!skeleton->last3DRendered))return 50;
                if(i>=4)samples.push_back(ms);
            }
            std::sort(samples.begin(),samples.end());
            timing+=(real3D?"3d,":"baked,")+juce::String(amount,2)+","
                +juce::String(samples[20],4)+","+juce::String(samples[37],4)+","
                +juce::String(samples.back(),4)+"\n";
        }
    }
    if(!outputDir.getChildFile("native-render-timing.csv").replaceWithText(timing))return 51;
    std::cout << timing.toStdString();
    if (!capturePose("skellytune-real3d-other-pose",3.4,false) || !skeleton->last3DRendered
        || !capturePose("skellytune-real3d-reduced-motion",1.3,true) || !skeleton->last3DRendered) return 49;
    skeleton->experimental3D=false;
#endif
    // Capture the combined most crowded state at minimum supported scale.
    editor->setSize(420, 384);
    humanize->setValue(1.0, juce::sendNotificationSync);
    formant->setValue(12.0, juce::sendNotificationSync);
    if (!capturePose("skellytune-small-humanize-formant", .94, false)) return 41;
    editor->setSize(700, 640);
    humanize->setValue(0.0, juce::sendNotificationSync);
    for (const double amount : {-12.0, 12.0}) {
        formant->setValue(amount, juce::sendNotificationSync);
        if (!capturePose(amount < 0 ? "skellytune-formant-deeper"
                                   : "skellytune-formant-brighter", .94, false))
            return 36;
    }
    formant->setValue(0.0, juce::sendNotificationSync);
    const auto high = skellytune::motion::headPose(.80f, .75f, .94, false);
    const auto low = skellytune::motion::headPose(.80f, .75f, 2.06, false);
    if (std::abs(high.y - low.y) < 4.0f
        || std::abs(high.x - low.x) < .6f
        || std::abs(high.angle - low.angle) < .005f)
    {
        std::cerr << "FAIL: no visible activity-driven skull bounce/sway\n";
        return 23;
    }
    const auto fixed = skellytune::motion::headPose(.80f, .75f, .94, true);
    if (fixed.x != 0 || fixed.y != 0 || fixed.angle != 0)
    {
        std::cerr << "FAIL: reduced-motion head was still moving\n";
        return 24;
    }

    // End-to-end host transport test, including sample-only host clocks.
    {
        struct TestPlayHead final : juce::AudioPlayHead {
            PositionInfo position;
            juce::Optional<PositionInfo> getPosition() const override {return position;}
        } head;
        auto editedStorage=std::make_unique<HumHouseVocalTuneProcessor>();auto& edited=*editedStorage;
        edited.applyScaleToKeys(0,0);
        edited.getAPVTS().getParameter("retune")->setValueNotifyingHost(1.f);
        edited.setPlayHead(&head);edited.prepareToPlay(48000.,127);
        if(!edited.addGraphEdit({500,1500,59}))return 130;
        head.position.setIsPlaying(true);
        juce::MidiBuffer notes;juce::AudioBuffer<float> audio(2,120);
        double phase=0;int targetInside=-1,targetAfter=-1;
        for(int sample=0;sample<96000;sample+=120){
            head.position.setTimeInSamples(sample);
            for(int i=0;i<120;++i){phase+=juce::MathConstants<double>::twoPi*220./48000.;
                const float v=float(.18*std::sin(phase)+.035*std::sin(phase*2));audio.setSample(0,i,v);audio.setSample(1,i,v);}
            edited.processBlock(audio,notes);
            if(sample==48000)targetInside=edited.getTargetMidiNote();
            if(sample==90000)targetAfter=edited.getTargetMidiNote();
        }
        if(targetInside!=59||targetAfter!=57||!edited.isGraphTransportPlaying()||edited.getGraphHostMs()!=2000)return 131;
        std::vector<humtune::graph::Capture::Frame> captured;
        uint64_t captureRevision=~uint64_t{0};
        if(!edited.getGraphCapture().read(captured,captureRevision)||captured.size()<100)return 136;
        int voicedCaptured=0;
        for(const auto& frame:captured)if(frame.pitch>=0)++voicedCaptured;
        if(voicedCaptured<80||captured.front().ms<0||captured.back().ms<1900)return 137;
        auto backgroundViewStorage=std::make_unique<PitchGraphView>();auto& backgroundView=*backgroundViewStorage;
        backgroundView.syncCapture(edited.getGraphCapture(),2000,false);
        if(backgroundView.voicedSamples()<80||!backgroundView.hasHostClock())return 138;
        std::cout<<"PASS processor capture while editor closed: "<<voicedCaptured<<" voiced frames\n";
        edited.setPlayHead(nullptr);edited.releaseResources();
        std::cout<<"PASS host-clock graph target inside edit and automatic target after edit\n";
    }

    // Capture a real signal-driven Graph view. No invented notes: process a
    // synthetic voiced phrase through the actual plugin and sample readbacks.
    actualEditor->setGraphMode(true);
    PitchGraphView* pitchGraph=nullptr;
    for(int i=0;i<editor->getNumChildComponents();++i)
        if(auto* v=dynamic_cast<PitchGraphView*>(editor->getChildComponent(i)))pitchGraph=v;
    if(!pitchGraph||!pitchGraph->isVisible())return 115;
    picker->setFlats(true);if(!pitchGraph->usesFlats())return 188;
    picker->setFlats(false);if(pitchGraph->usesFlats())return 188;
    double phase=0.;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> voiced(2,480);
    for(int block=0;block<500;++block){
        const double hz=220.*std::exp2((double((block/65)%5)*2.+.24*std::sin(block*.24))/12.);
        for(int i=0;i<480;++i){phase+=juce::MathConstants<double>::twoPi*hz/48000.;
            const float sample=static_cast<float>(.18*std::sin(phase)+.035*std::sin(2*phase));
            voiced.setSample(0,i,sample);voiced.setSample(1,i,sample);}
        processor.processBlock(voiced,midi);
        if(block%3==0)pitchGraph->push(processor.getDetectedHz(),processor.getTargetHz(),processor.getCorrectionCents(),
            processor.getConfidence(),440.f,processor.getInputLevel(),.03f);
    }
    if(pitchGraph->voicedSamples()<60||pitchGraph->segmentCount()<4)return 116;
    // Host-time mode: timestamp real detector readbacks, then freeze and save
    // an edit. Standalone tests do not pretend to be FL Studio transport.
    pitchGraph->clear();
    for(int i=0;i<100;++i){
        const auto hz=processor.getDetectedHz();
        pitchGraph->push(hz,processor.getTargetHz(),processor.getCorrectionCents(),
            processor.getConfidence(),440.f,processor.getInputLevel(),.03f,10000+i*30,true);
    }
    if(!pitchGraph->hasHostClock()||pitchGraph->segmentCount()<1)return 123;
    const auto frozen=pitchGraph->voicedSamples();pitchGraph->setHeld(true);
    pitchGraph->push(220,220,0,1,440,.2f,.03f,20000,true);
    if(pitchGraph->voicedSamples()!=frozen)return 124;
    skellytune::classic::NoteContour savedContour{10350,5900,40,75,25};savedContour.curve={10100,10600,{-50,-25,0,25,50,25,0,-25,-50}};
    savedContour.vibrato={10100,10600,70,30};
    savedContour.curve.points=savedContour.curve.capacity;
    for(int k=0;k<savedContour.curve.points;++k)savedContour.curve.cents[size_t(k)]=k%4==0?25:-17;
    if(!processor.addGraphEdit({10100,10600,59,35,50,25,-6,savedContour}))return 125;
    {const auto image=pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true);
        juce::FileOutputStream stream(outputDir.getChildFile("skellytune-graph-vibrato.png"));juce::PNGImageFormat png;
        if(!image.isValid()||!stream.openedOk()||!png.writeImageToStream(image,stream))return 239;}
    juce::MemoryBlock saved;processor.getStateInformation(saved);
    auto restoredStorage=std::make_unique<HumHouseVocalTuneProcessor>();auto& restored=*restoredStorage;restored.setStateInformation(saved.getData(),int(saved.getSize()));
    const auto recalled=restored.graphEdit(humtune::GraphEditStore::capacity-1);
    if(recalled.targetMidi!=59||recalled.speedMs!=35||recalled.strength!=50||recalled.cents!=25||recalled.formant!=-6||recalled.contour!=savedContour)return 126;
    auto legacyTree=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));
    if(!legacyTree)return 190;
    auto legacyState=juce::ValueTree::fromXml(*legacyTree);
    auto legacyNotes=legacyState.getChildWithName("GRAPH_EDITS");
    legacyNotes.removeProperty("version",nullptr);
    for(auto note:legacyNotes){note.removeProperty("speedMs",nullptr);note.removeProperty("strength",nullptr);note.removeProperty("cents",nullptr);note.removeProperty("formant",nullptr);for(const auto* property:{"contourAnchor","contourCenter","contourSlope","driftRetention","variationRetention","vibratoStart","vibratoEnd","vibratoRate","vibratoDepth"})note.removeProperty(property,nullptr);note.removeProperty("curveStart",nullptr);note.removeProperty("curveEnd",nullptr);note.removeProperty("curvePoints",nullptr);for(int k=0;k<skellytune::classic::TargetCurve::capacity;++k)note.removeProperty(juce::Identifier("curveDense"+juce::String(k)),nullptr);for(int k=0;k<skellytune::classic::TargetCurve::count;++k)note.removeProperty(juce::Identifier("curve"+juce::String(k)),nullptr);}
    juce::MemoryBlock legacyBytes;juce::AudioProcessor::copyXmlToBinary(*legacyState.createXml(),legacyBytes);
    restored.setStateInformation(legacyBytes.getData(),int(legacyBytes.getSize()));
    const auto legacyEdit=restored.graphEdit(humtune::GraphEditStore::capacity-1);
    if(legacyEdit.targetMidi!=59||legacyEdit.speedMs!=-1||legacyEdit.strength!=100||legacyEdit.cents!=0||legacyEdit.formant!=-13||legacyEdit.contour.active()||legacyEdit.contour.valid())return 191;
    if(!processor.undoGraphEdit()||processor.graphEdit(humtune::GraphEditStore::capacity-1).valid())return 127;
    if(!processor.redoGraphEdit()||processor.graphEdit(humtune::GraphEditStore::capacity-1).targetMidi!=59||processor.graphEdit(humtune::GraphEditStore::capacity-1).speedMs!=35||processor.graphEdit(humtune::GraphEditStore::capacity-1).strength!=50)return 132;
    if(!processor.splitGraphEdit(10300)||!processor.joinGraphEdit(10200))return 133;
    if(!processor.eraseGraphEdit(10400)||processor.graphEdit(humtune::GraphEditStore::capacity-1).valid())return 134;
    if(!processor.undoGraphEdit()||!processor.redoGraphEdit())return 135;
    // Full-capacity APVTS state round-trip, including records above legacy 48.
    {
        using Store=humtune::GraphEditStore;
        auto large=std::make_unique<HumHouseVocalTuneProcessor>();
        auto roundTrip=std::make_unique<HumHouseVocalTuneProcessor>();
        for(int i=0;i<Store::capacity;++i)
            if(!large->addGraphEdit({i*100,i*100+80,48+i%24,i%101,50+i%51,i%51-25,i%25-12}))return 255;
        juce::MemoryBlock bytes;large->getStateInformation(bytes);
        roundTrip->setStateInformation(bytes.getData(),int(bytes.getSize()));
        for(int i=0;i<Store::capacity;++i)
            if(!large->graphEdit(i).valid()||roundTrip->graphEdit(i)!=large->graphEdit(i))return 256;
    }
    std::cout<<"PASS native graph transaction, redo, split, join and erase\n";
    // Exercise production selection and processor callback, with an actual
    // native graph snapshot. This is component testing, not OS mouse input.
    pitchGraph->setHeld(false);pitchGraph->clear();
    for(int i=0;i<100;++i){const float hz=i<30?220.f:i<60?246.94165f:261.62556f;
        pitchGraph->push(hz,hz,0.f,.95f,440.f,.2f,.03f,10000+i*30,true);}
    pitchGraph->setHeld(true);
    const humtune::GraphEditStore::Record groupA{10100,10600,57,35,50,25,-6,{10350,5700,40,75,25}},groupB{11000,11500,59,5,75};
    if(!processor.addGraphEdit(groupA)||!processor.addGraphEdit(groupB))return 192;
    pitchGraph->toggleSavedSelection(10.3,57);pitchGraph->toggleSavedSelection(11.2,59);
    if(pitchGraph->selectedGroupCount()!=2)return 193;
    pitchGraph->toggleSavedSelection(11.2,59);if(pitchGraph->selectedGroupCount()!=1)return 194;
    pitchGraph->toggleSavedSelection(11.2,59);if(pitchGraph->selectedGroupCount()!=2)return 195;
    {
        const auto image=pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true);
        juce::FileOutputStream stream(outputDir.getChildFile("skellytune-graph-group.png"));juce::PNGImageFormat png;
        if(!image.isValid()||!stream.openedOk()||!png.writeImageToStream(image,stream))return 196;
    }
    // Render the exact menu builders with the editor's actual LookAndFeel.
    // This is row-render evidence, not OS-level popup interaction.
    auto captureGraphMenu=[&](const juce::PopupMenu& menu,const juce::String& filename){
        auto& look=pitchGraph->getLookAndFeel();int width=0,height=0;
        juce::PopupMenu::MenuItemIterator measure(menu);
        while(measure.next()){const auto& item=measure.getItem();int w=0,h=0;
            look.getIdealPopupMenuItemSize(item.text,item.isSeparator,0,w,h);width=std::max(width,w);height+=h;}
        if(width<=0||height<=0)return false;
        juce::Image image(juce::Image::RGB,width+4,height+4,true,juce::SoftwareImageType{});
        {juce::Graphics g(image);look.drawPopupMenuBackground(g,image.getWidth(),image.getHeight());int y=2;
            juce::PopupMenu::MenuItemIterator rows(menu);
            while(rows.next()){const auto& item=rows.getItem();int w=0,h=0;look.getIdealPopupMenuItemSize(item.text,item.isSeparator,0,w,h);
                const juce::Rectangle<int> area(2,y,width,h);
                if(item.isSectionHeader)look.drawPopupMenuSectionHeader(g,area,item.text);
                else look.drawPopupMenuItem(g,area,item.isSeparator,item.isEnabled,false,item.isTicked,bool(item.subMenu),item.text,{},item.image.get(),nullptr);
                y+=h;}}
        juce::FileOutputStream stream(outputDir.getChildFile(filename));juce::PNGImageFormat png;
        return stream.openedOk()&&png.writeImageToStream(image,stream);
    };
    auto menuHas=[](const juce::PopupMenu& menu,int id,bool enabled){
        juce::PopupMenu::MenuItemIterator it(menu,true);while(it.next()){const auto& item=it.getItem();if(item.itemID==id&&item.isEnabled==enabled)return true;}return false;
    };
    {
        const auto groupMenu=pitchGraph->graphContextMenu(10.3,57);
        const auto rawMenu=pitchGraph->graphContextMenu(12.3,60);
        const auto blankMenu=pitchGraph->graphContextMenu(-1.,-100);
        if(!menuHas(groupMenu,11,true)||!menuHas(groupMenu,2,false)||!menuHas(groupMenu,4,true)||
           !menuHas(rawMenu,7,true)||!menuHas(rawMenu,11,true)||menuHas(blankMenu,11,true)||
           !captureGraphMenu(groupMenu,"skellytune-graph-group-menu.png")||
           !captureGraphMenu(rawMenu,"skellytune-graph-raw-menu.png")||
           !captureGraphMenu(blankMenu,"skellytune-graph-view-menu.png"))return 259;
    }
    humtune::GraphEditStore::Snapshot beforeGroup;beforeGroup.count=2;beforeGroup.records[0]=groupA;beforeGroup.records[1]=groupB;
    auto afterGroup=beforeGroup;afterGroup.records[0].strength=afterGroup.records[1].strength=25;
    if(!pitchGraph->onGroup||!pitchGraph->onGroup(beforeGroup,afterGroup))return 197;
    if(processor.graphEdit(humtune::GraphEditStore::capacity-2)!=afterGroup.records[0]||processor.graphEdit(humtune::GraphEditStore::capacity-1)!=afterGroup.records[1])return 198;
    if(!processor.undoGraphEdit()||processor.graphEdit(humtune::GraphEditStore::capacity-2)!=groupA||processor.graphEdit(humtune::GraphEditStore::capacity-1)!=groupB)return 199;
    // Reset the original selected edits through the production graph callback.
    // A stale selection cannot erase newer edits; undo restores the whole group.
    if(!processor.redoGraphEdit()||pitchGraph->resetSelectionCorrections())return 251;
    if(!processor.undoGraphEdit()||!pitchGraph->resetSelectionCorrections()||pitchGraph->selectedGroupCount()!=0||processor.graphEdit(humtune::GraphEditStore::capacity-1).valid())return 252;
    if(!processor.undoGraphEdit()||processor.graphEdit(humtune::GraphEditStore::capacity-2)!=groupA||processor.graphEdit(humtune::GraphEditStore::capacity-1)!=groupB||!processor.redoGraphEdit())return 253;
    std::cout<<"PASS native multi-note selection, atomic group callback and group history\n";
    pitchGraph->setHeld(false);pitchGraph->setHeld(true);
    if(!processor.addGraphEdit(groupA))return 201;
    if(!pitchGraph->selectVisibleNotes()||pitchGraph->selectedGroupCount()!=3)return 206;
    pitchGraph->setHeld(false);pitchGraph->setHeld(true);
    pitchGraph->toggleSavedSelection(10.3,57);pitchGraph->toggleSavedSelection(12.3,60);
    if(pitchGraph->selectedGroupCount()!=2)return 202;
    // Mixed selection resets only saved corrections, not measured pitch.
    if(!pitchGraph->resetSelectionCorrections()||processor.graphEdit(humtune::GraphEditStore::capacity-1).valid()||!processor.undoGraphEdit())return 254;
    pitchGraph->toggleSavedSelection(10.3,57);pitchGraph->toggleSavedSelection(12.3,60);
    if(!pitchGraph->pinSelection()||!processor.graphEdit(humtune::GraphEditStore::capacity-1).valid())return 203;
    const auto pinned=processor.graphEdit(humtune::GraphEditStore::capacity-1);
    if(pinned.targetMidi!=60||!processor.undoGraphEdit()||processor.graphEdit(humtune::GraphEditStore::capacity-1)!=groupA)return 204;
    if(!processor.redoGraphEdit()||!processor.eraseGraphEdit(12300)||!processor.eraseGraphEdit(10300))return 205;
    std::cout<<"PASS native mixed captured and saved group pin/undo/redo\n";

    pitchGraph->setHeld(false);pitchGraph->clear();
    // Refill with genuine processed note transitions, using deterministic
    // host timestamps to verify the DAW-time graph layout.
    for(int block=0;block<500;++block){
        const double hz=220.*std::exp2((double((block/65)%5)*2.+.24*std::sin(block*.24))/12.);
        for(int i=0;i<480;++i){phase+=juce::MathConstants<double>::twoPi*hz/48000.;
            const float sample=static_cast<float>(.18*std::sin(phase)+.035*std::sin(2*phase));
            voiced.setSample(0,i,sample);voiced.setSample(1,i,sample);}
        processor.processBlock(voiced,midi);
        if(block%3==0)pitchGraph->push(processor.getDetectedHz(),processor.getTargetHz(),processor.getCorrectionCents(),
            processor.getConfidence(),440.f,processor.getInputLevel(),.03f,12000+block*10,true);
    }
    if(!processor.addGraphEdit({15050,15450,64,-1,100,0,-13,{15250,6400,30,0,0}}))return 128;
    for(const auto width:{700,420}){
        editor->setSize(width,juce::roundToInt(width*640./700.));
        const auto captured=editor->createComponentSnapshot(editor->getLocalBounds(),true);
        auto file=outputDir.getChildFile(width==700?"skellytune-graph-live.png":"skellytune-graph-compact.png");
        juce::FileOutputStream stream(file);juce::PNGImageFormat png;
        if(!stream.openedOk()||!png.writeImageToStream(captured,stream))return 117;
    }
    // Verify real captured level overview navigation and cache reuse, without
    // changing the processor's transport or edit state.
    editor->setSize(700,640);
    if(!pitchGraph->navigateOverview(0.)||!pitchGraph->isHeld())return 207;
    const auto earlyOverview=pitchGraph->overviewPosition();
    const auto overviewImage=pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true);
    if(!overviewImage.isValid())return 208;
    const auto overviewBuilds=pitchGraph->overviewBuilds();
    if(!pitchGraph->navigateOverview(1.)||pitchGraph->overviewPosition()<=earlyOverview)return 209;
    if(!pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true).isValid()||pitchGraph->overviewBuilds()!=overviewBuilds)return 210;
    {
        juce::FileOutputStream stream(outputDir.getChildFile("skellytune-graph-overview-held.png"));juce::PNGImageFormat png;
        if(!stream.openedOk()||!png.writeImageToStream(overviewImage,stream))return 211;
    }
    const auto curveNote=processor.graphEdit(humtune::GraphEditStore::capacity-1);
    if(!pitchGraph->beginCurve(curveNote,false))return 212;
    pitchGraph->drawCurvePoint(double(curveNote.startMs),curveNote.targetMidi-.5);
    pitchGraph->drawCurvePoint(double(curveNote.endMs),curveNote.targetMidi+.5);
    if(!pitchGraph->finishCurve())return 213;
    const auto curveSaved=processor.graphEdit(humtune::GraphEditStore::capacity-1);
    if(!curveSaved.contour.curve.valid()||curveSaved.contour.curve.points!=33||curveSaved.contour.curve.cents.front()!=-50||curveSaved.contour.curve.cents[32]!=50||curveSaved.contour.curve.cents[16]!=0)return 214;
    {const auto image=pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true);juce::FileOutputStream stream(outputDir.getChildFile("skellytune-graph-drawn-curve.png"));juce::PNGImageFormat png;if(!stream.openedOk()||!png.writeImageToStream(image,stream))return 215;}
    juce::TextButton* inspectorEdit=nullptr;
    for(int i=0;i<pitchGraph->getNumChildComponents();++i)if(auto* b=dynamic_cast<juce::TextButton*>(pitchGraph->getChildComponent(i));b&&b->getButtonText()=="EDIT")inspectorEdit=b;
    if(!inspectorEdit||!inspectorEdit->isVisible()||!pitchGraph->getLocalBounds().contains(inspectorEdit->getBounds()))return 244;
    const auto beforeZoom=pitchGraph->lowestVisiblePitch();
    const auto zoomAnchor=std::clamp((curveNote.targetMidi+.5-beforeZoom)/24.,0.,1.);
    if(!pitchGraph->zoomPitchTo(6,zoomAnchor)||pitchGraph->visiblePitchRows()!=6)return 240;
    const int zoomLow=pitchGraph->lowestVisiblePitch();
    if(curveNote.targetMidi<zoomLow||curveNote.targetMidi>=zoomLow+6)return 241;
    {const auto image=pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true);juce::FileOutputStream stream(outputDir.getChildFile("skellytune-graph-pitch-zoom.png"));juce::PNGImageFormat png;if(!image.isValid()||!stream.openedOk()||!png.writeImageToStream(image,stream))return 242;}
    if(processor.graphEdit(humtune::GraphEditStore::capacity-1)!=curveSaved||!pitchGraph->zoomPitchTo(24,.5))return 243;
    {
        const auto noteMenu=pitchGraph->graphContextMenu((curveSaved.startMs+curveSaved.endMs)*.0005,curveSaved.targetMidi);
        const auto nearEdge=pitchGraph->graphContextMenu((curveSaved.startMs+1)*.001,curveSaved.targetMidi);
        if(!menuHas(noteMenu,11,true)||!menuHas(noteMenu,9,true)||!menuHas(nearEdge,1,false)||
           !captureGraphMenu(noteMenu,"skellytune-graph-note-menu.png"))return 260;
        juce::PopupMenu::MenuItemIterator items(noteMenu);bool capturedQuick=false;
        while(items.next()){const auto& item=items.getItem();if(item.text=="Quick settings"&&item.subMenu){capturedQuick=captureGraphMenu(*item.subMenu,"skellytune-graph-quick-menu.png");break;}}
        if(!capturedQuick)return 261;
    }
    auto controls=pitchGraph->createNoteInspector();if(!controls)return 245;
    // Exercise real relative-mode widgets, including switching back to absolute
    // mode (which deliberately clears staged changes).
    controls->setRelative(true);controls->setField(2,5);controls->setField(6,15);
    {const auto image=controls->createComponentSnapshot(controls->getLocalBounds(),true);juce::FileOutputStream stream(outputDir.getChildFile("skellytune-graph-relative-inspector.png"));juce::PNGImageFormat png;if(!image.isValid()||!stream.openedOk()||!png.writeImageToStream(image,stream))return 250;}
    controls->setRelative(false);
    controls->setField(0,17);controls->setField(1,63);controls->setField(4,67);controls->setField(6,35);controls->setField(7,65);
    {const auto image=controls->createComponentSnapshot(controls->getLocalBounds(),true);juce::FileOutputStream stream(outputDir.getChildFile("skellytune-graph-note-inspector.png"));juce::PNGImageFormat png;if(!image.isValid()||!stream.openedOk()||!png.writeImageToStream(image,stream))return 246;}
    if(!controls->apply())return 247;
    const auto controlled=processor.graphEdit(humtune::GraphEditStore::capacity-1);
    if(controlled.speedMs!=17||controlled.strength!=63||controlled.contour.vibrato.rateTenths!=67||controlled.contour.drift!=35||controlled.contour.variation!=65||controlled.contour.anchorMs!=curveSaved.contour.anchorMs||controlled.contour.curve!=curveSaved.contour.curve)return 248;
    if(controls->apply()||!processor.undoGraphEdit()||processor.graphEdit(humtune::GraphEditStore::capacity-1)!=curveSaved)return 249;
    if(!processor.undoGraphEdit()||processor.graphEdit(humtune::GraphEditStore::capacity-1)!=curveNote)return 216;
    pitchGraph->setHeld(false);
    std::cout<<"PASS native level overview navigation, cache reuse and target curve transaction\n";
    // Theme-cycle through the real graph and key-picker components, capturing
    // all material families at the same size and identical captured history.
    editor->setSize(700,640);
    std::array<juce::Colour,5> graphPanels{},graphLanes{},graphButtons{};
    for(int theme=0;theme<5;++theme){
        for(int attempt=0;attempt<5&&processor.getUiTheme()!=theme;++attempt)cycleTheme->onClick();
        if(processor.getUiTheme()!=theme)return 177;
        const auto graphImage=pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true);
        if(!graphImage.isValid())return 178;
        graphPanels[size_t(theme)]=graphImage.getPixelAt(2,2);
        graphLanes[size_t(theme)]=graphImage.getPixelAt(50,graphImage.getHeight()-50);
        auto* button=pitchGraph->getChildComponent(0);if(!button)return 179;
        const auto buttonImage=button->createComponentSnapshot(button->getLocalBounds(),true);
        if(!buttonImage.isValid())return 179;
        graphButtons[size_t(theme)]=buttonImage.getPixelAt(6,6);
        const auto builds=pitchGraph->gridRasterBuilds();
        if(!pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true).isValid()||pitchGraph->gridRasterBuilds()!=builds)return 180;
        for(int earlier=0;earlier<theme;++earlier){
            if(graphPanels[size_t(theme)]==graphPanels[size_t(earlier)]||graphButtons[size_t(theme)]==graphButtons[size_t(earlier)])return 181;
        }
        juce::FileOutputStream graphFile(outputDir.getChildFile("skellytune-graph-theme"+juce::String(theme)+".png"));
        juce::PNGImageFormat format;
        if(!graphFile.openedOk()||!format.writeImageToStream(graphImage,graphFile))return 182;
        for(bool flats:{false,true}){
            auto grid=picker->makeGrid([](int){});grid->selectSpelling(flats);
            auto image=grid->createComponentSnapshot(grid->getLocalBounds(),true);
            if(!image.isValid())return 183;
            // Active tabs must not contain the former saturated green stripe.
            const auto tab=grid->getChildComponent(flats?0:1)->getBounds().reduced(5,3);
            for(int y=tab.getBottom()-4;y<tab.getBottom();++y)for(int x=tab.getX();x<tab.getRight();++x){
                const auto pixel=image.getPixelAt(x,y);
                if(pixel.getGreen()>180&&int(pixel.getGreen())-int(pixel.getRed())>80&&int(pixel.getGreen())-int(pixel.getBlue())>80)return 184;
            }
            juce::FileOutputStream keyFile(outputDir.getChildFile("skellytune-key-theme"+juce::String(theme)+(flats?"-flats.png":"-sharps.png")));
            if(!keyFile.openedOk()||!format.writeImageToStream(image,keyFile))return 185;
        }
    }
    picker->setFlats(false);
    // Restore the prior Forest benchmark material to compare with old reports.
    for(int attempt=0;attempt<5&&processor.getUiTheme()!=2;++attempt)cycleTheme->onClick();
    std::cout<<"PASS graph and picker theme snapshots, no tab underline, static grid reuse\n";
    std::cout<<"PASS live graph from real processor readbacks, "<<pitchGraph->voicedSamples()<<" voiced samples\n";
    // Measure actual graph snapshots with full bounded history, not a
    // fabricated UI mockup. Capture values here are synthetic stress input.
    auto history=std::make_unique<humtune::graph::Capture>();
    for(int i=0;i<int(humtune::graph::Capture::capacity);++i){
        const float hz=220.f*std::exp2(float((i/12)%17)/12.f);
        history->push(i*15,hz,hz,0.f,.95f,440.f,.2f);
    }
    pitchGraph->setHeld(false);pitchGraph->clear();
    pitchGraph->syncCapture(*history,humtune::graph::Capture::capacity*humtune::graph::Capture::bucketMs,false);pitchGraph->setHeld(true);
    editor->setSize(700,640);
    std::vector<double> graphPaint,graphSync;
    unsigned traceBuilds=0;
    for(int i=0;i<40;++i){
        auto start=std::chrono::steady_clock::now();
        const auto shot=pitchGraph->createComponentSnapshot(pitchGraph->getLocalBounds(),true);
        graphPaint.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        if(!shot.isValid())return 145;
        if(i==0)traceBuilds=pitchGraph->tracePathBuilds();
        else if(pitchGraph->tracePathBuilds()!=traceBuilds)return 189;
    }
    pitchGraph->setHeld(false);
    for(int i=0;i<40;++i){
        const int ms=int(humtune::graph::Capture::capacity*humtune::graph::Capture::bucketMs)+i*15;
        history->push(ms,220,220,0,.95f,440,.2f);
        auto start=std::chrono::steady_clock::now();pitchGraph->syncCapture(*history,ms,true);
        graphSync.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    }
    const auto p99=[](std::vector<double>& values){std::sort(values.begin(),values.end());return values[size_t((values.size()-1)*.99)];};
    juce::String report="{\"graph_held_snapshot_p99_ms\":"+juce::String(p99(graphPaint),6)+",\"graph_live_sync_p99_ms\":"+juce::String(p99(graphSync),6)+",\"processor_runs\":[";
    std::cout<<"Graph full-history held snapshot p99 "<<p99(graphPaint)<<" ms, live sync p99 "<<p99(graphSync)<<" ms\n";
    actualEditor->setGraphMode(false);
    editor.reset();
    processor.releaseResources();
    // Four real JUCE processor instances, editor closed, preallocated audio.
    // Offline wall-clock timing; this is not a physical DAW deadline claim.
    bool firstRun=true;
    for(const int rate:{48000,192000})for(const int block:{32,128}){
        std::array<std::unique_ptr<HumHouseVocalTuneProcessor>,4> instances;
        std::array<juce::AudioBuffer<float>,4> buffers;
        juce::MidiBuffer notes;
        std::vector<float> source(size_t(rate)*2);
        for(int j=0;j<rate*2;++j){const double t=double(j)/rate;source[size_t(j)]=float(.18*std::sin(juce::MathConstants<double>::twoPi*220.*t)+.035*std::sin(juce::MathConstants<double>::twoPi*440.*t));}
        for(size_t j=0;j<instances.size();++j){
            instances[j]=std::make_unique<HumHouseVocalTuneProcessor>();
            instances[j]->applyScaleToKeys(0,0);
            instances[j]->getAPVTS().getParameter("retune")->setValueNotifyingHost(1.f);
            auto* formant=instances[j]->getAPVTS().getParameter("formantShiftWide");if(!formant)return 146;
            formant->setValueNotifyingHost(formant->convertTo0to1(12.f));
            instances[j]->prepareToPlay(rate,block);buffers[j].setSize(2,block);
            if(instances[j]->getLatencySamples()!=std::max(8,int(std::lround(.0002*rate))))return 147;
        }
        std::vector<double> times;times.reserve(size_t(rate)*15/block+1);
        int misses=0;double peak=0;
        const double deadline=1000.*block/rate;
        for(int offset=0;offset+block<=rate*15;offset+=block){
            for(auto& audio:buffers)for(int i=0;i<block;++i){
                const float x=source[size_t(offset+i)%source.size()];
                audio.setSample(0,i,x);audio.setSample(1,i,-.5f*x);
            }
            const auto start=std::chrono::steady_clock::now();
            for(size_t j=0;j<instances.size();++j)instances[j]->processBlock(buffers[j],notes);
            const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            times.push_back(ms);misses+=ms>deadline;
            for(const auto& audio:buffers)for(int c=0;c<2;++c)for(int i=0;i<block;++i){
                const float x=audio.getSample(c,i);if(!std::isfinite(x))return 148;peak=std::max(peak,double(std::abs(x)));
            }
        }
        for(auto& instance:instances){if(instance->getLatencySamples()!=std::max(8,int(std::lround(.0002*rate))))return 149;instance->releaseResources();}
        const double tail=p99(times);
        if(!firstRun)report+=",";
        firstRun=false;
        report+="{\"sample_rate\":"+juce::String(rate)+",\"block\":"+juce::String(block)+",\"instances\":4,\"seconds\":15,\"p99_ms\":"+juce::String(tail,6)+",\"max_ms\":"+juce::String(times.back(),6)+",\"deadline_ms\":"+juce::String(deadline,6)+",\"misses\":"+juce::String(misses)+",\"peak\":"+juce::String(peak,6)+"}";
        std::cout<<"Four processors "<<rate<<"/"<<block<<" p99 "<<tail<<" ms, deadline misses "<<misses<<"\n";
    }
    report+="]}";
    if(!outputDir.getChildFile("native-performance.json").replaceWithText(report))return 150;
    std::cout << "PASS approved retune direction: clockwise faster; "
                 "display 0=instant, 100=slow\n";
    return 0;
}

int main(int argc,char** argv) {
    const int result=runSmoke(argc,argv);
    std::cout << "SkellyTune editor smoke exit code " << result << std::endl;
    return result;
}
