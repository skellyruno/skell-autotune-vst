#pragma once
#include <JuceHeader.h>
#include "GraphViewport.hpp"
#include "GraphEditStore.h"
#include "GraphSegmentation.h"
#include "GraphPaintCache.h"
#include "GraphInteraction.h"
#include "GraphCapture.h"
#include "GraphNoteInspector.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <functional>

// Real detector history, absolute host-time edits, no audio recording/ARA.
class PitchGraphView final : public juce::Component {
public:
    using Record=humtune::GraphEditStore::Record;
    std::function<bool(Record)> onEdit;
    using Store=humtune::GraphEditStore;
    std::function<bool(const Store::Snapshot&,const Store::Snapshot&)> onGroup;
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
        addAndMakeVisible(toolsButton);toolsButton.setWantsKeyboardFocus(false);
        toolsButton.setTooltip("Edit selected note or group; open graph tools when no note is selected.");
        toolsButton.onClick=[this]{openInspectorTools();};
        holdButton.setTooltip("Freeze the view (background pitch capture continues). Shift-wheel pans time; wheel pans pitch.");
        liveButton.setTooltip("Resume capture and follow the host playhead.");
        undoButton.setTooltip("Undo latest edit, erase, split or join.");
        redoButton.setTooltip("Redo the last undone edit.");
        holdButton.onClick=[this]{setHeld(!held);};
        liveButton.onClick=[this]{setHeld(false);repaint();};
        undoButton.onClick=[this]{++menuEpoch;clearGroup();selected=-1;selectedSaved=false;showResult(onUndo&&onUndo(),"Edit undone","Nothing to undo");};
        redoButton.onClick=[this]{++menuEpoch;clearGroup();selected=-1;selectedSaved=false;showResult(onRedo&&onRedo(),"Edit restored","Nothing to redo");};
    }
    void resized() override {
        const float s=zoom();const int w=juce::jmax(35,juce::roundToInt(54*s));
        int x=getWidth()-4*w-18;
        for(auto* button:{&holdButton,&liveButton,&undoButton,&redoButton}){
            button->setBounds(x,juce::roundToInt(8*s),w,juce::jmax(19,juce::roundToInt(24*s)));x+=w+3;
        }
        toolsButton.setBounds(inspectorToolsBounds().toNearestInt());
    }
    void syncCapture(const humtune::graph::Capture& source,int64_t hostMs,bool /*playing*/) {
        if(hostMs>=0){
            const bool hadClock=hostClock;const int oldCursor=playheadPixel(),oldOverview=overviewCursorPixel();
            clock=hostMs*.001;hostClock=true;
            if(held){if(!hadClock||oldCursor!=playheadPixel()||oldOverview!=overviewCursorPixel())repaint();lastHost=hostMs;return;}
            if(axes.time)viewEnd=clock;
            const bool changed=source.read(captured,captureRevision);
            if(changed){
                invalidateHistory();count=0;writeIndex=0;
                for(const auto& f:captured){samples[writeIndex]={f.ms*.001,f.pitch,f.target,f.cents,f.level};writeIndex=(writeIndex+1)%samples.size();++count;}
                if(axes.pitch){for(size_t n=count;n>0;--n){const auto& p=sampleAt(n-1);if(p.time<=clock&&p.pitch>=0){
                    if(!anchored||p.pitch<lowNote+2||p.pitch>lowNote+pitchRows-3){lowNote=juce::jlimit(0,128-pitchRows,int(p.pitch)-pitchRows/2);anchored=true;}break;}}}
                selected=-1;selectedSaved=false;
            }
            if(changed||hostMs!=lastHost)repaint();
            lastHost=hostMs;
        }
    }
    void setMaterial(juce::Colour b,juce::Colour e){
        background=b;edge=e;gridCache={};
        for(auto* button:{&holdButton,&liveButton,&undoButton,&redoButton,&toolsButton}){
            button->panel=background.interpolatedWith(edge,.32f);button->edge=edge;button->text=labelColour();button->repaint();
        }
        repaint();
    }
    unsigned gridRasterBuilds() const noexcept{return gridBuildCount;}
    unsigned tracePathBuilds() const noexcept{return traceBuildCount;}
    bool usesFlats() const noexcept{return flatLabels;}
    void setFlats(bool value){if(flatLabels!=value){flatLabels=value;gridCache={};repaint();}}
    void setAccent(juce::Colour c){accent=c;for(auto* button:{&holdButton,&liveButton,&undoButton,&redoButton,&toolsButton}){button->accent=c;button->repaint();}repaint();}
    void setHeld(bool value){++menuEpoch;clearGroup();held=value;curveDrawing=false;overviewDragging=false;if(value)axes.hold();else{axes.live();anchored=false;viewEnd=clock;}dragging=false;selected=-1;selectedSaved=false;status.clear();holdButton.setButtonText(held?"HELD":"HOLD");holdButton.setToggleState(held,juce::dontSendNotification);repaint();}
    bool isHeld() const noexcept{return held;}
    void setBypassed(bool value){if(bypassed!=value){bypassed=value;setAlpha(value?.86f:1.f);repaint();}}
    bool isBypassed() const noexcept{return bypassed;}
    bool hasHostClock() const noexcept{return hostClock;}
    int segmentCount() const noexcept{return int(makeSegments().second);}
    void clear(){++menuEpoch;curveDrawing=false;overviewDragging=false;clearGroup();invalidateHistory();captureRevision=~uint64_t{0};count=writeIndex=0;clock=viewEnd=0;timeWindow=0;status.clear();lastHost=-1;hostClock=false;lowNote=48;pitchRows=24;gridCache={};anchored=false;axes.live();if(held)axes.hold();selected=-1;selectedSaved=false;dragging=false;repaint();}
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
        if(axes.time)viewEnd=clock;
        const auto midi=[ref](float f){return f>0&&ref>0&&std::isfinite(f)?69.f+12.f*std::log2(f/ref):-1.f;};
        const float note=midi(hz);
        const bool valid=level>.002f&&confidence>.35f&&note>=0&&note<=127;
        if(valid&&axes.pitch&&(!anchored||note<lowNote+2||note>lowNote+pitchRows-3)){
            lowNote=juce::jlimit(0,128-pitchRows,12*(int(note)/12)-pitchRows/2);
            if(note>lowNote+pitchRows-3||note<lowNote+2)lowNote=juce::jlimit(0,128-pitchRows,int(note)-pitchRows/2);
            anchored=true;
        }
        samples[writeIndex]={clock,valid?note:-1.f,valid?midi(target):-1.f,valid&&std::isfinite(cents)?cents:0.f,humtune::graph::capturePeak(level)};
        writeIndex=(writeIndex+1)%samples.size();count=std::min(count+1,samples.size());invalidateHistory();repaint();
    }
    int visiblePitchRows() const noexcept{return pitchRows;}
    int lowestVisiblePitch() const noexcept{return lowNote;}
    bool zoomPitchTo(int rows,double fraction){
        if(dragging||curveDrawing||overviewDragging||!std::isfinite(fraction))return false;
        const auto range=humtune::graph::zoomPitch({lowNote,pitchRows},rows,fraction);
        if(range.rows==pitchRows&&range.low==lowNote)return false;
        lowNote=range.low;pitchRows=range.rows;axes.panPitch();anchored=true;
        gridCache={};traceValid=false;repaint();return true;
    }
    void mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& d)override{
        if(dragging||curveDrawing||overviewDragging||!std::isfinite(d.deltaY)||d.deltaY==0.f)return;
        if(e.mods.isAltDown()){
            const auto plot=plotBounds();if(plot.getHeight()<1||!std::isfinite(d.deltaY))return;
            const double f=double(plot.getBottom()-e.position.y)/plot.getHeight();
            const int rows=juce::roundToInt(std::clamp(pitchRows*std::exp(-double(d.deltaY)*1.5),6.,48.));
            zoomPitchTo(rows,f);return;
        }
        if(e.mods.isCtrlDown()||e.mods.isCommandDown()){
            if(!held)setHeld(true);
            const double anchor=timeAt(e.position.x,plotBounds());
            const double fraction=juce::jlimit(0.,1.,double(plotBounds().getRight()-e.position.x)/std::max(1.f,plotBounds().getWidth()));
            timeWindow=std::clamp(windowSeconds()*std::exp(-double(d.deltaY)*1.2),.5,humtune::graph::Capture::maxViewSeconds);
            const auto oldest=count?sampleAt(0).time:clock;
            const auto newest=count?std::max(clock,sampleAt(count-1).time):clock;
            viewEnd=humtune::graph::boundedEnd(anchor+fraction*timeWindow,oldest,newest,timeWindow);
        }else if(e.mods.isShiftDown()){
            if(!held)setHeld(true);
            const auto oldest=count?sampleAt(0).time:clock;
            const auto newest=count?std::max(clock,sampleAt(count-1).time):clock;
            viewEnd=humtune::graph::boundedEnd(viewEnd-double(d.deltaY)*windowSeconds()*1.5,oldest,newest,windowSeconds());
        }else{
            lowNote=juce::jlimit(0,128-pitchRows,int(std::round(skelly::graphWheelPan(float(lowNote+pitchRows/2),d.deltaY)))-pitchRows/2);
            anchored=true;axes.panPitch();
        }
        repaint();
    }
    int selectedGroupCount() const noexcept{return group.count;}
    void toggleSavedSelection(double at,int pitch){
        if(!held||!hostClock||!getEdit||!std::isfinite(at)||at<0.||at>2147483.647)return;
        const int slot=humtune::graph::savedHit(Store::capacity,getEdit,int64_t(std::floor(at*1000.)),pitch);
        if(slot>=0)toggleGroup(getEdit(slot),false);
        else {
            const auto& segs=makeSegments();const int index=humtune::graph::noteHit(segs,at,pitch);
            if(index>=0){const auto& n=segs.first[size_t(index)];const auto r=recordFor(n);
                if(rawAvailable(r))toggleGroup(r,true);
                else showResult(false,"","Detected note overlaps a saved edit or is out of range");}
        }
        repaint();
    }
    // Production group commit also exercised by native component QA.
    bool applySelection(const Store::Snapshot& next){
        auto expected=group;
        for(int i=0;i<expected.count;++i)if(groupRaw[size_t(i)])expected.records[size_t(i)].targetMidi=-1;
        if(!held||!hostClock||!onGroup||!onGroup(expected,next))return false;
        group=next;groupRaw.fill(false);++groupRevision;status.clear();return true;
    }
    bool pinSelection(){return applySelection(group);}
    // Reset only saved corrections. Captured notes and unselected edits
    // remain intact, and the whole reset is one undoable transaction.
    bool resetSelectionCorrections(){
        if(!held||!hostClock||!onGroup||dragging||curveDrawing||overviewDragging)return false;
        Store::Snapshot expected;
        for(int i=0;i<group.count;++i)if(!groupRaw[size_t(i)])
            expected.records[size_t(expected.count++)]=group.records[size_t(i)];
        if(expected.count==0||!onGroup(expected,{}))return false;
        clearGroup();selected=-1;selectedSaved=false;status.clear();repaint();return true;
    }
    // Select only the visible pitch/time range. Saved edits take precedence;
    // never silently truncate a dense selection or include a hidden overlap.
    bool selectVisibleNotes(){
        if(!held||!hostClock||!getEdit)return false;
        Store::Snapshot next;std::array<bool,Store::capacity> rawFlags{};
        const auto visible=[this](Record r){return r.endMs*.001>viewEnd-windowSeconds()&&r.startMs*.001<viewEnd&&r.targetMidi+r.cents*.01f>=lowNote&&r.targetMidi+r.cents*.01f<lowNote+pitchRows;};
        const auto append=[&](Record r,bool raw){
            if(!visible(r))return true;
            for(int i=0;i<next.count;++i){const auto old=next.records[size_t(i)];if(old.startMs<r.endMs&&old.endMs>r.startMs)return false;}
            if(next.count>=Store::capacity)return false;
            rawFlags[size_t(next.count)]=raw;next.records[size_t(next.count++)]=r;return true;
        };
        for(int i=0;i<Store::capacity;++i){const auto r=getEdit(i);if(Store::acceptable(r)&&!append(r,false)){showResult(false,"","Selection exceeds 192 notes or contains overlaps");return false;}}
        const auto& segs=makeSegments();
        for(size_t i=humtune::graph::firstIntersecting(segs,viewEnd-windowSeconds());i<segs.second;++i){
            const auto& n=segs.first[i];if(n.start>=viewEnd)break;
            const auto r=recordFor(n);if(visible(r)&&rawAvailable(r)&&!append(r,true)){showResult(false,"","Selection exceeds 192 notes or contains overlaps");return false;}
        }
        if(next.count==0){showResult(false,"","No editable notes visible");return false;}
        group=next;groupRaw=rawFlags;++groupRevision;selected=-1;selectedSaved=false;dragging=false;status.clear();repaint();return true;
    }
    bool navigateOverview(double position){
        const auto range=historyRange();if(!hostClock||!range.valid()||!std::isfinite(position))return false;
        if(!held)setHeld(true);
        viewEnd=range.centeredEnd(position,windowSeconds());repaint();return true;
    }
    double overviewPosition() const noexcept{return historyRange().fraction(viewEnd-windowSeconds()*.5);}
    unsigned overviewBuilds() const noexcept{return overviewBuildCount;}
    bool beginCurve(Record r,bool raw){
        if(!held||!hostClock||!onGroup||!Store::acceptable(r)||(raw&&!rawAvailable(r)))return false;
        if(r.endMs-r.startMs<30)return false;
        curveOriginal=r;curvePreview=r;curveRaw=raw;curveLast=-1;clearGroup();
        auto& c=curvePreview.contour.curve;c.start=r.startMs;c.end=r.endMs;c.points=c.capacity;
        for(int i=0;i<c.points;++i)c.cents[size_t(i)]=int(std::lround(r.contour.curve.at(c.start+(c.end-c.start)*double(i)/(c.points-1))));
        curveDrawing=true;status="Draw target curve within note  |  Release to save";repaint();return true;
    }
    void drawCurvePoint(double timeMs,double midi){
        if(!curveDrawing||!std::isfinite(timeMs)||!std::isfinite(midi))return;
        auto& c=curvePreview.contour.curve;
        const int knot=int(std::lround(std::clamp((timeMs-c.start)/double(c.end-c.start),0.,1.)*(c.points-1)));
        const int value=int(std::lround(std::clamp((midi-curvePreview.targetMidi)*100.-curvePreview.cents,-200.,200.)));
        if(curveLast>=0&&knot!=curveLast){const int start=c.cents[size_t(curveLast)],step=knot>curveLast?1:-1;
            for(int i=curveLast+step;i!=knot;i+=step)c.cents[size_t(i)]=int(std::lround(start+(value-start)*double(i-curveLast)/(knot-curveLast)));}
        c.cents[size_t(knot)]=value;curveLast=knot;repaint();
    }
    bool finishCurve(){
        if(!curveDrawing)return false;
        curveDrawing=false;Store::Snapshot before,after;before.count=after.count=1;
        before.records[0]=curveOriginal;if(curveRaw)before.records[0].targetMidi=-1;after.records[0]=curvePreview;
        const bool ok=held&&hostClock&&onGroup&&onGroup(before,after);
        if(ok){dragCorrection=curvePreview;dragSegment={curvePreview.startMs*.001,curvePreview.endMs*.001,curvePreview.targetMidi,2};selected=-1;selectedSaved=true;}
        showResult(ok,"Target curve saved  |  Alt-drag to reshape","Curve unchanged or note edit conflict");return ok;
    }
    void mouseDown(const juce::MouseEvent& e)override{
        ++menuEpoch;curveDrawing=false;overviewDragging=false;
        const auto overview=overviewBounds();
        if(!e.mods.isPopupMenu()&&overview.contains(e.position)){
            overviewDragging=navigateOverview((e.position.x-overview.getX())/std::max(1.f,overview.getWidth()));return;
        }
        const auto plot=plotBounds();if(!plot.contains(e.position))return;
        if(!held)setHeld(true);
        selected=-1;selectedSaved=false;dragging=false;status.clear();
        const double at=timeAt(e.position.x,plot);
        if(e.mods.isAltDown()&&!e.mods.isPopupMenu()){
            const int pitch=noteAt(e.position.y,plot);
            const int slot=hostClock&&getEdit?humtune::graph::savedHit(Store::capacity,getEdit,int64_t(std::floor(at*1000.)),pitch):-1;
            const auto& notes=makeSegments();const int raw=humtune::graph::noteHit(notes,at,pitch);
            if(slot>=0?beginCurve(getEdit(slot),false):raw>=0&&beginCurve(recordFor(notes.first[size_t(raw)]),true))
                drawCurvePoint(at*1000.,lowNote+(plot.getBottom()-e.position.y)*pitchRows/plot.getHeight()-.5);
            else showResult(false,"","Select a non-overlapping note to draw its target curve");
            return;
        }
        if(e.mods.isPopupMenu()&&group.count>0&&groupHit(at,noteAt(e.position.y,plot))){showGroupMenu({e.getScreenX(),e.getScreenY(),1,1});return;}
        if(e.mods.isShiftDown()&&!e.mods.isPopupMenu()){
            toggleSavedSelection(at,noteAt(e.position.y,plot));
            repaint();return;
        }
        clearGroup();
        if(e.mods.isPopupMenu()){repaint();showNoteMenu(at,noteAt(e.position.y,plot),{e.getScreenX(),e.getScreenY(),1,1});return;}
        if(at<0.){repaint();return;}
        const int note=noteAt(e.position.y,plot);
        // Prioritize visible saved targets over raw detector blocks.
        if(hostClock&&getEdit){
            const int i=humtune::graph::savedHit(Store::capacity,getEdit,int64_t(std::floor(at*1000.)),note);
            if(i>=0){const auto saved=getEdit(i);
                dragSegment={saved.startMs*.001,saved.endMs*.001,saved.targetMidi,2};dragCorrection=saved;
                dragTarget=saved.targetMidi;dragStartY=e.position.y;dragging=true;selectedSaved=true;repaint();return;}
        }
        const auto& segs=makeSegments();
        selected=humtune::graph::noteHit(segs,at,note);
        if(selected>=0){dragSegment=segs.first[size_t(selected)];dragCorrection={};dragTarget=dragSegment.note;dragStartY=e.position.y;dragging=hostClock;}
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e)override{
        if(curveDrawing){const auto p=plotBounds();drawCurvePoint(timeAt(e.position.x,p)*1000.,lowNote+(p.getBottom()-e.position.y)*pitchRows/p.getHeight()-.5);return;}
        if(overviewDragging){const auto b=overviewBounds();navigateOverview((e.position.x-b.getX())/std::max(1.f,b.getWidth()));return;}
        if(!dragging)return;
        const auto plot=plotBounds();
        // The native engine's original ±6-semitone safety guard remains.
        // Limit interactive edits to ±5, leaving margin for vocal modulation.
        const int shift=juce::jlimit(-5,5,juce::roundToInt((dragStartY-e.position.y)*float(pitchRows)/plot.getHeight()));
        dragTarget=juce::jlimit(24,107,dragSegment.note+shift);repaint();
    }
    void mouseUp(const juce::MouseEvent&)override{
        if(curveDrawing){finishCurve();return;}
        if(overviewDragging){overviewDragging=false;return;}
        if(!dragging)return;
        dragging=false;
        if(dragTarget!=dragSegment.note&&onGroup&&held&&hostClock){
            const auto start=int64_t(std::llround(dragSegment.start*1000.));
            const auto end=int64_t(std::llround(dragSegment.end*1000.));
            Store::Snapshot before,after;before.count=after.count=1;
            before.records[0]=selectedSaved?dragCorrection:Record{start,end,-1};
            after.records[0]={start,end,dragTarget,dragCorrection.speedMs,dragCorrection.strength,dragCorrection.cents,dragCorrection.formant,dragCorrection.contour};
            const bool ok=onGroup(before,after);
            if(ok){dragSegment.note=dragTarget;dragCorrection={start,end,dragTarget,dragCorrection.speedMs,dragCorrection.strength,dragCorrection.cents,dragCorrection.formant,dragCorrection.contour};selected=-1;selectedSaved=true;}
            showResult(ok,"Pitch edit saved","Edit rejected: stale, overlapping or out of range");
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
        g.setColour(labelColour());g.setFont(juce::Font(juce::FontOptions(juce::jmax(9.f,11*s))));
        g.drawFittedText(bypassed?"BYPASSED":hostClock?"DAW TIME":"LIVE ANALYSIS",header.toNearestInt(),juce::Justification::centredLeft,1);
        auto footer=b.removeFromBottom(44*s);
        const auto& segs=makeSegments();
        juce::String detail;
        juce::String info=hostClock?"Drag: pitch  /  Alt-drag: curve  /  Right-click: tools":"Play in DAW to enable edits  /  Silver: input  /  Colour: estimated output";
        if(dragging||selectedSaved||(selected>=0&&size_t(selected)<segs.second)){
            const auto& n=dragging||selectedSaved?dragSegment:segs.first[size_t(selected)];
            const int target=dragging?dragTarget:n.note;
            const auto stats=humtune::graph::noteStats(count,[this](size_t i){return sampleAt(i);},n.start,n.end);
            info=juce::MidiMessage::getMidiNoteName(target,!flatLabels,true,4)+"  |  "+juce::String(juce::roundToInt((n.end-n.start)*1000))+" ms";
            if(selectedSaved)info+="  |  Retune "+(dragCorrection.speedMs<0?juce::String("Global"):juce::String(dragCorrection.speedMs)+"ms")+"  |  Strength "+juce::String(dragCorrection.strength)+"%";
            if(selectedSaved&&dragCorrection.cents!=0)info+="  |  Fine "+juce::String(dragCorrection.cents)+"c";
            if(selectedSaved&&dragCorrection.formant!=-13)info+="  |  Formant "+juce::String(dragCorrection.formant)+"st";
            if(selectedSaved&&dragCorrection.contour.curve.valid())detail="Curve "+juce::String(dragCorrection.contour.curve.points)+" pts";
            if(selectedSaved&&dragCorrection.contour.vibrato.active())detail+=(detail.isEmpty()?"":"  |  ")+juce::String("Vib ")+juce::String(dragCorrection.contour.vibrato.rateTenths*.1,1)+" Hz / "+juce::String(dragCorrection.contour.vibrato.depth)+"c";
            if(selectedSaved&&dragCorrection.contour.valid()&&(dragCorrection.contour.drift||dragCorrection.contour.variation))detail+=(detail.isEmpty()?"":"  |  ")+juce::String("Keep drift ")+juce::String(dragCorrection.contour.drift)+"%  Var "+juce::String(dragCorrection.contour.variation)+"%";
            if(stats.frames){const int cents=juce::roundToInt(100.*(stats.center-target)-(selectedSaved?dragCorrection.cents:0));
                detail+=(detail.isEmpty()?"":"  |  ")+juce::String("Input ")+juce::String(cents>=0?"+":"")+juce::String(cents)+"c  |  Spread "+juce::String(juce::roundToInt(stats.spreadCents))+"c";}
        }
        if(getWidth()<480&&status.isEmpty()&&!dragging&&!selectedSaved&&selected<0)
            info=hostClock?"Drag: pitch  |  Alt-drag: curve  |  Right-click: edit":"Play a vocal in the DAW to capture notes";
        if(group.count>0)info=juce::String(group.count)+" notes selected  |  Shift-click: toggle  |  Right-click: edit group";
        const bool inspecting=dragging||selectedSaved||(selected>=0&&size_t(selected)<segs.second)||group.count>0;
        g.setColour(background.interpolatedWith(edge,.22f));g.fillRoundedRectangle(footer.reduced(0,2*s),3*s);
        g.setColour(edge);g.drawRoundedRectangle(footer.reduced(.5f,2*s),3*s,.7f);
        footer=footer.reduced(7*s,4*s);footer.removeFromRight(62*s);
        const auto first=footer.removeFromTop(footer.getHeight()*.5f);
        g.setColour(inspecting?accent:labelColour());g.setFont(juce::Font(juce::FontOptions(juce::jmax(9.f,11.5f*s)).withStyle("Bold")));
        g.drawFittedText(inspecting?info:status.isNotEmpty()?status:info,first.toNearestInt(),juce::Justification::centredLeft,1,.78f);
        g.setColour(labelColour());g.setFont(juce::Font(juce::FontOptions(juce::jmax(9.f,11*s))));
        if(inspecting&&status.isNotEmpty()&&(detail.isEmpty()||statusError))detail=status;
        if(detail.isEmpty())detail=group.count>0?"EDIT: change selected notes together":hostClock?"Alt-wheel: pitch zoom  |  Ctrl-wheel: time zoom  |  Shift-click: select":"Silver: input  |  Green: estimated output  |  Gold: programmed target";
        g.drawFittedText(detail,footer.toNearestInt(),juce::Justification::centredLeft,1,.78f);
        auto timeAxis=b.removeFromTop(18*s);b.removeFromBottom(26*s);auto lanes=b.removeFromLeft(39*s);const auto plot=b.reduced(1);
        paintOverview(g,s);
        timeAxis.removeFromLeft(39*s);g.setFont(juce::Font(juce::FontOptions(juce::jmax(10.5f,11*s))));
        const int ticks=juce::jlimit(2,4,int(timeAxis.getWidth()/75.f));
        for(int tick=0;tick<=ticks;++tick){
            const double age=windowSeconds()*tick/ticks;const float px=timeAxis.getRight()-tick*timeAxis.getWidth()/float(ticks);
            if(hostClock&&viewEnd-age<0.)continue;
            const float labelWidth=std::min(timeAxis.getWidth(),juce::jmax(54.f,64*s));
            auto label=juce::Rectangle<float>(juce::jlimit(timeAxis.getX(),timeAxis.getRight()-labelWidth,px-labelWidth*.5f),timeAxis.getY(),labelWidth,timeAxis.getHeight());
            g.setColour(labelColour());
            g.drawText(hostClock?juce::String(juce::jmax(0.,viewEnd-age),1)+"s":tick==0?juce::String("NOW"):juce::String(-age,0)+"s",label.getIntersection(timeAxis),tick==0?juce::Justification::centredRight:tick==ticks?juce::Justification::centredLeft:juce::Justification::centred);
        }
        if(plot.getWidth()<10||plot.getHeight()<10)return;
        const float row=plot.getHeight()/float(pitchRows);
        const auto y=[&](float m){return plot.getBottom()-(m-lowNote+.5f)*row;};
        const auto x=[&](double t){return plot.getRight()-float((viewEnd-t)/windowSeconds())*plot.getWidth();};
        paintGrid(g,lanes,plot,s);
        juce::Graphics::ScopedSaveState clip(g);g.reduceClipRegion(plot.toNearestInt());
        auto drawBlock=[&](double start,double end,float note,bool chosen,bool edited){
            if(end<viewEnd-windowSeconds()||start>viewEnd)return;
            if(note<lowNote||note>=lowNote+pitchRows)return;
            const float l=x(std::max(start,viewEnd-windowSeconds())),rr=x(std::min(end,viewEnd));
            auto block=juce::Rectangle<float>(l,y(float(note))-.38f*row,std::max(2.f,rr-l),.76f*row);
            const auto colour=edited?accent:labelColour().interpolatedWith(edge,.2f);
            juce::ColourGradient noteFace(colour.withAlpha(chosen?.49f:edited?.36f:.24f),0,block.getY(),colour.withAlpha(chosen?.36f:edited?.23f:.14f),0,block.getBottom(),false);
            g.setGradientFill(noteFace);g.fillRoundedRectangle(block,2.5f*s);
            g.setColour(colour.withAlpha(chosen?.92f:edited?.80f:.48f));g.drawRoundedRectangle(block,2.5f*s,.8f);
        };
        for(size_t i=humtune::graph::firstIntersecting(segs,viewEnd-windowSeconds());i<segs.second;++i){
            const auto& n=segs.first[i];if(n.start>viewEnd)break;
            // Cull before constructing a record and searching the selection.
            if(n.note<lowNote||n.note>=lowNote+pitchRows)continue;
            drawBlock(n.start,n.end,n.note,int(i)==selected||(group.count>0&&groupContains(recordFor(n),true)),false);
        }
        if(hostClock&&getEdit)for(int i=0;i<Store::capacity;++i){const auto e=getEdit(i);if(e.valid())drawBlock(e.startMs*.001,e.endMs*.001,float(e.targetMidi)+e.cents*.01f,(selectedSaved&&e.targetMidi==dragSegment.note&&std::abs(e.startMs*.001-dragSegment.start)<.0005&&std::abs(e.endMs*.001-dragSegment.end)<.0005)||groupContains(e),true);}
        if(dragging&&dragTarget!=dragSegment.note)drawBlock(dragSegment.start,dragSegment.end,float(dragTarget)+dragCorrection.cents*.01f,true,true);
        // Programmed curve is separate from the measured input and output traces.
        const auto drawCurve=[&](Record r,bool preview){
            const auto& c=r.contour.curve;const auto& v=r.contour.vibrato;if(!c.valid()&&!v.active())return;
            const double begin=std::max(r.startMs*.001,viewEnd-windowSeconds()),end=std::min(r.endMs*.001,viewEnd);
            if(end<=begin)return;
            juce::Path path;const auto add=[&](double time,bool first){const float yy=y(float(r.targetMidi+(r.cents+c.at(time*1000.)+v.at(time*1000.))*.01));if(first)path.startNewSubPath(x(time),yy);else path.lineTo(x(time),yy);};
            add(begin,true);
            if(v.active()){
                const int points=juce::jlimit(2,512,int(std::ceil((end-begin)*v.rateTenths*2.4)));
                for(int i=1;i<points;++i)add(begin+(end-begin)*i/points,false);
            }else for(int i=0;i<c.points;++i){const double t=(c.start+(c.end-c.start)*double(i)/(c.points-1))*.001;if(t>begin&&t<end)add(t,false);}
            add(end,false);
            g.setColour(juce::Colour(0xfff3c87a).withAlpha(preview?1.f:.85f));g.strokePath(path,juce::PathStrokeType(1.6f*s));
        };
        if(hostClock&&getEdit)for(int i=0;i<Store::capacity;++i){const auto r=getEdit(i);if(r.valid()&&(!curveDrawing||r!=curveOriginal))drawCurve(r,false);}
        if(curveDrawing)drawCurve(curvePreview,true);
        prepareTracePaths(plot,x,y);
        g.setColour(accent.withAlpha(.23f));g.strokePath(traceGoal,juce::PathStrokeType(2.5f*s));
        g.setColour(juce::Colour(0xffd9e2db));g.strokePath(traceRaw,juce::PathStrokeType(1.25f*s));
        g.setColour(accent);g.strokePath(traceEstimated,juce::PathStrokeType(1.1f*s));
        if(hostClock&&clock>=viewEnd-windowSeconds()&&clock<=viewEnd){g.setColour(accent.withAlpha(.45f));g.drawVerticalLine(juce::roundToInt(x(clock)),plot.getY(),plot.getBottom());}
        if(voicedSamples()==0){g.setColour(labelColour());g.drawText("Play a vocal to capture pitch",plot,juce::Justification::centred);}
    }
private:
    Record curveOriginal{},curvePreview{};bool curveDrawing=false,curveRaw=false;int curveLast=-1;
    Store::Snapshot group;
    std::array<bool,Store::capacity> groupRaw{};
    uint64_t groupRevision=0;
    void clearGroup() noexcept{group={};groupRaw.fill(false);++groupRevision;}
    static Record recordFor(const humtune::graph::Segment& n) noexcept{return {int64_t(std::llround(n.start*1000.)),int64_t(std::llround(n.end*1000.)),n.note};}
    bool rawAvailable(Record r) const noexcept {
        if(!Store::acceptable(r)||!getEdit)return false;
        for(int i=0;i<Store::capacity;++i){const auto e=getEdit(i);if(e.valid()&&e.startMs<r.endMs&&e.endMs>r.startMs)return false;}
        return true;
    }
    bool groupContains(Record r,bool raw=false) const noexcept {for(int i=0;i<group.count;++i)if(groupRaw[size_t(i)]==raw&&group.records[size_t(i)]==r)return true;return false;}
    bool groupHit(double at,int pitch){
        if(!hostClock||!getEdit||!std::isfinite(at)||at<0.||at>2147483.647)return false;
        const int saved=humtune::graph::savedHit(Store::capacity,getEdit,int64_t(std::floor(at*1000.)),pitch);
        if(saved>=0)return groupContains(getEdit(saved));
        const auto& notes=makeSegments();const int raw=humtune::graph::noteHit(notes,at,pitch);
        return raw>=0&&groupContains(recordFor(notes.first[size_t(raw)]),true);
    }
    void toggleGroup(Record r,bool raw){
        if(!Store::acceptable(r))return;
        for(int i=0;i<group.count;++i)if(groupRaw[size_t(i)]==raw&&group.records[size_t(i)]==r){for(int j=i;j+1<group.count;++j){group.records[size_t(j)]=group.records[size_t(j+1)];groupRaw[size_t(j)]=groupRaw[size_t(j+1)];}--group.count;++groupRevision;status.clear();return;}
        for(int i=0;i<group.count;++i){const auto old=group.records[size_t(i)];if(old.startMs<r.endMs&&old.endMs>r.startMs){showResult(false,"","Overlapping notes cannot be grouped");return;}}
        if(group.count<Store::capacity){groupRaw[size_t(group.count)]=raw;group.records[size_t(group.count++)]=r;++groupRevision;status.clear();}
        else showResult(false,"","192-note selection limit");
    }
    static bool isVibratoAction(int action) noexcept{return (action>=1200&&action<=1300)||(action>=1430&&action<=1490);}
    static bool applyVibratoAction(Record& r,int action) noexcept {
        auto& v=r.contour.vibrato;
        if(!v.valid()){if(action==1200)return true;if(r.endMs-r.startMs<30)return false;v={r.startMs,r.endMs,55,0};}
        if(action>=1200&&action<=1300)v.depth=action-1200;
        else if(action>=1430&&action<=1490)v.rateTenths=action-1400;
        return true;
    }
    static void addVibratoMenu(juce::PopupMenu& menu,skellytune::classic::NoteVibrato v,bool checked,bool enabled=true){
        juce::PopupMenu depth,rate;
        for(int c:{0,15,30,50,75,100})depth.addItem(1200+c,c==0?juce::String("Off"):juce::String(c)+" cents",true,checked&&v.depth==c);
        for(int hz:{30,40,50,55,60,70,80,90})rate.addItem(1400+hz,juce::String(hz*.1,1)+" Hz",true,checked&&v.rateTenths==hz);
        menu.addSubMenu("Vibrato depth",depth,enabled);menu.addSubMenu("Vibrato rate",rate,enabled);
    }
    juce::Rectangle<float> inspectorToolsBounds() const noexcept{
        const float s=zoom();auto footer=getLocalBounds().toFloat().reduced(10*s).removeFromBottom(44*s);
        return footer.reduced(7*s,5*s).removeFromRight(56*s).reduced(1*s,3*s);
    }
public:
    std::unique_ptr<humtune::graph::NoteInspector> createNoteInspector(){
        if(!held||!hostClock||!onGroup||dragging||curveDrawing||overviewDragging)return {};
        Store::Snapshot original,expected;const bool grouped=group.count>0;
        if(grouped){original=expected=group;for(int i=0;i<group.count;++i)if(groupRaw[size_t(i)])expected.records[size_t(i)].targetMidi=-1;}
        else if(selectedSaved){
            const double at=(dragCorrection.startMs+dragCorrection.endMs)*.0005;
            const int slot=getEdit?humtune::graph::savedHit(Store::capacity,getEdit,int64_t(std::floor(at*1000.)),dragCorrection.targetMidi):-1;
            if(slot<0||getEdit(slot)!=dragCorrection)return {};
            original.count=expected.count=1;original.records[0]=expected.records[0]=dragCorrection;
        }else{
            const auto& segs=makeSegments();if(selected<0||size_t(selected)>=segs.second)return {};
            const auto r=recordFor(segs.first[size_t(selected)]);if(!rawAvailable(r))return {};
            original.count=expected.count=1;original.records[0]=expected.records[0]=r;expected.records[0].targetMidi=-1;
        }
        humtune::graph::InspectorPatch::Models models{};
        for(int i=0;i<original.count;++i){const auto& r=original.records[size_t(i)];
            if(!r.contour.valid())models[size_t(i)]=humtune::graph::noteStats(count,[this](size_t j){return sampleAt(j);},r.startMs*.001,r.endMs*.001).contour;
        }
        auto safe=juce::Component::SafePointer<PitchGraphView>(this);const auto epoch=++menuEpoch,revision=groupRevision;
        return std::make_unique<humtune::graph::NoteInspector>(original,std::move(models),background,edge,labelColour(),accent,[safe,expected,epoch,revision,grouped](const Store::Snapshot& next){
            if(!safe||!safe->held||!safe->hostClock||safe->menuEpoch!=epoch||safe->groupRevision!=revision||!safe->onGroup)return false;
            if(!safe->onGroup(expected,next))return false;
            if(grouped){safe->group=next;safe->groupRaw.fill(false);++safe->groupRevision;}
            else {const auto r=next.records[0];safe->dragCorrection=r;safe->dragSegment={r.startMs*.001,r.endMs*.001,r.targetMidi,2};safe->selectedSaved=true;safe->selected=-1;}
            ++safe->menuEpoch;safe->showResult(true,"Note settings saved","");return true;
        });
    }
private:
    void openInspectorTools(){
        if(dragging||curveDrawing||overviewDragging)return;
        if(!held)setHeld(true);
        const auto area=toolsButton.getScreenBounds();
        if(launchInspector(area))return;
        if(group.count>0||selectedSaved||selected>=0){showResult(false,"","Selection changed; select notes again");return;}
        showNoteMenu(-1.,-100,area);
    }
    bool launchInspector(juce::Rectangle<int> area){
        if(auto inspector=createNoteInspector()){
            auto& box=juce::CallOutBox::launchAsynchronously(std::move(inspector),area,nullptr);
            box.setDismissalMouseClicksAreAlwaysConsumed(true);return true;
        }
        return false;
    }
    struct NoteMenuContext {
        int64_t stamp=-1;int saved=-1,raw=-1;humtune::graph::Segment target{};Record correction{};
        skellytune::classic::NoteContour model{};bool editable=false,split=false,join=false;
    };
    NoteMenuContext noteMenuContext(double at,int pitch){
        NoteMenuContext ctx;
        if(std::isfinite(at)&&at>=0.&&at<=2147483.647)ctx.stamp=int64_t(std::floor(at*1000.));
        ctx.saved=hostClock&&getEdit?humtune::graph::savedHit(Store::capacity,getEdit,ctx.stamp,pitch):-1;
        const auto& segs=makeSegments();ctx.raw=humtune::graph::noteHit(segs,at,pitch);
        if(ctx.saved>=0){ctx.correction=getEdit(ctx.saved);const auto& r=ctx.correction;ctx.target={r.startMs*.001,r.endMs*.001,r.targetMidi,2};}
        else if(ctx.raw>=0){ctx.target=segs.first[size_t(ctx.raw)];ctx.correction=recordFor(ctx.target);}
        ctx.editable=held&&hostClock&&bool(onGroup)&&Store::acceptable(ctx.correction)&&(ctx.saved>=0||(ctx.raw>=0&&rawAvailable(ctx.correction)));
        if(ctx.editable){
            const auto& r=ctx.correction;
            ctx.model=r.contour.valid()?r.contour:humtune::graph::noteStats(count,[this](size_t i){return sampleAt(i);},ctx.target.start,ctx.target.end).contour;
        }
        if(ctx.saved>=0&&held&&hostClock&&getEdit){
            Store::Snapshot edits;int index=-1;
            for(int i=0;i<Store::capacity;++i){const auto r=getEdit(i);if(!r.valid())continue;if(i==ctx.saved)index=edits.count;edits.records[size_t(edits.count++)]=r;}
            ctx.split=bool(onSplit)&&Store::canSplit(ctx.correction,ctx.stamp,edits.count);
            ctx.join=bool(onJoin)&&Store::joinPartner(edits,index)>=0;
        }
        return ctx;
    }
    juce::PopupMenu buildNoteMenu(const NoteMenuContext& ctx){
            const auto& correction=ctx.correction;const auto& model=ctx.model;
            const int saved=ctx.saved,raw=ctx.raw;
            juce::PopupMenu menu,quick;menu.setLookAndFeel(&getLookAndFeel());
            if(saved>=0||raw>=0){
                menu.addSectionHeader(saved>=0?"SAVED NOTE":"DETECTED NOTE");
                menu.addItem(11,"Edit note settings...",ctx.editable);
                if(saved>=0){menu.addItem(1,"Split here",ctx.split);menu.addItem(2,"Join with next",ctx.join);menu.addItem(3,"Erase correction",held&&hostClock&&bool(onErase));}
                else menu.addItem(7,"Pin to semitone",ctx.editable);
            }
            if(ctx.editable){
                juce::PopupMenu speed,strength,fine,formant;
                speed.addItem(100,"Global retune",true,correction.speedMs<0);
                for(int ms:{0,5,10,20,35,50,75,100})speed.addItem(101+ms,juce::String(ms)+" ms",true,correction.speedMs==ms);
                for(int percent:{0,25,50,75,100})strength.addItem(300+percent,juce::String(percent)+"%",true,correction.strength==percent);
                for(int cents:{-50,-25,-10,0,10,25,50})fine.addItem(550+cents,juce::String(cents)+" cents",true,correction.cents==cents);
                formant.addItem(700,"Global formant",true,correction.formant==-13);
                for(int st=-12;st<=12;st+=3)formant.addItem(730+st,juce::String(st)+" st",true,correction.formant==st);
                quick.addSubMenu("Retune",speed);quick.addSubMenu("Strength",strength);
                quick.addSubMenu("Fine pitch",fine);quick.addSubMenu("Formant",formant);
                addVibratoMenu(quick,correction.contour.vibrato,true,correction.endMs-correction.startMs>=30);
                if(model.valid()){
                    juce::PopupMenu drift,variation;
                    for(int pct:{0,25,50,75,100}){drift.addItem(800+pct,juce::String(pct)+"%",true,correction.contour.drift==pct);variation.addItem(1000+pct,juce::String(pct)+"%",true,correction.contour.variation==pct);}
                    quick.addSubMenu("Keep drift",drift);quick.addSubMenu("Keep variation",variation);
                }
                menu.addSubMenu("Quick settings",quick);
            }
            if(saved>=0&&correction.contour.curve.valid())menu.addItem(9,"Clear drawn curve",ctx.editable);
            if(saved>=0||raw>=0)menu.addSeparator();
            menu.addSectionHeader("GRAPH VIEW");
            if(saved>=0||raw>=0)menu.addItem(6,"Focus note");
            menu.addItem(8,"Select visible notes",held&&hostClock&&count>0&&bool(onGroup));
            menu.addItem(5,"Fit recent capture",count>0);
            menu.addItem(10,"Reset pitch zoom",pitchRows!=24);
            menu.addSeparator();
            menu.addItem(4,"Clear captured history",bool(onClearCapture)&&count>0);
            return menu;
    }
    void showNoteMenu(double at,int pitch,juce::Rectangle<int> screenArea){
            const auto ctx=noteMenuContext(at,pitch);
            const auto stamp=ctx.stamp;const auto target=ctx.target;auto correction=ctx.correction;
            const auto model=ctx.model;const int saved=ctx.saved,raw=ctx.raw;
            auto menu=buildNoteMenu(ctx);
            auto safe=juce::Component::SafePointer<PitchGraphView>(this);const auto epoch=++menuEpoch;
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(screenArea),[safe,stamp,target,correction,model,saved,raw,epoch,screenArea,editable=ctx.editable](int action) mutable {
                if(!safe||!action||safe->menuEpoch!=epoch)return;
                const auto original=correction;
                if(action==11){
                    if(!editable||!safe->held||!safe->hostClock)return;
                    if(saved>=0&&(!safe->getEdit||safe->getEdit(saved)!=correction)){safe->showResult(false,"","Note changed; reopen edit menu");return;}
                    safe->clearGroup();safe->selectedSaved=saved>=0;safe->selected=saved>=0?-1:raw;
                    safe->dragCorrection=correction;safe->dragSegment=target;safe->repaint();
                    if(!safe->launchInspector(screenArea))safe->showResult(false,"","Note changed; select it again");
                    return;
                }
                if((action>=1&&action<=3)&&(!safe->held||!safe->hostClock||!safe->getEdit||saved<0||safe->getEdit(saved)!=original||humtune::graph::savedHit(Store::capacity,safe->getEdit,stamp,original.targetMidi)!=saved)){
                    safe->showResult(false,"","Note changed; reopen edit menu");return;
                }
                if(action==1)safe->showResult(safe->onSplit&&safe->onSplit(stamp),"Split saved edit","Cannot split: minimum 30 ms per part or edit limit reached");
                if(action==2)safe->showResult(safe->onJoin&&safe->onJoin(stamp),"Joined adjacent edits","Join requires adjacent edits with identical settings");
                if(action==3)safe->showResult(safe->onErase&&safe->onErase(stamp),"Edit erased","No edit to erase");
                if(action==4&&safe->onClearCapture){safe->onClearCapture();safe->clear();safe->showResult(true,"Capture cleared; saved edits retained","");}
                if(action==5&&safe->count)safe->focusInterval(safe->sampleAt(0).time,safe->sampleAt(safe->count-1).time,-1);
                if(action==6)safe->focusInterval(target.start,target.end,target.note);
                if(action==9&&editable&&safe->onGroup){Store::Snapshot before,after;before.count=after.count=1;before.records[0]=after.records[0]=correction;after.records[0].contour.curve={};
                    const bool ok=safe->held&&safe->hostClock&&safe->onGroup(before,after);safe->selectedSaved=false;safe->showResult(ok,"Target curve cleared","Note changed; reopen edit menu");}
                if(action==8)safe->selectVisibleNotes();
                if(action==10)safe->zoomPitchTo(24,.5);
                if(action==7||(action>=100&&action<=201)||(action>=300&&action<=400)||(action>=500&&action<=600)||action==700||(action>=718&&action<=742)||(action>=800&&action<=900)||(action>=1000&&action<=1100)||isVibratoAction(action)){
                    if(!editable)return;
                    if(action==100)correction.speedMs=-1;
                    else if(action>=101&&action<=201)correction.speedMs=action-101;
                    else if(action>=300&&action<=400)correction.strength=action-300;
                    else if(action>=500&&action<=600)correction.cents=action-550;
                    else if(action==700)correction.formant=-13;
                    else if(action>=718&&action<=742)correction.formant=action-730;
                    else if(action>=800&&action<=900&&model.valid()){const auto curve=correction.contour.curve;const auto vibrato=correction.contour.vibrato;correction.contour=model;correction.contour.curve=curve;correction.contour.vibrato=vibrato;correction.contour.drift=action-800;}
                    else if(action>=1000&&action<=1100&&model.valid()){const auto curve=correction.contour.curve;const auto vibrato=correction.contour.vibrato;correction.contour=model;correction.contour.curve=curve;correction.contour.vibrato=vibrato;correction.contour.variation=action-1000;}
                    else if(isVibratoAction(action)&&!applyVibratoAction(correction,action)){safe->showResult(false,"","Vibrato requires a note of at least 30 ms");return;}
                    if(safe->held&&safe->hostClock&&safe->onGroup){
                        Store::Snapshot before,after;before.count=after.count=1;before.records[0]=original;
                        if(saved<0)before.records[0].targetMidi=-1;
                        after.records[0]=correction;
                        const bool ok=safe->onGroup(before,after);
                        if(ok){safe->dragSegment=target;safe->dragCorrection=correction;safe->selectedSaved=true;safe->selected=-1;safe->status.clear();safe->repaint();}
                        else safe->showResult(false,"","Unchanged, stale or overlapping edit");
                    }
                }
            });
    }
    juce::PopupMenu buildGroupMenu(){
        juce::PopupMenu menu,quick,pitch,speed,strength,fine,formant;menu.setLookAndFeel(&getLookAndFeel());
        for(int st:{-5,-2,-1,1,2,5}){
            const bool inRange=std::all_of(group.records.begin(),group.records.begin()+group.count,[st](const auto& r){return r.targetMidi+st>=24&&r.targetMidi+st<=107;});
            pitch.addItem(20+st,juce::String(st>0?"+":"")+juce::String(st)+" st",inRange);
        }
        speed.addItem(100,"Global retune");for(int ms:{0,5,10,20,35,50,75,100})speed.addItem(101+ms,juce::String(ms)+" ms");
        for(int pct:{0,25,50,75,100})strength.addItem(300+pct,juce::String(pct)+"%");
        for(int c:{-50,-25,-10,0,10,25,50})fine.addItem(550+c,juce::String(c)+" cents");
        formant.addItem(700,"Global formant");for(int st=-12;st<=12;st+=3)formant.addItem(730+st,juce::String(st)+" st");
        const bool enabled=held&&hostClock&&bool(onGroup)&&group.count>0;
        menu.addSectionHeader(juce::String(group.count)+" NOTES SELECTED");
        menu.addItem(11,"Edit selection settings...",enabled);
        menu.addItem(2,"Pin selection",enabled&&std::any_of(groupRaw.begin(),groupRaw.begin()+group.count,[](bool raw){return raw;}));
        menu.addSubMenu("Transpose selection",pitch,enabled);
        quick.addSubMenu("Retune",speed,enabled);quick.addSubMenu("Strength",strength,enabled);
        quick.addSubMenu("Fine pitch",fine,enabled);quick.addSubMenu("Formant",formant,enabled);
        const bool vibrato=enabled&&std::all_of(group.records.begin(),group.records.begin()+group.count,[](const auto& r){return r.endMs-r.startMs>=30;});
        addVibratoMenu(quick,{},false,vibrato);menu.addSubMenu("Quick settings",quick,enabled);
        menu.addItem(4,"Reset saved corrections",enabled&&std::any_of(groupRaw.begin(),groupRaw.begin()+group.count,[](bool raw){return !raw;}));
        menu.addSeparator();menu.addSectionHeader("SELECTION");menu.addItem(3,"Select visible notes",enabled);menu.addItem(1,"Clear selection");
        return menu;
    }
public:
    // QA and the actual popup use identical builders, not a mock menu.
    juce::PopupMenu graphContextMenu(double at,int pitch){
        if(group.count>0&&groupHit(at,pitch))return buildGroupMenu();
        return buildNoteMenu(noteMenuContext(at,pitch));
    }
private:
    void showGroupMenu(juce::Rectangle<int> screenArea){
        auto menu=buildGroupMenu();
        auto safe=juce::Component::SafePointer<PitchGraphView>(this);const auto revision=groupRevision,epoch=++menuEpoch;
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(screenArea),[safe,revision,epoch,screenArea](int action){
            if(!safe||!action||safe->groupRevision!=revision||safe->menuEpoch!=epoch||!safe->held)return;
            if(action==11){if(!safe->launchInspector(screenArea))safe->showResult(false,"","Selection changed; select notes again");return;}
            if(action==1){safe->clearGroup();safe->status.clear();safe->repaint();return;}
            if(action==3){safe->selectVisibleNotes();return;}
            if(action==4){safe->showResult(safe->resetSelectionCorrections(),"Saved corrections reset; Undo restores them","Selection changed; select notes again");return;}
            auto next=safe->group;
            for(int i=0;i<next.count;++i){auto& r=next.records[size_t(i)];
                if(action==2)continue;
                if(action>=15&&action<=25)r.targetMidi+=action-20;
                else if(action==100)r.speedMs=-1;
                else if(action>=101&&action<=201)r.speedMs=action-101;
                else if(action>=300&&action<=400)r.strength=action-300;
                else if(action>=500&&action<=600)r.cents=action-550;
                else if(action==700)r.formant=-13;
                else if(action>=718&&action<=742)r.formant=action-730;
                else if(isVibratoAction(action)){if(!applyVibratoAction(r,action)){safe->showResult(false,"","All selected notes must support vibrato");return;}}
                else return;
            }
            if(safe->applySelection(next))safe->repaint();
            else safe->showResult(false,"","Group unchanged, stale or out of range");
        });
    }
    void focusInterval(double start,double end,int pitch){
        if(!held)setHeld(true);
        const double oldest=count?std::min(start,sampleAt(0).time):start;
        const double newest=count?std::max(end,sampleAt(count-1).time):end;
        const auto window=humtune::graph::focusWindow(start,end,oldest,newest);
        viewEnd=window.end;timeWindow=window.seconds;
        if(pitch>=0){lowNote=juce::jlimit(0,128-pitchRows,pitch-pitchRows/2);axes.panPitch();anchored=true;}
        repaint();
    }
    humtune::graph::OverviewRange historyRange() const noexcept {
        return count?humtune::graph::overviewRange(sampleAt(0).time,sampleAt(count-1).time):humtune::graph::OverviewRange{};
    }
    juce::Rectangle<float> overviewBounds() const noexcept {
        const float s=zoom();auto b=getLocalBounds().toFloat().reduced(10*s);
        b.removeFromBottom(44*s);auto strip=b.removeFromBottom(26*s);strip.removeFromLeft(39*s);return strip.reduced(1.f,2.f*s);
    }
    int overviewCursorPixel() const noexcept {
        const auto range=historyRange();const auto b=overviewBounds();
        return hostClock&&range.valid()&&clock>=range.start&&clock<=range.end?juce::roundToInt(b.getX()+range.fraction(clock)*b.getWidth()):-1;
    }
    void paintOverview(juce::Graphics& g,float s){
        const auto b=overviewBounds();if(b.getWidth()<10||b.getHeight()<5)return;
        g.setColour(labelColour());g.setFont(juce::Font(juce::FontOptions(juce::jmax(9.f,10.f*s))));
        g.drawText("LEVEL",juce::Rectangle<float>(b.getX()-39*s,b.getY(),35*s,b.getHeight()),juce::Justification::centredRight);
        g.setColour(background.darker(.25f));g.fillRoundedRectangle(b,3*s);
        const auto range=historyRange();
        if(range.valid()){
            const int columns=juce::jlimit(1,1024,juce::roundToInt(b.getWidth()));
            if(!overviewValid||overviewBins.columns!=columns){overviewBins.rebuild(count,[this](size_t i){return sampleAt(i);},range,columns);overviewValid=true;++overviewBuildCount;}
            const float middle=b.getCentreY(),height=b.getHeight()*.44f;
            g.setColour(labelColour().withAlpha(.60f));
            for(int i=0;i<columns;++i){const float peak=overviewBins.peaks[size_t(i)];if(peak<=0.f)continue;
                const float x=b.getX()+(i+.5f)*b.getWidth()/columns,h=height*std::sqrt(std::min(1.f,peak));
                g.drawLine(x,middle-h,x,middle+h,1.f);}
            const float left=b.getX()+float(range.fraction(viewEnd-windowSeconds()))*b.getWidth();
            const float right=b.getX()+float(range.fraction(viewEnd))*b.getWidth();
            auto viewport=juce::Rectangle<float>(left,b.getY(),std::max(0.f,right-left),b.getHeight()).getIntersection(b);
            if(viewport.getWidth()>0.f){g.setColour(accent.withAlpha(.16f));g.fillRect(viewport);g.setColour(accent.withAlpha(.75f));g.drawRect(viewport,1.f);}
            if(const int cursor=overviewCursorPixel();cursor>=0){g.setColour(accent);g.drawVerticalLine(cursor,b.getY(),b.getBottom());}
        }
        g.setColour(edge);g.drawRoundedRectangle(b,3*s,.8f);
    }
    humtune::graph::OverviewBins<1024> overviewBins;
    bool overviewValid=false,overviewDragging=false;
    unsigned overviewBuildCount=0;
    void invalidateHistory() noexcept{paintCache.invalidate();traceValid=false;overviewValid=false;}
    template<class X,class Y> void prepareTracePaths(juce::Rectangle<float> plot,X x,Y y){
        const double window=windowSeconds();
        if(traceValid&&tracePlot==plot&&traceEnd==viewEnd&&traceWindow==window&&traceLowNote==lowNote)return;
        traceValid=true;tracePlot=plot;traceEnd=viewEnd;traceWindow=window;traceLowNote=lowNote;++traceBuildCount;
        traceRaw.clear();traceGoal.clear();traceEstimated.clear();
        bool last=false,lastTarget=false;double previous=-1;
        const auto span=humtune::graph::traceSpan(count,[this](size_t i){return sampleAt(i);},viewEnd,window);
        for(size_t n=span.begin;n<span.end;++n){const auto& p=sampleAt(n);
            if(previous>=0&&skelly::graphDiscontinuity(int64_t(previous*1000.),int64_t(p.time*1000.)))last=lastTarget=false;
            previous=p.time;if(p.pitch<0){last=lastTarget=false;continue;}
            const float px=x(p.time),py=y(p.pitch),ey=y(p.pitch+p.cents*.01f);
            if(!last)traceRaw.startNewSubPath(px,py);else traceRaw.lineTo(px,py);
            if(p.target>=0){if(!lastTarget){traceGoal.startNewSubPath(px,y(p.target));traceEstimated.startNewSubPath(px,ey);}else{traceGoal.lineTo(px,y(p.target));traceEstimated.lineTo(px,ey);}lastTarget=true;}else lastTarget=false;
            last=true;
        }
    }
    juce::Path traceRaw,traceGoal,traceEstimated;
    juce::Rectangle<float> tracePlot;
    double traceEnd=0.,traceWindow=0.;
    int traceLowNote=-1;
    unsigned traceBuildCount=0;
    bool traceValid=false,flatLabels=false;
    juce::Colour labelColour() const noexcept{return juce::Colour(0xffe6e8e6).interpolatedWith(edge,.18f);}
    int playheadPixel() const noexcept {
        if(!hostClock||clock<viewEnd-windowSeconds()||clock>viewEnd)return -1;
        const auto plot=plotBounds();
        return juce::roundToInt(plot.getRight()-float((viewEnd-clock)/windowSeconds())*plot.getWidth());
    }
    void drawGrid(juce::Graphics& g,juce::Rectangle<float> lanes,juce::Rectangle<float> plot,float s) const {
        const float row=plot.getHeight()/float(pitchRows);
        const auto dark=background.darker(.19f),light=background.interpolatedWith(edge,.12f);
        const auto lineColour=background.interpolatedWith(edge,.34f);
        g.setFont(juce::Font(juce::FontOptions(juce::jlimit(9.5f,12.f,row*.84f))));
        for(int m=lowNote;m<lowNote+pitchRows;++m){
            const bool black=m%12==1||m%12==3||m%12==6||m%12==8||m%12==10;
            const float y=plot.getBottom()-(m-lowNote+1.f)*row;
            auto lane=juce::Rectangle<float>(plot.getX(),y,plot.getWidth(),row);
            g.setColour(black?dark:light);g.fillRect(lane);
            g.setColour(m%12==0?edge.withAlpha(.96f):lineColour);g.drawHorizontalLine(juce::roundToInt(lane.getBottom()),plot.getX(),plot.getRight());
            g.setColour(m%12==0?labelColour():labelColour().withAlpha(.83f));
            if(row>=10.f||m%12==0)g.drawText(juce::MidiMessage::getMidiNoteName(m,!flatLabels,true,4),juce::Rectangle<float>(lanes.getX(),y,lanes.getWidth()-3,lane.getHeight()),juce::Justification::centredRight);
        }
        juce::Graphics::ScopedSaveState clip(g);g.reduceClipRegion(plot.toNearestInt());
        g.setColour(lineColour);
        for(int t=0;t<=12;++t)g.drawVerticalLine(juce::roundToInt(plot.getRight()-t*plot.getWidth()/12.f),plot.getY(),plot.getBottom());
        (void)s;
    }
    void paintGrid(juce::Graphics& g,juce::Rectangle<float> lanes,juce::Rectangle<float> plot,float s){
        // Cache static lane artwork at 1x; high-DPI rendering stays vector sharp.
        const auto bounds=lanes.getUnion(plot).getSmallestIntegerContainer();
        const float scale=g.getInternalContext().getPhysicalPixelScaleFactor();
        if(std::abs(scale-1.f)>.01f||bounds.getWidth()*bounds.getHeight()>2000000){drawGrid(g,lanes,plot,s);return;}
        if(!gridCache.isValid()||gridCacheBounds!=bounds||cachedLowNote!=lowNote){
            gridCache=juce::Image(juce::Image::ARGB,bounds.getWidth(),bounds.getHeight(),true);
            juce::Graphics layer(gridCache);layer.setOrigin(-bounds.getX(),-bounds.getY());drawGrid(layer,lanes,plot,s);
            gridCacheBounds=bounds;cachedLowNote=lowNote;++gridBuildCount;
        }
        g.drawImageAt(gridCache,bounds.getX(),bounds.getY());
    }
    juce::Image gridCache;
    juce::Rectangle<int> gridCacheBounds;
    int cachedLowNote=-1;
    unsigned gridBuildCount=0;
    struct Sample{double time=0;float pitch=-1,target=-1,cents=0,level=0;};
    using Segment=humtune::graph::Segment;
    const Sample& sampleAt(size_t i)const noexcept{return samples[(writeIndex+samples.size()-count+i)%samples.size()];}
    const humtune::graph::PaintCache<humtune::graph::Capture::capacity/2>::Segments& makeSegments()const noexcept{
        return paintCache.segments(count,[this](size_t i){return sampleAt(i);});
    }
    void showResult(bool ok,const juce::String& success,const juce::String& failure){statusError=!ok;status=ok?success:failure;repaint();}
    float zoom()const noexcept{return juce::jlimit(.60f,1.6f,getWidth()/676.f);}
    double windowSeconds()const noexcept{return timeWindow>0?timeWindow:hostClock?3.:12.;}
    juce::Rectangle<float> plotBounds()const noexcept{
        const float s=zoom();auto b=getLocalBounds().toFloat().reduced(10*s);b.removeFromTop(32*s);b.removeFromBottom(44*s);b.removeFromBottom(26*s);b.removeFromTop(18*s);b.removeFromLeft(39*s);return b.reduced(1);
    }
    double timeAt(float px,juce::Rectangle<float> plot)const noexcept{
        return humtune::graph::pointerTime(px,plot.getX(),plot.getRight(),viewEnd,windowSeconds());
    }
    int noteAt(float py,juce::Rectangle<float> plot)const noexcept{return lowNote+int((plot.getBottom()-py)/plot.getHeight()*float(pitchRows));}
    std::array<Sample,humtune::graph::Capture::capacity> samples{};
    humtune::graph::PaintCache<humtune::graph::Capture::capacity/2> paintCache{humtune::graph::Capture::bucketMs*.001};
    std::vector<humtune::graph::Capture::Frame> captured;
    uint64_t captureRevision=~uint64_t{0};size_t writeIndex=0,count=0;
    double clock=0,viewEnd=0,timeWindow=0;int64_t lastHost=-1;
    int lowNote=48,pitchRows=24,selected=-1,dragTarget=-1;float dragStartY=0;
    bool anchored=false,held=false,hostClock=false,dragging=false,selectedSaved=false,bypassed=false;
    humtune::graph::FollowAxes axes;
    Segment dragSegment;Record dragCorrection;
    struct GraphButton : juce::TextButton {
        using juce::TextButton::TextButton;
        juce::Colour accent{0xff39ff1a},panel{0xff19221c},edge{0xff4e5d51},text{0xffdce6dd};
        void paintButton(juce::Graphics& g,bool over,bool down) override {
            const auto b=getLocalBounds().toFloat().reduced(.5f);
            juce::ColourGradient fill(panel.interpolatedWith(juce::Colours::white,.12f),0,b.getY(),panel.darker(.25f),0,b.getBottom(),false);
            g.setGradientFill(fill);g.fillRoundedRectangle(b,3.f);
            if(down){g.setColour(juce::Colours::black.withAlpha(.3f));g.fillRoundedRectangle(b,3.f);}
            const bool active=getToggleState();g.setColour(active||over||hasKeyboardFocus(true)?accent.withAlpha(.8f):edge);g.drawRoundedRectangle(b,3.f,.8f);
            g.setColour(active?accent:text);g.setFont(juce::Font(juce::FontOptions(juce::jmax(8.f,juce::jmin(12.f,getHeight()*.56f))).withStyle("Bold")));
            g.drawFittedText(getButtonText(),getLocalBounds().reduced(2),juce::Justification::centred,1);
        }
    };
    juce::String status;bool statusError=false;uint64_t menuEpoch=0;
    GraphButton holdButton{"HOLD"},liveButton{"LIVE"},undoButton{"UNDO"},redoButton{"REDO"},toolsButton{"EDIT"};
    juce::Colour accent{0xff39ff1a},background{0xff070b09},edge{0xff303a33};
};
