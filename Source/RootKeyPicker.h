#pragma once
#include <JuceHeader.h>
#include <array>
#include <algorithm>
#include <functional>
#include <memory>

namespace humtune {
// UI-only spelling. IDs always remain the same 12 chromatic pitch classes.
class RootKeyPicker final : public juce::ComboBox {
public:
    static constexpr int clearId=1000;
    static constexpr int visibleScaleCount=8;
    static juce::String noteName(int pitchClass,bool flats){
        static constexpr const char* sharpNames[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        static constexpr const char* flatNames[]={"C","D\xe2\x99\xad","D","E\xe2\x99\xad","E","F","G\xe2\x99\xad","G","A\xe2\x99\xad","A","B\xe2\x99\xad","B"};
        const int pc=std::clamp(pitchClass,0,11);
        return juce::String::fromUTF8((flats?flatNames:sharpNames)[pc]);
    }
    class Grid final : public juce::PopupMenu::CustomComponent {
        class Tile final : public juce::TextButton {
        public:
            bool tab=false;
            float zoom=1.f;
            void paintButton(juce::Graphics& g,bool over,bool down) override {
                const bool selected=getToggleState();
                auto b=getLocalBounds().toFloat().reduced(1.f*zoom);
                if(selected||over||down){
                    const auto fill=tab?juce::Colour(selected?0xff484848:0xff373737)
                                       :juce::Colour(selected?0xff414941:0xff393939);
                    g.setColour(fill);g.fillRoundedRectangle(b,2.f*zoom);
                }
                if(hasKeyboardFocus(true)){
                    g.setColour(juce::Colour(0xff979797));g.drawRoundedRectangle(b,2.f*zoom,1.f);
                }
                g.setColour(selected?(tab?juce::Colour(0xffeeeeee):juce::Colour(0xffbce6b5))
                                     :juce::Colour(over?0xffeeeeee:0xffaaaaaa));
                g.setFont(juce::Font(juce::FontOptions((tab?12.f:15.f)*zoom).withStyle(selected?"Bold":"Regular")));
                g.drawFittedText(getButtonText(),getLocalBounds().reduced(2),juce::Justification::centred,1,.9f);
            }
        };
    public:
        Grid(bool useFlats,int selectedId,float sizeScale,std::function<void(bool)> spellingChanged,std::function<void(int)> chosen)
            :CustomComponent(false),flats(useFlats),selected(selectedId),zoom(sizeScale),onSpelling(std::move(spellingChanged)),onChoose(std::move(chosen)){
            setName("Key spelling picker");
            for(int i=0;i<2;++i){auto& tab=tabs[size_t(i)];tab.tab=true;tab.zoom=zoom;
                tab.setButtonText(i==0?"Flats":"Sharps");tab.setName(tab.getButtonText());
                tab.onClick=[this,i]{flats=i==0;refresh();if(onSpelling)onSpelling(flats);};addAndMakeVisible(tab);}
            for(int i=0;i<12;++i){auto& note=notes[size_t(i)];note.zoom=zoom;
                note.onClick=[this,i]{pick(i+1);};addAndMakeVisible(note);}
            none.tab=true;none.zoom=zoom;none.setButtonText("None");none.setName("Clear key");
            none.onClick=[this]{pick(clearId);};addAndMakeVisible(none);refresh();
            int w=0,h=0;getIdealSize(w,h);setSize(w,h);
        }
        void getIdealSize(int& w,int& h) override {w=juce::roundToInt(154.f*zoom);h=juce::roundToInt(160.f*zoom);}
        void resized() override {
            auto area=getLocalBounds().reduced(juce::roundToInt(3.f*zoom));
            auto header=area.removeFromTop(juce::roundToInt(25.f*zoom));
            tabs[0].setBounds(header.removeFromLeft(header.getWidth()/2));tabs[1].setBounds(header);
            none.setBounds(area.removeFromBottom(juce::roundToInt(24.f*zoom)));
            for(int i=0;i<12;++i){const int col=i%3,row=i/3;
                const int x0=area.getX()+col*area.getWidth()/3,x1=area.getX()+(col+1)*area.getWidth()/3;
                const int y0=area.getY()+row*area.getHeight()/4,y1=area.getY()+(row+1)*area.getHeight()/4;
                notes[size_t(i)].setBounds(x0,y0,x1-x0,y1-y0);}
        }
        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colour(0xff292929));g.setColour(juce::Colour(0xff454545));
            g.drawHorizontalLine(juce::roundToInt(28.f*zoom),3.f*zoom,float(getWidth())-3.f*zoom);
            g.drawHorizontalLine(none.getY(),3.f*zoom,float(getWidth())-3.f*zoom);
        }
        void selectSpelling(bool useFlats){tabs[useFlats?0:1].onClick();}
        juce::TextButton& noteButton(int pc){return notes[size_t(std::clamp(pc,0,11))];}
        juce::TextButton& clearButton(){return none;}
    private:
        void refresh(){
            tabs[0].setToggleState(flats,juce::dontSendNotification);tabs[1].setToggleState(!flats,juce::dontSendNotification);
            for(int i=0;i<12;++i){auto& n=notes[size_t(i)];n.setButtonText(noteName(i,flats));n.setName(n.getButtonText());
                n.setToggleState(selected==i+1,juce::dontSendNotification);}
            none.setToggleState(selected==0||selected==clearId,juce::dontSendNotification);
        }
        void pick(int id){if(onChoose)onChoose(id);if(getItem()!=nullptr)triggerMenuItem();}
        bool flats=false;int selected=0;float zoom=1.f;
        std::function<void(bool)> onSpelling;std::function<void(int)> onChoose;
        std::array<Tile,2> tabs;std::array<Tile,12> notes;Tile none;
    };
    ~RootKeyPicker() override {if(popupOpen)juce::PopupMenu::dismissAllActiveMenus();}
    bool usesFlats() const noexcept{return flats;}
    void setFlats(bool value){
        if(flats==value)return;
        const int selected=getSelectedId();flats=value;
        for(int pc=0;pc<12;++pc)changeItemText(pc+1,noteName(pc,flats));
        setSelectedId(selected,juce::dontSendNotification);
    }
    std::unique_ptr<Grid> makeGrid(std::function<void(int)> choice){
        const auto safe=juce::Component::SafePointer<RootKeyPicker>(this);
        return std::make_unique<Grid>(flats,getSelectedId(),std::clamp(getHeight()/30.f,.78f,1.6f),
            [safe](bool useFlats){if(safe!=nullptr)safe->setFlats(useFlats);},std::move(choice));
    }
    void showPopup() override {
        if(popupOpen)return;
        if(!isEnabled()){hidePopup();return;}
        popupOpen=true;
        auto choice=std::make_shared<int>(0);
        auto grid=makeGrid([choice](int id){*choice=id;});
        int w=0,h=0;grid->getIdealSize(w,h);
        juce::PopupMenu menu;menu.setLookAndFeel(&getLookAndFeel());
        menu.addCustomItem(1,std::move(grid),nullptr,"Key selector");
        const auto safe=juce::Component::SafePointer<RootKeyPicker>(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(*this).withMinimumWidth(w).withMaximumNumColumns(1),
            [safe,choice](int result){if(safe!=nullptr){safe->popupOpen=false;safe->hidePopup();
                if(result==1&&*choice>0)safe->setSelectedId(*choice,juce::sendNotificationSync);}});
    }
private:
    bool flats=false,popupOpen=false;
};
} // namespace humtune
