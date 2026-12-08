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
    static constexpr std::array<int,7> visibleScales{{0,1,2,3,4,5,7}};
    static constexpr bool isVisibleScale(int scale) noexcept {
        for(int id:visibleScales)if(id==scale)return true;
        return false;
    }
    struct Skin {
        juce::Colour panel{0xff17191a},edge{0xff545a5d},text{0xffe7e9e7},accent{0xff39ff1a};
    };
    static juce::String noteName(int pitchClass,bool flats){
        static constexpr const char* sharpNames[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        static constexpr const char* flatNames[]={"C","D\xe2\x99\xad","D","E\xe2\x99\xad","E","F","G\xe2\x99\xad","G","A\xe2\x99\xad","A","B\xe2\x99\xad","B"};
        const int pc=std::clamp(pitchClass,0,11);
        return juce::String::fromUTF8((flats?flatNames:sharpNames)[pc]);
    }
    class Grid final : public juce::PopupMenu::CustomComponent {
        class Tile final : public juce::TextButton {
        public:
            bool tab=false,accidental=false;
            float zoom=1.f;
            Skin skin;
            void paintButton(juce::Graphics& g,bool over,bool down) override {
                const bool selected=getToggleState();
                const auto b=getLocalBounds().toFloat().reduced(1.5f*zoom);
                const float radius=3.f*zoom;
                auto top=skin.panel.interpolatedWith(juce::Colours::white,accidental?.035f:.09f);
                auto bottom=skin.panel.darker(.3f);
                if(tab){top=skin.panel.brighter(selected?.21f:.05f);bottom=skin.panel.darker(.12f);}
                if(over){top=top.brighter(.15f);bottom=bottom.brighter(.09f);}
                if(down){top=top.darker(.2f);bottom=bottom.darker(.2f);}
                if(selected&&!tab){top=top.interpolatedWith(skin.accent,.15f);bottom=bottom.interpolatedWith(skin.accent,.07f);}
                g.setColour(juce::Colours::black.withAlpha(.6f));g.fillRoundedRectangle(b.translated(0,zoom),radius);
                juce::ColourGradient face(top,b.getX(),b.getY(),bottom,b.getX(),b.getBottom(),false);
                g.setGradientFill(face);g.fillRoundedRectangle(b,radius);
                g.setColour(selected||hasKeyboardFocus(true)?skin.accent.withAlpha(.85f):skin.edge.withAlpha(over?.9f:.55f));
                g.drawRoundedRectangle(b,radius,juce::jmax(.7f,zoom*.8f));
                if(selected&&tab){g.setColour(skin.accent.withAlpha(.9f));g.fillRoundedRectangle(b.withTrimmedTop(b.getHeight()-2.f*zoom).reduced(5.f*zoom,0),zoom);}
                g.setColour(selected&&!tab?skin.accent:skin.text.withAlpha(selected||over?1.f:.88f));
                g.setFont(juce::Font(juce::FontOptions(juce::jmax(tab?11.f:13.f,(tab?12.f:15.f)*zoom)).withStyle(selected?"Bold":"Regular")));
                g.drawFittedText(getButtonText(),getLocalBounds().reduced(3),juce::Justification::centred,1,.9f);
            }
        };
    public:
        Grid(bool useFlats,int selectedId,float sizeScale,Skin colours,std::function<void(bool)> spellingChanged,std::function<void(int)> chosen)
            :CustomComponent(false),flats(useFlats),selected(selectedId),zoom(sizeScale),skin(colours),onSpelling(std::move(spellingChanged)),onChoose(std::move(chosen)){
            setName("Key spelling picker");
            for(int i=0;i<2;++i){auto& tab=tabs[size_t(i)];tab.tab=true;tab.zoom=zoom;tab.skin=skin;
                tab.setButtonText(i==0?"Flats":"Sharps");tab.setName(tab.getButtonText());
                tab.onClick=[this,i]{flats=i==0;refresh();if(onSpelling)onSpelling(flats);};addAndMakeVisible(tab);}
            for(int i=0;i<12;++i){auto& note=notes[size_t(i)];note.zoom=zoom;note.skin=skin;note.accidental=i==1||i==3||i==6||i==8||i==10;
                note.onClick=[this,i]{pick(i+1);};addAndMakeVisible(note);}
            none.tab=true;none.zoom=zoom;none.skin=skin;none.setButtonText("None");none.setName("Clear key");
            none.onClick=[this]{pick(clearId);};addAndMakeVisible(none);refresh();
            int w=0,h=0;getIdealSize(w,h);setSize(w,h);
        }
        void getIdealSize(int& w,int& h) override {w=juce::roundToInt(166.f*zoom);h=juce::roundToInt(183.f*zoom);}
        void resized() override {
            auto area=getLocalBounds().reduced(juce::roundToInt(5.f*zoom));
            auto header=area.removeFromTop(juce::roundToInt(27.f*zoom));
            tabs[0].setBounds(header.removeFromLeft(header.getWidth()/2));tabs[1].setBounds(header);
            area.removeFromTop(juce::roundToInt(4.f*zoom));
            none.setBounds(area.removeFromBottom(juce::roundToInt(25.f*zoom)));
            area.removeFromBottom(juce::roundToInt(4.f*zoom));
            for(int i=0;i<12;++i){const int col=i%3,row=i/3;
                const int x0=area.getX()+col*area.getWidth()/3,x1=area.getX()+(col+1)*area.getWidth()/3;
                const int y0=area.getY()+row*area.getHeight()/4,y1=area.getY()+(row+1)*area.getHeight()/4;
                notes[size_t(i)].setBounds(x0,y0,x1-x0,y1-y0);}
        }
        void paint(juce::Graphics& g) override {
            g.fillAll(skin.panel.darker(.2f));
            const auto b=getLocalBounds().toFloat().reduced(.5f);
            g.setColour(skin.edge.withAlpha(.8f));g.drawRoundedRectangle(b,4.f*zoom,1.f);
            g.setColour(skin.edge.withAlpha(.45f));
            g.drawHorizontalLine(tabs[0].getBottom()+1,5.f*zoom,float(getWidth())-5.f*zoom);
            g.drawHorizontalLine(none.getY()-2,5.f*zoom,float(getWidth())-5.f*zoom);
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
        void pick(int id){selected=id;refresh();if(onChoose)onChoose(id);if(getItem()!=nullptr)triggerMenuItem();}
        bool flats=false;int selected=0;float zoom=1.f;Skin skin;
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
        const Skin skin{findColour(juce::PopupMenu::backgroundColourId),findColour(juce::ComboBox::outlineColourId),
                        findColour(juce::ComboBox::textColourId),juce::Colour(0xff39ff1a)};
        return std::make_unique<Grid>(flats,getSelectedId(),std::clamp(getHeight()/30.f,.85f,1.6f),skin,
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
