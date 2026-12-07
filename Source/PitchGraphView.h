#pragma once
#include <JuceHeader.h>
#include "GraphViewport.hpp"
#include "PitchEditTimeline.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <functional>

// Real detector history, absolute host-time edits, no audio recording/ARA.
class PitchGraphView final : public juce::Component {
public:
    using Record=skelly::PitchEditRecord;
    std::function<bool(Record)> onEdit;
    std::function<bool()> onUndo;
    std::function<bool(int64_t)> onErase;
    std::function<Record(int)> getEdit;
    PitchGraphView(){
        setOpaque(true);setTitle("Transport pitch graph");
        for(auto* button:{&holdButton,&liveButton,&undoButton}){
            addAndMakeVisible(*button);button->setWantsKeyboardFocus(false);
        }
        holdButton.setTooltip("Freeze captured notes. Shift-wheel pans time; wheel pans pitch.");
        liveButton.setTooltip("Resume capture and follow the host playhead.");
        undoButton.setTooltip("Undo latest saved pitch target.");
        holdButton.onClick=[this]{setHeld(!held);};
        liveButton.onClick=[this]{setHeld(false);follow=true;repaint();};
        undoButton.onClick=[this]{if(onUndo)onUndo();repaint();};
    }
    void resized() override {
        const float s=zoom();const int w=juce::jmax(40,juce::roundToInt(60*s));
        int x=getWidth()-3*w-18;
        for(auto* button:{&holdButton,&liveButton,&undoButton}){
            button->setBounds(x,juce::roundToInt(8*s),w,juce::jmax(19,juce::roundToInt(24*s)));x+=w+3;
        }
    }
    void setAccent(juce::Colour c){accent=c;for(auto* button:{&holdButton,&liveButton,&undoButton}){button->accent=c;button->repaint();}repaint();}
    void setHeld(bool value){held=value;follow=!value;viewEnd=clock;dragging=false;selected=-1;holdButton.setButtonText(held?"HELD":"HOLD");holdButton.setToggleState(held,juce::dontSendNotification);repaint();}
    bool isHeld() const noexcept{return held;}
    bool hasHostClock() const noexcept{return hostClock;}
    int segmentCount() const noexcept{return int(makeSegments().second);}
    void clear(){count=writeIndex=0;clock=viewEnd=0;lastHost=-1;hostClock=false;lowNote=48;anchored=false;selected=-1;dragging=false;repaint();}
    size_t voicedSamples() const noexcept{
        size_t n=0;for(size_t i=0;i<count;++i)if(sampleAt(i).pitch>=0)++n;return n;
    }
    void push(float hz,float target,float cents,float confidence,float ref,float level,float elapsed,
              int64_t hostMs=-1,bool playing=true){
        if(held)return;
        if(hostMs>=0){
            if(!playing||hostMs==lastHost)return;
            if(!hostClock||(lastHost>=0&&hostMs<lastHost)){clear();hostClock=true;}
            clock=double(hostMs)*.001;lastHost=hostMs;
        }else{
            if(hostClock)clear();
            clock+=std::clamp(double(elapsed),0.,.1);
        }
        viewEnd=clock;
        const auto midi=[ref](float f){return f>0&&ref>0&&std::isfinite(f)?69.f+12.f*std::log2(f/ref):-1.f;};
        const float note=midi(hz);
        const bool valid=level>.002f&&confidence>.35f&&note>=0&&note<=127;
        if(valid&&follow&&(!anchored||note<lowNote+2||note>lowNote+21)){
            lowNote=juce::jlimit(0,104,12*(int(note)/12)-12);
            if(note>lowNote+21)lowNote=juce::jlimit(0,104,int(note)-12);
            anchored=true;
        }
        samples[writeIndex]={clock,valid?note:-1.f,valid?midi(target):-1.f,valid&&std::isfinite(cents)?cents:0.f};
        writeIndex=(writeIndex+1)%samples.size();count=std::min(count+1,samples.size());repaint();
    }
    void mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& d)override{
        if(e.mods.isShiftDown()){
            if(!held)setHeld(true);
            const auto oldest=count?sampleAt(0).time:clock;
            viewEnd=std::clamp(viewEnd-double(d.deltaY)*windowSeconds()*1.5,std::min(clock,oldest+windowSeconds()),clock);
        }else{
            lowNote=juce::jlimit(0,104,int(std::round(skelly::graphWheelPan(float(lowNote+12),d.deltaY)))-12);
            anchored=true;follow=false;
        }
        repaint();
    }
    void mouseDown(const juce::MouseEvent& e)override{
        const auto plot=plotBounds();if(!plot.contains(e.position))return;
        if(!held)setHeld(true);
        selected=-1;dragging=false;
        const double at=timeAt(e.position.x,plot);
        if(e.mods.isPopupMenu()){
            if(hostClock&&at>=0&&onErase)onErase(int64_t(std::llround(at*1000.)));
            repaint();return;
        }
        const int note=noteAt(e.position.y,plot);
        // Prioritize visible saved targets over raw detector blocks.
        if(hostClock&&getEdit)for(int i=skelly::PitchEditTimeline::kCapacity-1;i>=0;--i){
            const auto saved=getEdit(i);
            if(saved.valid()&&at>=saved.startMs*.001&&at<saved.endMs*.001&&std::abs(saved.targetMidi-note)<=1){
                dragSegment={saved.startMs*.001,saved.endMs*.001-.020,saved.targetMidi,2};
                dragTarget=saved.targetMidi;dragStartY=e.position.y;dragging=true;repaint();return;
            }
        }
        const auto segs=makeSegments();
        for(size_t i=0;i<segs.second;++i){const auto& n=segs.first[i];
            if(at>=n.start-.015&&at<=n.end+.035&&std::abs(n.note-note)<=1){
                selected=int(i);dragSegment=n;dragTarget=n.note;dragStartY=e.position.y;dragging=hostClock;break;
            }
        }
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e)override{
        if(!dragging)return;
        const auto plot=plotBounds();
        // The native engine's original ±6-semitone safety guard remains.
        // Limit interactive edits to ±5, leaving margin for vocal modulation.
        const int shift=juce::jlimit(-5,5,juce::roundToInt((dragStartY-e.position.y)*24.f/plot.getHeight()));
        dragTarget=juce::jlimit(24,107,dragSegment.note+shift);repaint();
    }
    void mouseUp(const juce::MouseEvent&)override{
        if(!dragging)return;
        dragging=false;
        if(dragTarget!=dragSegment.note&&onEdit){
            const auto start=int64_t(std::llround(dragSegment.start*1000.));
            const auto end=int64_t(std::llround((dragSegment.end+.020)*1000.));
            onEdit({start,end,dragTarget});
        }
        repaint();
    }
    void paint(juce::Graphics& g)override{
        g.fillAll(juce::Colour(0xff070b09));
        const float s=zoom();auto b=getLocalBounds().toFloat().reduced(10*s);
        auto header=b.removeFromTop(32*s);
        g.setColour(accent);g.setFont(juce::Font(juce::FontOptions(16*s).withStyle("Bold")));
        g.drawText("GRAPH",header.removeFromLeft(77*s),juce::Justification::centredLeft);
        header.removeFromRight(3*juce::jmax(40,juce::roundToInt(60*s))+10);
        g.setColour(juce::Colour(0xffa7b6ac));g.setFont(juce::Font(juce::FontOptions(11*s)));
        g.drawFittedText(hostClock?"DAW TIME":"LIVE ANALYSIS",header.toNearestInt(),juce::Justification::centredLeft,1);
        auto footer=b.removeFromBottom(31*s);
        const auto segs=makeSegments();
        juce::String info=hostClock?"Drag note to retune  /  Right-click removes edit  /  Shift-wheel pans time":"Play in DAW to enable edits  /  Silver: input  /  Green: estimated output";
        if(dragging||(selected>=0&&size_t(selected)<segs.second)){const auto& n=dragging?dragSegment:segs.first[size_t(selected)];
            info=juce::MidiMessage::getMidiNoteName(dragging?dragTarget:n.note,true,true,4)+"  |  "+juce::String(juce::roundToInt((n.end-n.start)*1000))+" ms"+(hostClock?"  |  Drag to edit":"  |  Live analysis only");}
        g.setFont(juce::Font(juce::FontOptions(juce::jmax(8.f,11.f*s))));g.setColour(juce::Colour(0xffa7b6ac));g.drawFittedText(info,footer.toNearestInt(),juce::Justification::centredLeft,2,.83f);
        auto timeAxis=b.removeFromTop(18*s);auto lanes=b.removeFromLeft(39*s);const auto plot=b.reduced(1);
        timeAxis.removeFromLeft(39*s);g.setFont(juce::Font(juce::FontOptions(10*s)));
        for(int tick=0;tick<=4;++tick){
            const double age=windowSeconds()*tick/4.;const float px=timeAxis.getRight()-tick*timeAxis.getWidth()/4.f;
            auto label=juce::Rectangle<float>(px-30*s,timeAxis.getY(),60*s,timeAxis.getHeight());
            g.setColour(juce::Colour(0xff829187));
            g.drawText(hostClock?juce::String(juce::jmax(0.,viewEnd-age),1)+"s":tick==0?juce::String("NOW"):juce::String(-age,0)+"s",label.getIntersection(timeAxis),juce::Justification::centred);
        }
        if(plot.getWidth()<10||plot.getHeight()<10)return;
        const float row=plot.getHeight()/24.f;
        const auto y=[&](float m){return plot.getBottom()-(m-lowNote+.5f)*row;};
        const auto x=[&](double t){return plot.getRight()-float((viewEnd-t)/windowSeconds())*plot.getWidth();};
        for(int m=lowNote;m<lowNote+24;++m){
            const bool black=m%12==1||m%12==3||m%12==6||m%12==8||m%12==10;
            auto line=juce::Rectangle<float>(plot.getX(),y(float(m))-.5f*row,plot.getWidth(),row);
            g.setColour(juce::Colour(black?0xff0a100d:0xff131b16));g.fillRect(line);
            g.setColour(juce::Colour(0xff27332a));g.drawHorizontalLine(juce::roundToInt(line.getBottom()),plot.getX(),plot.getRight());
            g.setFont(juce::Font(juce::FontOptions(juce::jlimit(8.f,11.f,row*.77f))));g.setColour(juce::Colour(0xffa7b6ac));
            g.drawText(juce::MidiMessage::getMidiNoteName(m,true,true,4),juce::Rectangle<float>(lanes.getX(),line.getY(),lanes.getWidth()-3,line.getHeight()),juce::Justification::centredRight);
        }
        juce::Graphics::ScopedSaveState clip(g);g.reduceClipRegion(plot.toNearestInt());
        for(int t=0;t<=12;++t){g.setColour(juce::Colour(0xff26362b));g.drawVerticalLine(juce::roundToInt(plot.getRight()-t*plot.getWidth()/12.f),plot.getY(),plot.getBottom());}
        auto drawBlock=[&](double start,double end,int note,bool chosen,bool edited){
            if(end<viewEnd-windowSeconds()||start>viewEnd)return;
            const float l=x(start),rr=x(end);
            auto block=juce::Rectangle<float>(l,y(float(note))-.38f*row,std::max(2.f,rr-l),.76f*row);
            const auto colour=edited?accent:juce::Colour(0xffa3b5a9);
            g.setColour(colour.withAlpha(chosen?.48f:edited?.26f:.13f));g.fillRoundedRectangle(block,2.5f*s);
            g.setColour(colour.withAlpha(chosen?.92f:edited?.70f:.30f));g.drawRoundedRectangle(block,2.5f*s,.8f);
        };
        for(size_t i=0;i<segs.second;++i){const auto& n=segs.first[i];drawBlock(n.start,n.end+.020,n.note,int(i)==selected,false);}
        if(hostClock&&getEdit)for(int i=0;i<skelly::PitchEditTimeline::kCapacity;++i){const auto e=getEdit(i);if(e.valid())drawBlock(e.startMs*.001,e.endMs*.001,e.targetMidi,false,true);}
        if(dragging&&dragTarget!=dragSegment.note)drawBlock(dragSegment.start,dragSegment.end+.020,dragTarget,true,true);
        juce::Path raw,goal,estimated;bool last=false,lastTarget=false;double previous=-1;
        for(size_t n=0;n<count;++n){const auto& p=sampleAt(n);
            if(viewEnd-p.time>windowSeconds()||p.time>viewEnd)continue;
            if(previous>=0&&skelly::graphDiscontinuity(int64_t(previous*1000.),int64_t(p.time*1000.)))last=lastTarget=false;
            previous=p.time;if(p.pitch<0){last=lastTarget=false;continue;}
            const float px=x(p.time),py=y(p.pitch),ey=y(p.pitch+p.cents*.01f);
            if(!last){raw.startNewSubPath(px,py);estimated.startNewSubPath(px,ey);}else{raw.lineTo(px,py);estimated.lineTo(px,ey);}
            if(p.target>=0){if(!lastTarget)goal.startNewSubPath(px,y(p.target));else goal.lineTo(px,y(p.target));lastTarget=true;}else lastTarget=false;
            last=true;
        }
        g.setColour(accent.withAlpha(.23f));g.strokePath(goal,juce::PathStrokeType(2.5f*s));
        g.setColour(juce::Colour(0xffd9e2db));g.strokePath(raw,juce::PathStrokeType(1.25f*s));
        g.setColour(accent);g.strokePath(estimated,juce::PathStrokeType(1.1f*s));
        if(voicedSamples()==0){g.setColour(juce::Colour(0xffa7b6ac));g.drawText("Play a vocal to capture pitch",plot,juce::Justification::centred);}
    }
private:
    struct Sample{double time=0;float pitch=-1,target=-1,cents=0;};
    struct Segment{double start=0,end=0;int note=-1,frames=0;};
    const Sample& sampleAt(size_t i)const noexcept{return samples[(writeIndex+samples.size()-count+i)%samples.size()];}
    std::pair<std::array<Segment,1024>,size_t> makeSegments()const noexcept{
        std::array<Segment,1024> out{};size_t n=0;Segment current;
        auto finish=[&]{if(current.frames>=2&&n<out.size())out[n++]=current;current={};};
        for(size_t i=0;i<count;++i){const auto& p=sampleAt(i);if(p.pitch<0){finish();continue;}
            const int nearest=int(std::lround(p.pitch));
            // 65-cent hysteresis stops ordinary vibrato fragmenting a note.
            if(current.frames&&(std::abs(p.pitch-current.note)>.65f||skelly::graphDiscontinuity(int64_t(current.end*1000.),int64_t(p.time*1000.))))finish();
            if(!current.frames){current.start=p.time;current.note=nearest;}
            current.end=p.time;++current.frames;
        }
        finish();return {out,n};
    }
    float zoom()const noexcept{return juce::jlimit(.60f,1.6f,getWidth()/676.f);}
    double windowSeconds()const noexcept{return hostClock?3.:12.;}
    juce::Rectangle<float> plotBounds()const noexcept{
        const float s=zoom();auto b=getLocalBounds().toFloat().reduced(10*s);b.removeFromTop(32*s);b.removeFromBottom(31*s);b.removeFromTop(18*s);b.removeFromLeft(39*s);return b.reduced(1);
    }
    double timeAt(float px,juce::Rectangle<float> plot)const noexcept{
        if(hostClock)return skelly::graphViewportTimeMs(px,int64_t(std::llround(viewEnd*1000.)),plot.getX(),plot.getRight())*.001;
        return viewEnd-(plot.getRight()-px)*windowSeconds()/plot.getWidth();
    }
    int noteAt(float py,juce::Rectangle<float> plot)const noexcept{return lowNote+int((plot.getBottom()-py)/plot.getHeight()*24.f);}
    std::array<Sample,2048> samples{};size_t writeIndex=0,count=0;
    double clock=0,viewEnd=0;int64_t lastHost=-1;
    int lowNote=48,selected=-1,dragTarget=-1;float dragStartY=0;
    bool anchored=false,held=false,follow=true,hostClock=false,dragging=false;
    Segment dragSegment;
    struct GraphButton : juce::TextButton {
        using juce::TextButton::TextButton;
        juce::Colour accent{0xff39ff1a};
        void paintButton(juce::Graphics& g,bool over,bool down) override {
            const auto b=getLocalBounds().toFloat().reduced(.5f);
            juce::ColourGradient fill(juce::Colour(0xff303a32),0,b.getY(),juce::Colour(0xff111813),0,b.getBottom(),false);
            g.setGradientFill(fill);g.fillRoundedRectangle(b,3.f);
            if(down){g.setColour(juce::Colours::black.withAlpha(.3f));g.fillRoundedRectangle(b,3.f);}
            const bool active=getToggleState();g.setColour(active||over?accent.withAlpha(.8f):juce::Colour(0xff4e5d51));g.drawRoundedRectangle(b,3.f,.8f);
            g.setColour(active?accent:juce::Colour(0xffdce6dd));g.setFont(juce::Font(juce::FontOptions(juce::jmax(8.f,juce::jmin(12.f,getHeight()*.56f))).withStyle("Bold")));
            g.drawFittedText(getButtonText(),getLocalBounds().reduced(2),juce::Justification::centred,1);
        }
    };
    GraphButton holdButton{"HOLD"},liveButton{"LIVE"},undoButton{"UNDO"};
    juce::Colour accent{0xff39ff1a};
};
