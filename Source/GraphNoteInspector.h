#pragma once
#include <JuceHeader.h>
#include "GraphInspectorModel.h"
#include <functional>
namespace humtune::graph {
// Staged controls: no audio or state mutation until one explicit Apply.
class NoteInspector final : public juce::Component {
public:
    using Store=GraphEditStore;
    using Commit=std::function<bool(const Store::Snapshot&)>;
    NoteInspector(Store::Snapshot source,InspectorPatch::Models measured,juce::Colour bg,juce::Colour line,juce::Colour ink,juce::Colour green,Commit commit)
        :original(source),models(std::move(measured)),background(bg),edge(line),text(ink),accent(green),onCommit(std::move(commit)){
        static constexpr const char* labels[]{"Retune","Strength","Fine pitch","Formant","Vib rate","Vib depth","Keep drift","Keep variation"};
        for(int i=0;i<InspectorPatch::fields;++i){auto& slider=sliders[size_t(i)];auto& check=checks[size_t(i)];
            const int initial=InspectorPatch::value(original.records[0],i);bool mixed=false;
            for(int j=1;j<original.count;++j)mixed|=InspectorPatch::value(original.records[size_t(j)],i)!=initial;
            check.setButtonText(juce::String(labels[i])+(mixed?" (mix)":""));check.setColour(juce::ToggleButton::textColourId,text);
            check.setColour(juce::ToggleButton::tickColourId,accent);check.setColour(juce::ToggleButton::tickDisabledColourId,edge);
            check.setTooltip("Check to apply this setting to the entire selection.");
            slider.setSliderStyle(juce::Slider::LinearHorizontal);slider.setTextBoxStyle(juce::Slider::TextBoxRight,false,68,23);
            slider.setRange(InspectorPatch::minimum[size_t(i)],InspectorPatch::maximum[size_t(i)],1.);
            slider.textFromValueFunction=[this,i](double x){const int v=int(std::lround(x));const bool relative=relativeButton.getToggleState();if(!relative&&((i==0&&v==-1)||(i==3&&v==-13)))return juce::String("Global");const juce::String sign=relative&&v>0?"+":"";if(i==4)return sign+juce::String(v*.1,1)+" Hz";return sign+juce::String(v)+(i==0?" ms":(i==1||i>=6)?"%":i==3?" st":" c");};
            slider.valueFromTextFunction=[this,i](const juce::String& s){if(!relativeButton.getToggleState()&&s.trim().equalsIgnoreCase("Global")&&(i==0||i==3))return double(InspectorPatch::minimum[size_t(i)]);return s.getDoubleValue()*(i==4?10.:1.);};
            slider.setValue(initial,juce::dontSendNotification);slider.setName(labels[i]);
            slider.setColour(juce::Slider::trackColourId,accent.withAlpha(.64f));slider.setColour(juce::Slider::thumbColourId,accent);
            slider.setColour(juce::Slider::backgroundColourId,edge);slider.setColour(juce::Slider::textBoxTextColourId,text);
            slider.setColour(juce::Slider::textBoxBackgroundColourId,background.darker(.35f));slider.setColour(juce::Slider::textBoxOutlineColourId,edge);
            slider.onValueChange=[this,i]{checks[size_t(i)].setToggleState(true,juce::dontSendNotification);message.clear();repaint();};
            if(i>=6){
                bool supported=true;
                for(int j=0;j<original.count;++j)supported&=original.records[size_t(j)].contour.valid()||models[size_t(j)].valid();
                if(!supported){
                    check.setEnabled(false);slider.setEnabled(false);
                    const juce::String reason="Every selected note needs a captured or saved pitch trend.";
                    check.setTooltip(reason);slider.setTooltip(reason);
                }
            }
            addAndMakeVisible(check);addAndMakeVisible(slider);
        }
        addAndMakeVisible(relativeButton);relativeButton.setColour(juce::ToggleButton::textColourId,text);
        relativeButton.setColour(juce::ToggleButton::tickColourId,accent);
        relativeButton.setTooltip("Adjust each note by the same amount; inherited settings and range conflicts reject the entire operation.");
        relativeButton.onClick=[this]{resetStaging();};
        for(auto* button:{&applyButton,&cancelButton}){addAndMakeVisible(*button);button->setColour(juce::TextButton::buttonColourId,background.interpolatedWith(edge,.45f));button->setColour(juce::TextButton::textColourOffId,text);}
        applyButton.setColour(juce::TextButton::buttonColourId,accent.withMultipliedBrightness(.40f));
        applyButton.onClick=[this]{if(apply())dismiss();};cancelButton.onClick=[this]{dismiss();};setSize(350,150+32*InspectorPatch::fields);
    }
    bool apply(){
        InspectorPatch patch;patch.relative=relativeButton.getToggleState();for(int i=0;i<InspectorPatch::fields;++i){patch.enabled[size_t(i)]=checks[size_t(i)].getToggleState();patch.values[size_t(i)]=int(std::lround(sliders[size_t(i)].getValue()));}
        Store::Snapshot next;if(!patch.build(original,next,&models)){message=patch.relative?"Range or Global conflict; adjust selected settings.":"Check a valid setting first.";repaint();return false;}
        if(!onCommit||!onCommit(next)){message="Selection changed or values unchanged. Reopen EDIT.";repaint();return false;}
        return true;
    }
    void setField(int field,int value){if(field>=0&&field<InspectorPatch::fields&&sliders[size_t(field)].isEnabled()){sliders[size_t(field)].setValue(value,juce::sendNotificationSync);checks[size_t(field)].setToggleState(true,juce::dontSendNotification);}}
    void setRelative(bool value){if(relativeButton.getToggleState()!=value){relativeButton.setToggleState(value,juce::dontSendNotification);resetStaging();}}
    void resized() override{
        auto b=getLocalBounds().reduced(12);b.removeFromTop(49);relativeButton.setBounds(b.removeFromTop(28));for(int i=0;i<InspectorPatch::fields;++i){auto row=b.removeFromTop(32);checks[size_t(i)].setBounds(row.removeFromLeft(126));sliders[size_t(i)].setBounds(row.reduced(2,2));}
        auto buttons=b.removeFromBottom(28);applyButton.setBounds(buttons.removeFromRight(86));buttons.removeFromRight(6);cancelButton.setBounds(buttons.removeFromRight(76));
    }
    void paint(juce::Graphics& g) override{
        g.fillAll(background);
        const auto bounds=getLocalBounds().toFloat().reduced(.5f);
        juce::ColourGradient face(background.interpolatedWith(edge,.10f),0,bounds.getY(),background.darker(.10f),0,bounds.getBottom(),false);
        g.setGradientFill(face);g.fillRoundedRectangle(bounds,4.f);
        g.setColour(edge);g.drawRoundedRectangle(bounds,4.f,1.f);
        g.setColour(edge.withAlpha(.45f));g.drawHorizontalLine(53,12.f,float(getWidth()-12));
        for(int i=1;i<InspectorPatch::fields;++i)g.drawHorizontalLine(89+i*32,12.f,float(getWidth()-12));
        g.setColour(accent);g.setFont(juce::Font(juce::FontOptions(15.f).withStyle("Bold")));g.drawText(juce::String(original.count)+ (original.count==1?" NOTE":" NOTES")+"  /  INSPECTOR",12,9,getWidth()-24,21,juce::Justification::centredLeft);
        g.setColour(text);g.setFont(juce::Font(juce::FontOptions(11.5f)));g.drawFittedText(relativeButton.getToggleState()?"Apply equal offsets; preserve differences.":"Only checked settings are applied. Drag or type a value.",12,30,getWidth()-24,20,juce::Justification::centredLeft,1);
        if(message.isNotEmpty()){g.setColour(juce::Colour(0xffeac184));g.drawFittedText(message,12,91+InspectorPatch::fields*32,getWidth()-24,14,juce::Justification::centredLeft,1);}
    }
private:
    void resetStaging(){
        const bool relative=relativeButton.getToggleState();
        for(int i=0;i<InspectorPatch::fields;++i){auto& slider=sliders[size_t(i)];const int d=InspectorPatch::deltaLimit(i);
            slider.setRange(relative?-d:InspectorPatch::minimum[size_t(i)],relative?d:InspectorPatch::maximum[size_t(i)],1.);
            slider.setValue(relative?0:InspectorPatch::value(original.records[0],i),juce::dontSendNotification);
            slider.updateText();checks[size_t(i)].setToggleState(false,juce::dontSendNotification);}
        message.clear();repaint();
    }
    void dismiss(){if(auto* box=findParentComponentOfClass<juce::CallOutBox>())box->dismiss();}
    Store::Snapshot original;InspectorPatch::Models models;juce::Colour background,edge,text,accent;Commit onCommit;
    std::array<juce::Slider,InspectorPatch::fields> sliders;std::array<juce::ToggleButton,InspectorPatch::fields> checks;
    juce::ToggleButton relativeButton{"Relative adjustment"};
    juce::TextButton applyButton{"APPLY"},cancelButton{"CANCEL"};juce::String message;
};
}
