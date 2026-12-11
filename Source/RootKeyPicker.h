#pragma once
#include <JuceHeader.h>
#include <array>
#include <algorithm>
#include <functional>
#include <memory>

namespace humtune {
// Compact selector rows with non-destructive hover previews. The popup owns
// its components and callbacks use SafePointer across asynchronous dismissal.
class PreviewCombo : public juce::ComboBox {
    class Row final : public juce::PopupMenu::CustomComponent {
    public:
        Row(juce::String text,int id,bool selected,int width,int height,std::function<void(int)> preview)
            :CustomComponent(true),label(std::move(text)),itemId(id),chosen(selected),w(width),h(height),onPreview(std::move(preview)){setName(label);}
        void getIdealSize(int& width,int& height) override{width=w;height=h;}
        void mouseEnter(const juce::MouseEvent&) override{if(onPreview)onPreview(itemId);}
        void mouseExit(const juce::MouseEvent&) override{if(onPreview)onPreview(-1);}
        void paint(juce::Graphics& g) override{
            const auto b=getLocalBounds().toFloat().reduced(3.f,1.f);
            const auto green=juce::Colour(0xff39ff1a);
            if(isItemHighlighted()||isMouseOver()||chosen){g.setColour(green.withAlpha(isItemHighlighted()||isMouseOver()?.20f:.09f));g.fillRoundedRectangle(b,3.f);}
            const auto marker=b.withWidth(12.f).withSizeKeepingCentre(7.f,7.f);
            if(chosen){g.setColour(green);g.fillRoundedRectangle(marker,1.f);}
            g.setColour(findColour(juce::PopupMenu::textColourId));g.setFont(getLookAndFeel().getPopupMenuFont());
            g.drawFittedText(label,b.withTrimmedLeft(16.f).withTrimmedRight(3.f).toNearestInt(),juce::Justification::centredLeft,1,.9f);
        }
    private:
        juce::String label;int itemId;bool chosen;int w,h;std::function<void(int)> onPreview;
    };
public:
    std::function<void(int)> onPreview;
    bool popupOpen() const noexcept{return open;}
    ~PreviewCombo() override{if(open)juce::PopupMenu::dismissAllActiveMenus();}
    int popupWidth(){
        const auto font=getLookAndFeel().getPopupMenuFont();int width=90;
        for(int i=0;i<getNumItems();++i){juce::GlyphArrangement glyphs;glyphs.addLineOfText(font,getItemText(i),0.f,0.f);width=std::max(width,juce::roundToInt(glyphs.getBoundingBox(0,-1,true).getWidth())+30);}
        return width;
    }
    std::unique_ptr<juce::PopupMenu::CustomComponent> makeRow(int index,int width){
        const int id=getItemId(index);const auto safe=juce::Component::SafePointer<PreviewCombo>(this);
        auto row=std::make_unique<Row>(getItemText(index),id,id==getSelectedId(),width,std::max(23,getHeight()),[safe](int hover){if(safe&&safe->onPreview)safe->onPreview(hover);});
        row->setLookAndFeel(&getLookAndFeel());row->setSize(width,std::max(23,getHeight()));return row;
    }
    void showPopup() override{
        if(open||!isEnabled()){if(!isEnabled())hidePopup();return;}
        open=true;juce::PopupMenu menu;menu.setLookAndFeel(&getLookAndFeel());const int width=popupWidth();
        const auto safe=juce::Component::SafePointer<PreviewCombo>(this);
        for(int i=0;i<getNumItems();++i)menu.addCustomItem(getItemId(i),makeRow(i,width),nullptr,getItemText(i));
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(*this).withMinimumWidth(width).withMaximumNumColumns(1),[safe](int id){if(safe){safe->open=false;safe->hidePopup();if(safe->onPreview)safe->onPreview(-1);if(id>0)safe->setSelectedId(id,juce::sendNotificationSync);}});
    }
private:bool open=false;
};
// Parameter attachments also emit onClick during host updates. Only actual
// user activation may recognize a new named scale or take custom ownership.
class PianoKey : public juce::TextButton {
public:
    std::function<void()> onUserEdit;
    void internalClickCallback(const juce::ModifierKeys& modifiers) override{
        juce::TextButton::internalClickCallback(modifiers);
        if(onUserEdit)onUserEdit();
    }
};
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
            bool tab=false,accidental=false,clearTile=false;
            float zoom=1.f;
            Skin skin;
            std::function<void(bool)> preview;
            void mouseEnter(const juce::MouseEvent& e) override{juce::TextButton::mouseEnter(e);if(preview)preview(true);}
            void mouseExit(const juce::MouseEvent& e) override{juce::TextButton::mouseExit(e);if(preview)preview(false);}
            void paintButton(juce::Graphics& g,bool over,bool down) override {
                const bool selected=getToggleState();
                const auto b=getLocalBounds().toFloat().reduced(1.75f*zoom);
                const float radius=3.f*zoom;
                auto top=skin.panel.interpolatedWith(juce::Colours::white,accidental?.025f:.12f);
                auto bottom=skin.panel.darker(.3f);
                if(tab){top=skin.panel.interpolatedWith(juce::Colours::white,selected?.24f:.065f);bottom=skin.panel.interpolatedWith(juce::Colours::white,selected?.12f:.01f);}
                if(clearTile){top=skin.panel.brighter(selected?.12f:.03f);bottom=skin.panel.darker(.18f);}
                if(over){top=top.brighter(.15f);bottom=bottom.brighter(.09f);}
                if(down){top=top.darker(.2f);bottom=bottom.darker(.2f);}
                if(selected&&!tab){top=top.interpolatedWith(skin.accent,.16f);bottom=bottom.interpolatedWith(skin.accent,.07f);}
                if(tab&&selected&&!clearTile){top=top.interpolatedWith(skin.accent,.09f);bottom=bottom.interpolatedWith(skin.accent,.06f);}
                g.setColour(juce::Colours::black.withAlpha(.6f));g.fillRoundedRectangle(b.translated(0,zoom),radius);
                juce::ColourGradient face(top,b.getX(),b.getY(),bottom,b.getX(),b.getBottom(),false);
                g.setGradientFill(face);g.fillRoundedRectangle(b,radius);
                g.setColour(hasKeyboardFocus(true)||(selected&&!tab)?skin.accent.withAlpha(.78f):skin.edge.withAlpha(selected?.95f:over?.8f:.4f));
                g.drawRoundedRectangle(b,radius,juce::jmax(.7f,zoom*.8f));
                if(selected&&!tab){g.setColour(skin.accent);g.fillRoundedRectangle(juce::Rectangle<float>(b.getX()+4*zoom,b.getY()+4*zoom,3.5f*zoom,3.5f*zoom),.6f*zoom);}
                g.setColour(selected&&!tab?skin.accent:skin.text.withAlpha(selected||over?1.f:clearTile?.72f:.9f));
                g.setFont(juce::Font(juce::FontOptions(juce::jmax(tab?11.5f:14.f,(tab?12.5f:16.f)*zoom)).withStyle(selected?"Bold":"Regular")));
                g.drawFittedText(getButtonText(),getLocalBounds().reduced(3),juce::Justification::centred,1,.9f);
            }
        };
    public:
        Grid(bool useFlats,int selectedId,float sizeScale,Skin colours,std::function<void(bool)> spellingChanged,std::function<void(int)> chosen,std::function<void(int)> preview={})
            :CustomComponent(false),flats(useFlats),selected(selectedId),zoom(sizeScale),skin(colours),onSpelling(std::move(spellingChanged)),onChoose(std::move(chosen)){
            setName("Key spelling picker");
            for(int i=0;i<2;++i){auto& tab=tabs[size_t(i)];tab.tab=true;tab.zoom=zoom;tab.skin=skin;
                tab.setButtonText(i==0?"Flats":"Sharps");tab.setName(tab.getButtonText());
                tab.onClick=[this,i]{flats=i==0;refresh();if(onSpelling)onSpelling(flats);};addAndMakeVisible(tab);}
            for(int i=0;i<12;++i){auto& note=notes[size_t(i)];note.zoom=zoom;note.skin=skin;note.accidental=i==1||i==3||i==6||i==8||i==10;
                note.preview=[preview,i](bool over){if(preview)preview(over?i:-1);};
                note.onClick=[this,i]{pick(i+1);};addAndMakeVisible(note);}
            none.tab=true;none.clearTile=true;none.zoom=zoom;none.skin=skin;none.setButtonText("None");none.setName("Clear key");
            none.onClick=[this]{pick(clearId);};addAndMakeVisible(none);refresh();
            int w=0,h=0;getIdealSize(w,h);setSize(w,h);
        }
        void getIdealSize(int& w,int& h) override {w=juce::roundToInt(164.f*zoom);h=juce::roundToInt(184.f*zoom);}
        void resized() override {
            auto area=getLocalBounds().reduced(juce::roundToInt(6.f*zoom));
            auto header=area.removeFromTop(juce::roundToInt(29.f*zoom));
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
    std::function<void(bool)> onSpellingChanged;
    std::function<void(int)> onPreview;
    bool usesFlats() const noexcept{return flats;}
    void setFlats(bool value){
        if(flats==value)return;
        const int selected=getSelectedId();flats=value;
        for(int pc=0;pc<12;++pc)changeItemText(pc+1,noteName(pc,flats));
        setSelectedId(selected,juce::dontSendNotification);
        if(onSpellingChanged)onSpellingChanged(flats);
    }
    std::unique_ptr<Grid> makeGrid(std::function<void(int)> choice){
        const auto safe=juce::Component::SafePointer<RootKeyPicker>(this);
        const Skin skin{findColour(juce::PopupMenu::backgroundColourId),findColour(juce::ComboBox::outlineColourId),
                        findColour(juce::ComboBox::textColourId),juce::Colour(0xff39ff1a)};
        return std::make_unique<Grid>(flats,getSelectedId(),std::clamp(getHeight()/30.f,.85f,1.6f),skin,
            [safe](bool useFlats){if(safe!=nullptr)safe->setFlats(useFlats);},std::move(choice),[safe](int pc){if(safe&&safe->onPreview)safe->onPreview(pc);});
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
            [safe,choice](int result){if(safe!=nullptr){safe->popupOpen=false;safe->hidePopup();if(safe->onPreview)safe->onPreview(-1);
                if(result==1&&*choice>0)safe->setSelectedId(*choice,juce::sendNotificationSync);}});
    }
private:
    bool flats=false,popupOpen=false;
};
} // namespace humtune
