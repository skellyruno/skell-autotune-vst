#pragma once
#include <JuceHeader.h>
#include "GraphViewport.hpp"
#include "PitchEditTimeline.hpp"
#include "GraphSegmentation.h"
#include "GraphPaintCache.h"
#include "GraphCapture.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <functional>

// Real detector history, absolute host-time edits, no audio recording/ARA.
class PitchGraphView final : public juce::Component {
public:
    using Record=skelly::PitchEditRecord;
    std::function<bool(Record)> onEdit;
    std::function<bool()> onUndo,onRedo;
    std::function<void()> onClearCapture;
    std::function<bool(int64_t)> onSplit,onJoin;
    std::function<bool(int64_t)> onErase;
    std::function<Record(int)> getEdit;
    PitchGraphView(){
        setOpaque(true);setTitle("Transport pitch graph");
        for(auto* button:{&holdButton,&liveButton,&undoButton,&redoButton}){
            addAndMakeVisible(*button);button->setWantsKeyboardFocus(false);
        }
        holdButton.setTooltip("Freeze the view (background pitch capture continues). Shift-wheel pans time; wheel pans pitch.");
        liveButton.setTooltip("Resume capture and follow the host playhead.");
        undoButton.setTooltip("Undo latest edit, erase, split or join.");
        redoButton.setTooltip("Redo the last undone edit.");
        holdButton.onClick=[this]{setHeld(!held);};
        liveButton.onClick=[this]{setHeld(false);follow=true;repaint();};
        undoButton.onClick=[this]{showResult(onUndo&&onUndo(),"Edit undone","Nothing to undo");};
        redoButton.onClick=[this]{showResult(onRedo&&onRedo(),"Edit restored","Nothing to redo");};
    }
    void resized() override {
        const float s=zoom();const int w=juce::jmax(35,juce::roundToInt(54*s));
        int x=getWidth()-4*w-18;
        for(auto* button:{&holdButton,&liveButton,&undoButton,&redoButton}){
            button->setBounds(x,juce::roundToInt(8*s),w,juce::jmax(19,juce::roundToInt(24*s)));x+=w+3;
        }
    }
    void syncCapture(const humtune::graph::Capture& source,int64_t hostMs,bool playing) {
        if(hostMs>=0){
            clock=hostMs*.001;hostClock=true;
            if(held){if(hostMs!=lastHost)repaint();lastHost=hostMs;return;}
            if(follow)viewEnd=clock;
            if(source.read(captured,captureRevision)){
                paintCache.invalidate();count=0;writeIndex=0;
                for(const auto& f:captured){samples[writeIndex]={f.ms*.001,f.pitch,f.target,f.cents};writeIndex=(writeIndex+1)%samples.size();++count;}
                if(follow){for(size_t n=count;n>0;--n){const auto& p=sampleAt(n-1);if(p.time<=clock&&p.pitch>=0){
                    if(!anchored||p.pitch<lowNote+2||p.pitch>lowNote+21){lowNote=juce::jlimit(0,104,int(p.pitch)-12);anchored=true;}break;}}}
                selected=-1;
            }
            if(playing||hostMs!=lastHost)repaint();
            lastHost=hostMs;
        }
    }
    void setMaterial(juce::Colour b,juce::Colour e){background=b;edge=e;repaint();}
    void setAccent(juce::Colour c){accent=c;for(auto* button:{&holdButton,&liveButton,&undoButton,&redoButton}){button->accent=c;button->repaint();}repaint();}
    void setHeld(bool value){held=value;follow=!value;if(!value)viewEnd=clock;dragging=false;selected=-1;status.clear();holdButton.setButtonText(held?"HELD":"HOLD");holdButton.setToggleState(held,juce::dontSendNotification);repaint();}
    bool isHeld() const noexcept{return held;}
    bool hasHostClock() const noexcept{return hostClock;}
    int segmentCount() const noexcept{return int(makeSegments().second);}
    void clear(){paintCache.invalidate();captureRevision=~uint64_t{0};count=writeIndex=0;clock=viewEnd=0;timeWindow=0;status.clear();lastHost=-1;hostClock=false;lowNote=48;anchored=false;selected=-1;dragging=false;repaint();}
    size_t voicedSamples() const noexcept{
        return paintCache.voicedSamples(count,[this](size_t i){return sampleAt(i);});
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
            clock+=std::clamp(std::isfinite(elapsed)?double(elapsed):0.,0.,.1);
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
        writeIndex=(writeIndex+1)%samples.size();count=std::min(count+1,samples.size());paintCache.invalidate();repaint();
    }
    void mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& d)override{
        if(e.mods.isCtrlDown()||e.mods.isCommandDown()){
            if(!held)setHeld(true);
            const double anchor=timeAt(e.position.x,plotBounds());
            const double fraction=juce::jlimit(0.,1.,double(plotBounds().getRight()-e.position.x)/std::max(1.f,plotBounds().getWidth()));
            timeWindow=std::clamp(windowSeconds()*std::exp(-double(d.deltaY)*1.2),1.,30.);
            const auto oldest=count?sampleAt(0).time:clock;
            const auto newest=count?std::max(clock,sampleAt(count-1).time):clock;
            viewEnd=std::clamp(anchor+fraction*timeWindow,std::min(newest,oldest+timeWindow),newest);
        }else if(e.mods.isShiftDown()){
            if(!held)setHeld(true);
            const auto oldest=count?sampleAt(0).time:clock;
            const auto newest=count?std::max(clock,sampleAt(count-1).time):clock;
            viewEnd=std::clamp(viewEnd-double(d.deltaY)*windowSeconds()*1.5,std::min(newest,oldest+windowSeconds()),newest);
        }else{
            lowNote=juce::jlimit(0,104,int(std::round(skelly::graphWheelPan(float(lowNote+12),d.deltaY)))-12);
            anchored=true;follow=false;
        }
        repaint();
    }
    void mouseDown(const juce::MouseEvent& e)override{
        const auto plot=plotBounds();if(!plot.contains(e.position))return;
        if(!held)setHeld(true);
        selected=-1;dragging=false;status.clear();
        const double at=timeAt(e.position.x,plot);
        if(e.mods.isPopupMenu()){
            if(!hostClock||at<0)return;
            const auto stamp=int64_t(std::llround(at*1000.));
            bool saved=false;
            if(getEdit)for(int i=0;i<skelly::PitchEditTimeline::kCapacity;++i){const auto r=getEdit(i);if(r.valid()&&stamp>=r.startMs&&stamp<r.endMs&&std::abs(r.targetMidi-noteAt(e.position.y,plot))<=1)saved=true;}
            if(!saved){
                juce::PopupMenu menu;menu.addItem(4,"Clear captured pitch history",bool(onClearCapture));
                auto safe=juce::Component::SafePointer<PitchGraphView>(this);
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),[safe](int action){
                    if(safe&&action==4&&safe->onClearCapture){safe->onClearCapture();safe->clear();safe->showResult(true,"Capture cleared; saved edits retained","");}});
                return;
            }
            juce::PopupMenu menu;menu.addItem(1,"Split here");menu.addItem(2,"Join with next (same pitch)");menu.addSeparator();menu.addItem(3,"Erase edit");
            auto safe=juce::Component::SafePointer<PitchGraphView>(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea({e.getScreenX(),e.getScreenY(),1,1}),[safe,stamp](int action){
                if(!safe)return;
                if(action==1)safe->showResult(safe->onSplit&&safe->onSplit(stamp),"Split saved edit","Cannot split: minimum 30 ms per part or edit limit reached");
                if(action==2)safe->showResult(safe->onJoin&&safe->onJoin(stamp),"Joined adjacent edits","Join requires adjacent edits at the same pitch");
                if(action==3)safe->showResult(safe->onErase&&safe->onErase(stamp),"Edit erased","No edit to erase");
            });return;
        }
        const int note=noteAt(e.position.y,plot);
        // Prioritize visible saved targets over raw detector blocks.
        if(hostClock&&getEdit)for(int i=skelly::PitchEditTimeline::kCapacity-1;i>=0;--i){
            const auto saved=getEdit(i);
            if(saved.valid()&&at>=saved.startMs*.001&&at<saved.endMs*.001&&std::abs(saved.targetMidi-note)<=1){
                dragSegment={saved.startMs*.001,saved.endMs*.001,saved.targetMidi,2};
                dragTarget=saved.targetMidi;dragStartY=e.position.y;dragging=true;repaint();return;
            }
        }
        const auto& segs=makeSegments();
        for(size_t i=humtune::graph::firstIntersecting(segs,at-.015);i<segs.second;++i){const auto& n=segs.first[i];
            if(n.start>at+.015)break;
            if(at>=n.start-.015&&at<=n.end+.015&&std::abs(n.note-note)<=1){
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
            const auto end=int64_t(std::llround(dragSegment.end*1000.));
            showResult(onEdit({start,end,dragTarget}),"Pitch edit saved","Edit rejected: range or 48-edit capacity");
        }
        repaint();
    }
    void paint(juce::Graphics& g)override{
        g.fillAll(background);
        const float s=zoom();auto b=getLocalBounds().toFloat().reduced(10*s);
        auto header=b.removeFromTop(32*s);
        g.setColour(accent);g.setFont(juce::Font(juce::FontOptions(16*s).withStyle("Bold")));
        g.drawText("GRAPH",header.removeFromLeft(77*s),juce::Justification::centredLeft);
        header.removeFromRight(4*juce::jmax(35,juce::roundToInt(54*s))+13);
        g.setColour(juce::Colour(0xffa7b6ac));g.setFont(juce::Font(juce::FontOptions(juce::jmax(9.f,11*s))));
        g.drawFittedText(hostClock?"DAW TIME":"LIVE ANALYSIS",header.toNearestInt(),juce::Justification::centredLeft,1);
        auto footer=b.removeFromBottom(31*s);
        const auto& segs=makeSegments();
        juce::String info=hostClock?"Drag note to retune  /  Right-click edit tools  /  Ctrl-wheel zoom":"Play in DAW to enable edits  /  Silver: input  /  Green: estimated output";
        if(dragging||(selected>=0&&size_t(selected)<segs.second)){const auto& n=dragging?dragSegment:segs.first[size_t(selected)];
            info=juce::MidiMessage::getMidiNoteName(dragging?dragTarget:n.note,true,true,4)+"  |  "+juce::String(juce::roundToInt((n.end-n.start)*1000))+" ms"+(hostClock?"  |  Drag to edit":"  |  Live analysis only");}
        if(getWidth()<480&&status.isEmpty()&&!dragging&&selected<0)
            info=hostClock?"Drag: pitch  |  Right-click: edit  |  Ctrl-wheel: zoom":"Play a vocal in the DAW to capture notes";
        if(status.isNotEmpty())info=status;
        g.setFont(juce::Font(juce::FontOptions(juce::jmax(9.5f,11.f*s))));g.setColour(juce::Colour(0xffa7b6ac));g.drawFittedText(info,footer.toNearestInt(),juce::Justification::centredLeft,2,.83f);
        auto timeAxis=b.removeFromTop(18*s);auto lanes=b.removeFromLeft(39*s);const auto plot=b.reduced(1);
        timeAxis.removeFromLeft(39*s);g.setFont(juce::Font(juce::FontOptions(juce::jmax(9.f,10*s))));
        for(int tick=0;tick<=4;++tick){
            const double age=windowSeconds()*tick/4.;const float px=timeAxis.getRight()-tick*timeAxis.getWidth()/4.f;
            const float labelWidth=juce::jmax(48.f,60*s);
            auto label=juce::Rectangle<float>(juce::jlimit(timeAxis.getX(),timeAxis.getRight()-labelWidth,px-labelWidth*.5f),timeAxis.getY(),labelWidth,timeAxis.getHeight());
            g.setColour(juce::Colour(0xff829187));
            g.drawText(hostClock?juce::String(juce::jmax(0.,viewEnd-age),1)+"s":tick==0?juce::String("NOW"):juce::String(-age,0)+"s",label.getIntersection(timeAxis),tick==0?juce::Justification::centredRight:tick==4?juce::Justification::centredLeft:juce::Justification::centred);
        }
        if(plot.getWidth()<10||plot.getHeight()<10)return;
        const float row=plot.getHeight()/24.f;
        const auto y=[&](float m){return plot.getBottom()-(m-lowNote+.5f)*row;};
        const auto x=[&](double t){return plot.getRight()-float((viewEnd-t)/windowSeconds())*plot.getWidth();};
        for(int m=lowNote;m<lowNote+24;++m){
            const bool black=m%12==1||m%12==3||m%12==6||m%12==8||m%12==10;
            auto line=juce::Rectangle<float>(plot.getX(),y(float(m))-.5f*row,plot.getWidth(),row);
            g.setColour(juce::Colour(black?0xff0a100d:0xff131b16).interpolatedWith(background,.45f));g.fillRect(line);
            g.setColour(juce::Colour(0xff27332a).interpolatedWith(edge,.35f));g.drawHorizontalLine(juce::roundToInt(line.getBottom()),plot.getX(),plot.getRight());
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
            g.setColour(colour.withAlpha(chosen?.48f:edited?.32f:.20f));g.fillRoundedRectangle(block,2.5f*s);
            g.setColour(colour.withAlpha(chosen?.92f:edited?.80f:.48f));g.drawRoundedRectangle(block,2.5f*s,.8f);
        };
        for(size_t i=humtune::graph::firstIntersecting(segs,viewEnd-windowSeconds());i<segs.second;++i){const auto& n=segs.first[i];if(n.start>viewEnd)break;drawBlock(n.start,n.end,n.note,int(i)==selected,false);}
        if(hostClock&&getEdit)for(int i=0;i<skelly::PitchEditTimeline::kCapacity;++i){const auto e=getEdit(i);if(e.valid())drawBlock(e.startMs*.001,e.endMs*.001,e.targetMidi,false,true);}
        if(dragging&&dragTarget!=dragSegment.note)drawBlock(dragSegment.start,dragSegment.end,dragTarget,true,true);
        juce::Path raw,goal,estimated;bool last=false,lastTarget=false;double previous=-1;
        const size_t first=humtune::graph::firstVisible(count,[this](size_t i){return sampleAt(i);},viewEnd,windowSeconds());
        for(size_t n=first;n<count;++n){const auto& p=sampleAt(n);
            if(p.time>viewEnd)break;
            if(viewEnd-p.time>windowSeconds())continue;
            if(previous>=0&&skelly::graphDiscontinuity(int64_t(previous*1000.),int64_t(p.time*1000.)))last=lastTarget=false;
            previous=p.time;if(p.pitch<0){last=lastTarget=false;continue;}
            const float px=x(p.time),py=y(p.pitch),ey=y(p.pitch+p.cents*.01f);
            if(!last)raw.startNewSubPath(px,py);else raw.lineTo(px,py);
            if(p.target>=0){if(!lastTarget){goal.startNewSubPath(px,y(p.target));estimated.startNewSubPath(px,ey);}else{goal.lineTo(px,y(p.target));estimated.lineTo(px,ey);}lastTarget=true;}else lastTarget=false;
            last=true;
        }
        g.setColour(accent.withAlpha(.23f));g.strokePath(goal,juce::PathStrokeType(2.5f*s));
        g.setColour(juce::Colour(0xffd9e2db));g.strokePath(raw,juce::PathStrokeType(1.25f*s));
        g.setColour(accent);g.strokePath(estimated,juce::PathStrokeType(1.1f*s));
        if(hostClock&&clock>=viewEnd-windowSeconds()&&clock<=viewEnd){g.setColour(accent.withAlpha(.45f));g.drawVerticalLine(juce::roundToInt(x(clock)),plot.getY(),plot.getBottom());}
        if(voicedSamples()==0){g.setColour(juce::Colour(0xffa7b6ac));g.drawText("Play a vocal to capture pitch",plot,juce::Justification::centred);}
    }
private:
    struct Sample{double time=0;float pitch=-1,target=-1,cents=0;};
    using Segment=humtune::graph::Segment;
    const Sample& sampleAt(size_t i)const noexcept{return samples[(writeIndex+samples.size()-count+i)%samples.size()];}
    const humtune::graph::PaintCache<humtune::graph::Capture::capacity/2>::Segments& makeSegments()const noexcept{
        return paintCache.segments(count,[this](size_t i){return sampleAt(i);});
    }
    void showResult(bool ok,const juce::String& success,const juce::String& failure){status=ok?success:failure;repaint();}
    float zoom()const noexcept{return juce::jlimit(.60f,1.6f,getWidth()/676.f);}
    double windowSeconds()const noexcept{return timeWindow>0?timeWindow:hostClock?3.:12.;}
    juce::Rectangle<float> plotBounds()const noexcept{
        const float s=zoom();auto b=getLocalBounds().toFloat().reduced(10*s);b.removeFromTop(32*s);b.removeFromBottom(31*s);b.removeFromTop(18*s);b.removeFromLeft(39*s);return b.reduced(1);
    }
    double timeAt(float px,juce::Rectangle<float> plot)const noexcept{
        return std::max(0.,viewEnd-(plot.getRight()-px)*windowSeconds()/std::max(1.f,plot.getWidth()));
    }
    int noteAt(float py,juce::Rectangle<float> plot)const noexcept{return lowNote+int((plot.getBottom()-py)/plot.getHeight()*24.f);}
    std::array<Sample,humtune::graph::Capture::capacity> samples{};
    humtune::graph::PaintCache<humtune::graph::Capture::capacity/2> paintCache;
    std::vector<humtune::graph::Capture::Frame> captured;
    uint64_t captureRevision=~uint64_t{0};size_t writeIndex=0,count=0;
    double clock=0,viewEnd=0,timeWindow=0;int64_t lastHost=-1;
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
    juce::String status;
    GraphButton holdButton{"HOLD"},liveButton{"LIVE"},undoButton{"UNDO"},redoButton{"REDO"};
    juce::Colour accent{0xff39ff1a},background{0xff070b09},edge{0xff303a33};
};
