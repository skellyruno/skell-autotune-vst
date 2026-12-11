#include "../Source/GraphEditStore.h"
#include "../Source/GraphSegmentation.h"
#include "../Source/GraphPaintCache.h"
#include "../Source/GraphInteraction.h"
#include "../Source/GraphInspectorModel.h"
#include "../Source/GraphCapture.h"
#include <cstdlib>
#include <iostream>
#include <vector>
#include <thread>
#include <limits>
#include <memory>
static void need(bool value,const char* message){if(!value){std::cerr<<message<<'\n';std::exit(1);}}
int main(){
    using Store=humtune::GraphEditStore;
    auto storeStorage=std::make_unique<Store>();auto& store=*storeStorage;Store::Snapshot audio;uint64_t rev=~uint64_t{0};
    need(store.read(audio,rev)&&audio.count==0,"empty graph");
    need(store.add({100,500,57}),"initial edit");
    need(store.add({200,400,59}),"overlap replacement");
    need(store.read(audio,rev)&&audio.count==3,"preserve both tails");
    need(audio.targetAt(199.99)==57&&audio.targetAt(200)==59&&audio.targetAt(400)==57,"exclusive edit boundaries");
    need(audio.framesUntilBoundary(199.25,0,128,48000)==36,"fractional clock boundary");
    need(store.undo()&&store.read(audio,rev)&&audio.count==1&&audio.targetAt(300)==57,"undo replacement");
    need(store.redo()&&store.read(audio,rev)&&audio.count==3&&audio.targetAt(300)==59,"redo replacement");
    need(Store::canSplit({200,400,59},230,3)&&!Store::canSplit({200,400,59},229,3)&&
         !Store::canSplit({200,400,59},371,3)&&!Store::canSplit({200,400,59},300,Store::capacity),"split menu eligibility");
    need(store.splitAt(300)&&store.read(audio,rev)&&audio.count==4,"split");
    {const auto snap=store.writerSnapshot();int match=-1;
        for(int i=0;i<snap.count;++i)if(snap.records[size_t(i)].startMs==200)match=i;
        need(match>=0&&Store::joinPartner(snap,match)>=0,"join menu eligibility after split");
        auto conflict=snap;conflict.records[size_t(conflict.count++)]={250,350,62};
        need(Store::joinPartner(conflict,match)<0,"join menu rejects legacy overlap");
        auto different=snap;different.records[size_t(Store::joinPartner(snap,match))].speedMs=50;
        need(Store::joinPartner(different,match)<0,"join menu rejects different settings");
    }
    need(store.joinAt(250)&&store.read(audio,rev)&&audio.count==3,"join");
    need(store.eraseAt(300)&&store.read(audio,rev)&&audio.targetAt(300)==-1,"erase without old hidden edit");
    need(store.undo()&&store.read(audio,rev)&&audio.targetAt(300)==59,"undo erase");
    need(store.add({600,700,60})&&!store.redo(),"new edit invalidates redo");
    auto controlsStorage=std::make_unique<Store>();auto& controls=*controlsStorage;need(controls.add({100,500,57,35,50}),"note settings insert");
    need(controls.add({200,400,59,5,75}),"note settings overlap");
    auto settings=controls.writerSnapshot();
    need(settings.editAt(150).speedMs==35&&settings.editAt(450).strength==50&&settings.editAt(300).speedMs==5,"overlap settings retained");
    need(controls.splitAt(300)&&controls.joinAt(250),"split and join equal settings");
    need(controls.add({400,500,59,10,75})&&!controls.joinAt(250),"join rejects different speed");
    need(controls.undo()&&controls.writerSnapshot().editAt(450).strength==50,"undo restores note settings");
    need(controls.redo()&&controls.writerSnapshot().editAt(450).speedMs==10,"redo restores note settings");
    need(!controls.add({600,700,60,101,50})&&!controls.add({600,700,60,10,-1}),"invalid note settings rejected");
    Store::Snapshot readback;uint64_t readRev=~uint64_t{0};
    need(controls.read(readback,readRev)&&readback.editAt(450).speedMs==10&&readback.editAt(450).strength==75,"coherent published controls");
    auto advancedStorage=std::make_unique<Store>();auto& advanced=*advancedStorage;need(advanced.add({100,500,57,35,50,25,-6}),"fine/formant insert");
    need(advanced.add({200,400,59,5,75,-25,6}),"fine/formant overlap");
    auto advancedState=advanced.writerSnapshot();
    need(advancedState.editAt(150).cents==25&&advancedState.editAt(450).formant==-6&&advancedState.editAt(300).cents==-25,"fine/formant tails");
    need(advanced.splitAt(300)&&advanced.joinAt(250),"advanced split/join");
    need(advanced.add({400,500,59,5,75,-25,9})&&!advanced.joinAt(250),"different formant blocks join");
    need(advanced.undo()&&advanced.writerSnapshot().editAt(450).cents==25,"advanced undo");
    need(advanced.redo()&&advanced.writerSnapshot().editAt(450).formant==9,"advanced redo");
    need(!advanced.add({600,700,60,10,50,51,0})&&!advanced.add({600,700,60,10,50,0,13}),"advanced bounds");
    Store::Snapshot advancedRead;uint64_t advancedRevision=~uint64_t{0};
    need(advanced.read(advancedRead,advancedRevision)&&advancedRead.editAt(450).cents==-25&&advancedRead.editAt(450).formant==9,"advanced publication");
    using Contour=skellytune::classic::NoteContour;
    const Contour model{300,5700,40,100,25};
    auto contoursStorage=std::make_unique<Store>();auto& contours=*contoursStorage;need(contours.add({100,500,57,35,50,25,-6,model}),"contour insert");
    need(contours.add({200,400,59}),"contour overlap");
    need(contours.writerSnapshot().editAt(150).contour==model&&contours.writerSnapshot().editAt(450).contour==model,"contour tails preserve anchor");
    need(contours.splitAt(450)&&contours.joinAt(420),"contour split and join");
    need(contours.add({400,500,57,35,50,25,-6,{300,5700,40,25,100}}),"contour replacement");
    need(contours.undo()&&contours.writerSnapshot().editAt(450).contour==model,"contour undo");
    need(contours.redo()&&contours.writerSnapshot().editAt(450).contour.variation==100,"contour redo");
    need(!contours.add({600,700,60,-1,100,0,-13,{300,5700,40,101,25}}),"contour bounds");
    Store::Snapshot contourRead;uint64_t contourRev=~uint64_t{0};
    need(contours.read(contourRead,contourRev)&&contourRead.editAt(450).contour.variation==100,"contour publication");
    need(std::abs(model.offset(800,5740)-25.)<1.e-9,"independent contour weighting");
    auto groupsStorage=std::make_unique<Store>();auto& groups=*groupsStorage;const Store::Record first{100,200,57,35,50,25,-6,model},second{300,400,59,5,75};
    need(groups.add(first)&&groups.add(second),"group fixture");auto original=groups.writerSnapshot(),updated=original;
    Store::Snapshot subset;subset.count=1;subset.records[0]=first;
    need(!groups.replaceGroup(subset,subset),"no-op subset must not reorder or publish");
    updated.records[0].targetMidi+=2;updated.records[1].targetMidi+=2;
    need(groups.replaceGroup(original,updated),"atomic group apply");
    auto groupState=groups.writerSnapshot();need(groupState.count==2&&groupState.editAt(150).targetMidi==59&&groupState.editAt(350).targetMidi==61&&groupState.editAt(150).contour==model&&groupState.editAt(150).formant==-6,"group preserves settings");
    need(!groups.replaceGroup(original,updated),"stale group rejected");
    {
        auto reset=std::make_unique<Store>();const Store::Record keep{500,600,64};
        reset->restore(updated);need(reset->add(keep),"group reset fixture");
        const auto before=reset->writerSnapshot();
        auto stale=updated;stale.records[1].strength=0;
        need(!reset->eraseGroup(stale)&&reset->writerSnapshot().count==3&&reset->writerSnapshot().editAt(150)==updated.records[0],"stale reset is all-or-nothing");
        auto duplicate=updated;duplicate.records[1]=duplicate.records[0];
        need(!reset->eraseGroup(duplicate),"duplicate reset rejected");
        need(reset->eraseGroup(updated)&&reset->writerSnapshot().count==1&&reset->writerSnapshot().records[0]==keep,"atomic reset retains unrelated correction");
        Store::Snapshot published;uint64_t seen=~uint64_t{0};
        need(reset->read(published,seen)&&published.count==1&&published.records[0]==keep,"reset published coherently");
        need(reset->undo()&&reset->writerSnapshot().count==before.count&&reset->writerSnapshot().records==before.records,"one undo restores all settings and order");
        need(reset->redo()&&reset->writerSnapshot().count==1&&!reset->eraseGroup(updated),"redo and stale repeat");
        Store::Snapshot legacy;legacy.count=2;legacy.records[0]={100,400,57};legacy.records[1]={200,300,59};reset->restore(legacy);
        Store::Snapshot hidden;hidden.count=1;hidden.records[0]=legacy.records[1];
        need(!reset->eraseGroup(hidden)&&reset->writerSnapshot().records==legacy.records,"legacy overlap cannot expose hidden correction");
        need(!reset->eraseGroup({}),"empty reset rejected");
    }
    need(groups.undo()&&groups.writerSnapshot().editAt(150)==first&&groups.writerSnapshot().editAt(350)==second,"one undo restores group");
    auto invalid=updated;invalid.records[1].targetMidi=108;
    need(!groups.replaceGroup(original,invalid)&&groups.writerSnapshot().editAt(150)==first,"invalid last member rolls back first");
    need(groups.redo()&&groups.writerSnapshot().editAt(350).targetMidi==61,"one redo restores group");
    auto mixedStorage=std::make_unique<Store>();auto& mixed=*mixedStorage;need(mixed.add(first),"mixed fixture");
    Store::Snapshot expectedNew,replaceNew;expectedNew.count=replaceNew.count=2;
    expectedNew.records[0]=first;expectedNew.records[1]={300,400,-1};
    replaceNew.records[0]=first;replaceNew.records[0].strength=25;replaceNew.records[1]=second;
    need(mixed.replaceGroup(expectedNew,replaceNew),"atomic mixed saved and detected group");
    need(mixed.writerSnapshot().editAt(150).strength==25&&mixed.writerSnapshot().editAt(350)==second,"mixed commit fields");
    need(mixed.undo()&&mixed.writerSnapshot().count==1&&mixed.writerSnapshot().editAt(150)==first,"mixed undo removes newly pinned notes");
    need(mixed.redo()&&mixed.writerSnapshot().count==2,"mixed redo");
    need(!mixed.replaceGroup(expectedNew,replaceNew),"stale detected selection rejected");
    need(mixed.undo()&&mixed.add({350,450,64}),"concurrent overlapping edit fixture");
    need(!mixed.replaceGroup(expectedNew,replaceNew)&&mixed.writerSnapshot().editAt(150)==first&&mixed.writerSnapshot().editAt(375).targetMidi==64,"mixed overlap rollback");
    Contour drawn;drawn.curve={100,500,{-100,-75,-50,-25,0,25,50,75,100}};
    need(drawn.acceptable()&&drawn.active()&&!drawn.valid()&&drawn.offset(175,5700)==-62.5,"curve without capture trend");
    auto curvesStorage=std::make_unique<Store>();auto& curves=*curvesStorage;need(curves.add({100,500,57,-1,100,0,-13,drawn}),"curve store");
    need(curves.splitAt(300)&&curves.writerSnapshot().editAt(350).contour.curve==drawn.curve,"split preserves curve anchor");
    need(curves.joinAt(200),"join preserves identical curve");
    Store::Snapshot curveRead;uint64_t curveRev=~uint64_t{0};
    need(curves.read(curveRead,curveRev)&&curveRead.editAt(200).contour==drawn,"curve coherent publication");
    auto bad=drawn;bad.curve.cents[3]=201;need(!curves.add({600,700,57,-1,100,0,-13,bad}),"curve bounds");
    need(curves.undo()&&curves.redo(),"curve undo redo");
    Contour generated;generated.vibrato={100,1100,50,50};
    need(generated.acceptable()&&generated.active()&&!generated.valid(),"generated vibrato independent of capture");
    need(std::abs(generated.offset(150,5700)-50.)<1.e-9&&generated.offset(100,5700)==0.&&generated.offset(1100,5700)==0.,"generated depth, clock and fades");
    generated.curve={100,1100,{25,25,25,25,25,25,25,25,25}};
    need(std::abs(generated.offset(150,5700)-75.)<1.e-9,"generated vibrato combines with curve");
    auto vibrationStorage=std::make_unique<Store>();auto& vibration=*vibrationStorage;need(vibration.add({100,1100,57,0,100,0,-13,generated}),"vibrato saved");
    need(vibration.splitAt(500)&&vibration.writerSnapshot().editAt(600).contour==generated,"vibrato split retains original phase");
    need(vibration.joinAt(200)&&vibration.undo()&&vibration.redo(),"vibrato history");
    Store::Snapshot vibRead;uint64_t vibRev=~uint64_t{0};
    need(vibration.read(vibRead,vibRev)&&vibRead.editAt(600).contour==generated,"vibrato atomic snapshot");
    auto invalidVib=generated;invalidVib.vibrato.rateTenths=91;
    need(!vibration.add({1200,1500,57,0,100,0,-13,invalidVib}),"vibrato rate bounds");
    Contour denseContour;denseContour.curve={100,1100,{}};denseContour.curve.points=33;
    for(int i=0;i<33;++i)denseContour.curve.cents[size_t(i)]=i%2?100:-100;
    need(denseContour.acceptable()&&denseContour.curve.at(100)==-100&&denseContour.curve.at(131.25)==100&&denseContour.curve.at(115.625)==0,"dense interpolation");
    {
        humtune::graph::InspectorPatch patch;Store::Snapshot original,next;original.count=2;
        original.records[0]={100,200,57,5,25,10,-6};original.records[1]={300,400,59,75,100,-10,3};
        need(!patch.build(original,next),"empty inspector patch rejected");
        patch.enabled[1]=true;patch.values[1]=47;patch.enabled[4]=true;patch.values[4]=67;
        need(patch.build(original,next)&&next.records[0].strength==47&&next.records[1].strength==47&&next.records[0].speedMs==5&&next.records[1].speedMs==75,"mixed patch preserves unchecked settings");
        need(next.records[0].contour.vibrato.rateTenths==67&&next.records[1].contour.vibrato.start==300,"individual vibrato anchors");
        auto fixture=std::make_unique<Store>();fixture->restore(original);need(fixture->replaceGroup(original,next)&&fixture->undo()&&fixture->writerSnapshot().records[1]==original.records[1],"inspector one transaction undo");
        patch.values[4]=91;need(!patch.build(original,next),"invalid inspector value rejected");
        patch.values[4]=67;original.records[1].endMs=310;need(!patch.build(original,next),"short note rejects group vibrato atomically");
        original.records[1].endMs=400;
        patch={};patch.relative=true;patch.enabled[0]=patch.enabled[1]=patch.enabled[2]=patch.enabled[3]=true;
        patch.values={7,-15,5,-2,0,0};
        need(patch.build(original,next)&&next.records[0].speedMs==12&&next.records[1].speedMs==82&&next.records[0].strength==10&&next.records[1].strength==85&&next.records[0].cents==15&&next.records[1].cents==-5&&next.records[0].formant==-8&&next.records[1].formant==1,"relative mixed settings preserve differences");
        const auto previous=next;patch.values[1]=5;need(!patch.build(original,next)&&next.records[0]==previous.records[0]&&next.records[1]==previous.records[1],"relative range conflict leaves result intact");
        patch.values[1]=-15;original.records[1].speedMs=-1;need(!patch.build(original,next),"relative inherited retune rejected");
        patch.values[0]=0;need(patch.build(original,next)&&next.records[1].speedMs==-1,"relative zero leaves inherited value unchanged");
        patch={};patch.relative=true;patch.enabled[4]=patch.enabled[5]=true;patch.values[4]=10;patch.values[5]=20;
        need(patch.build(original,next)&&next.records[0].contour.vibrato.rateTenths==65&&next.records[1].contour.vibrato.depth==20&&next.records[1].contour.vibrato.start==300,"relative vibrato from defaults with independent anchors");
    }
    // Per-note expression retains each note's own trend model, curve and
    // vibrato. Missing source data or a relative range conflict is atomic.
    {
        using Patch=humtune::graph::InspectorPatch;
        Store::Snapshot source,next;source.count=2;
        source.records[0]={100,500,57,10,80,0,-13,{300,5700,40,25,30}};
        source.records[1]={600,1000,59};
        source.records[1].contour.curve={600,1000,{-10,0,10}};
        source.records[1].contour.vibrato={600,1000,65,20};
        Patch::Models models{};models[1]={800,5900,-60,0,0};
        Patch patch;patch.enabled[6]=patch.enabled[7]=true;patch.values[6]=65;patch.values[7]=45;
        need(!patch.build(source,next),"missing expression trend rejects selection");
        need(patch.build(source,next,&models),"per-note expression with individual anchors");
        need(next.records[0].contour.anchorMs==300&&next.records[0].contour.slopeCentsPerSec==40&&
             next.records[1].contour.anchorMs==800&&next.records[1].contour.slopeCentsPerSec==-60&&
             next.records[1].contour.curve==source.records[1].contour.curve&&next.records[1].contour.vibrato==source.records[1].contour.vibrato&&
             next.records[0].contour.drift==65&&next.records[1].contour.variation==45,"expression preserves anchors and other controls");
        const auto changed=next;
        patch.relative=true;patch.values[6]=10;patch.values[7]=20;
        need(patch.build(source,next,&models)&&next.records[0].contour.drift==35&&next.records[0].contour.variation==50&&
             next.records[1].contour.drift==10&&next.records[1].contour.variation==20,"relative expression preserves differences");
        const auto previous=next;patch.values[7]=80;
        need(!patch.build(source,next,&models)&&next.records[0]==previous.records[0]&&next.records[1]==previous.records[1],"expression conflict rolls back");
        patch.values[6]=patch.values[7]=0;
        need(patch.build(source,next)&&next.records[0]==source.records[0]&&next.records[1]==source.records[1],"zero relative expression does not invent a trend");
        auto fixture=std::make_unique<Store>();fixture->restore(source);
        need(fixture->replaceGroup(source,changed)&&fixture->undo()&&fixture->writerSnapshot().records[0]==source.records[0]&&fixture->writerSnapshot().records[1]==source.records[1],"expression group undo");
    }
    auto denseStorage=std::make_unique<Store>();auto& denseStore=*denseStorage;
    need(denseStore.add({100,1100,57,0,100,0,-13,denseContour}),"dense store");
    Store::Snapshot denseRead;uint64_t denseRevision=~uint64_t{0};
    need(denseStore.read(denseRead,denseRevision)&&denseRead.editAt(500).contour==denseContour,"packed dense snapshot exact");
    need(denseStore.splitAt(500)&&denseStore.writerSnapshot().editAt(600).contour==denseContour&&denseStore.joinAt(200),"dense curve phase and anchor survive split/join");
    auto malformed=denseContour;malformed.curve.points=32;need(!malformed.acceptable(),"invalid point count rejected");
    auto unused=drawn;unused.curve.cents[10]=20;need(!unused.acceptable(),"unused legacy knots rejected");
    auto fullStorage=std::make_unique<Store>();auto& full=*fullStorage;for(int i=0;i<Store::capacity;++i)need(full.add({i*100,i*100+50,60}),"fill graph");
    need(!full.add({Store::capacity*100,Store::capacity*100+50,61})&&full.writerSnapshot().count==Store::capacity,"no eviction");
    need(full.add({0,50,62})&&full.writerSnapshot().count==Store::capacity,"replace at capacity");
    Store::Snapshot fullExpected,fullNext;fullExpected.count=fullNext.count=2;fullExpected.records[0]=full.writerSnapshot().editAt(25);fullExpected.records[1]={Store::capacity*100,Store::capacity*100+50,-1};fullNext.records[0]=fullExpected.records[0];fullNext.records[0].strength=25;fullNext.records[1]={Store::capacity*100,Store::capacity*100+50,60};
    need(!full.replaceGroup(fullExpected,fullNext)&&full.writerSnapshot().editAt(25).strength==100,"mixed capacity failure rolls back existing change");
    // Legacy overlapping states retain newest-wins precedence and load without undo history.
    Store::Snapshot old;old.count=2;old.records[0]={100,500,57};old.records[1]={200,400,59};store.restore(old);
    need(!store.undo()&&store.read(audio,rev)&&audio.targetAt(300)==59,"legacy restore");
    // The optimized callback cursor must agree exactly with the old scanner
    // at fractional host clocks, overlapping legacy records and seek jumps.
    {
        Store::PlaybackCursor cursor;auto snapshot=full.writerSnapshot();
        for(int rate:{44100,48000,96000,192000})for(int block:{1,32,127,512}){
            cursor.invalidate();
            for(double base:{0.,49.999,50.,99.99,999.95,9500.,400.,10000.}){
                for(int offset=0;offset<block;){const double stamp=base+offset*1000./rate;
                    need(cursor.resolve(snapshot,stamp)==snapshot.editAt(stamp),"cursor record parity");
                    const int n=cursor.framesUntilBoundary(base,offset,block-offset,rate);
                    need(n==snapshot.framesUntilBoundary(base,offset,block-offset,rate),"cursor boundary parity");offset+=n;}
            }
            cursor.invalidate();
            for(double base:{99.99,100.,199.99,200.,399.99,400.,499.99,500.,200.,-1.}){
                need(cursor.resolve(old,base)==old.editAt(base),"legacy overlap cursor parity");
                need(cursor.framesUntilBoundary(base,0,block,rate)==old.framesUntilBoundary(base,0,block,rate),"legacy boundary parity");
            }
        }
        cursor.invalidate();need(cursor.resolve(snapshot,25).targetMidi==62,"full snapshot cursor");
        cursor.invalidate();need(cursor.resolve(old,25).targetMidi==-1,"new revision invalidates cursor");
        static_assert(Store::capacity==192);
    }
    // Hammer whole-state publication: an audio reader must never see a torn transaction.
    auto concurrentStorage=std::make_unique<Store>();auto& concurrent=*concurrentStorage;Store::Snapshot a,b;a.count=b.count=2;a.records[0]={100,200,57,5,25,0,-13,{150,5700,40,100,25}};a.records[1]={200,300,57,5,25,0,-13,{150,5700,40,100,25}};b.records[0]={100,200,59,75,100,0,-13,{250,5900,-40,0,100}};b.records[1]={200,300,59,75,100,0,-13,{250,5900,-40,0,100}};
    for(int j=0;j<2;++j){a.records[size_t(j)].contour.curve=denseContour.curve;b.records[size_t(j)].contour.curve=denseContour.curve;
        for(auto& k:b.records[size_t(j)].contour.curve.cents)k=-k;}
    concurrent.restore(a);std::atomic<bool> done=false;std::thread writer([&]{for(int i=0;i<10000;++i)concurrent.restore(i%2?a:b);done=true;});
    Store::Snapshot stable;uint64_t seen=~uint64_t{0};int reads=0;do{if(concurrent.read(stable,seen)){need(stable.count==2&&stable.targetAt(150)==stable.targetAt(250)&&stable.editAt(150).speedMs==stable.editAt(250).speedMs&&stable.editAt(150).strength==stable.editAt(250).strength&&stable.editAt(150).contour==stable.editAt(250).contour&&stable.editAt(150).contour.centerCents==100*stable.targetAt(150)&&stable.editAt(150).contour.curve==(stable.targetAt(150)==57?a.records[0].contour.curve:b.records[0].contour.curve)&&((stable.targetAt(150)==57&&stable.editAt(150).speedMs==5&&stable.editAt(150).strength==25)||(stable.targetAt(150)==59&&stable.editAt(150).speedMs==75&&stable.editAt(150).strength==100)),"torn graph transaction");++reads;}}while(!done.load());writer.join();need(reads>0||concurrent.read(stable,seen),"snapshot unavailable");
    struct Frame{double time;float pitch;};
    std::vector<Frame> frames{{.02,60},{.04,60.2f},{.06,61.1f},{.08,60.1f},{.10,-1},{.12,60.2f},{.14,62},{.16,62.1f},{.18,62},{.20,62.1f},{.24,-1},{.28,-1},{.32,64},{.34,64}};
    auto seg=humtune::graph::segment<32>(frames.size(),[&](size_t i){return frames[i];});
    need(seg.second==3,"segmentation fragmented by outlier/dropout");need(seg.first[0].note==60&&seg.first[1].note==62&&seg.first[2].note==64,"segmentation pitch labels");
    need(seg.first[0].end==seg.first[1].start&&seg.first[1].end<seg.first[2].start,"segmentation boundaries/gap");
    std::vector<Frame> softStep;for(int i=0;i<40;++i)softStep.push_back({.015*i,i<12?60.f:60.62f});
    const auto stepNotes=humtune::graph::segment<32>(softStep.size(),[&](size_t i){return softStep[i];});
    need(stepNotes.second==2&&stepNotes.first[1].note==61,"sustained crossing inside hysteresis must separate");
    std::vector<Frame> vibrato;for(int i=0;i<120;++i)vibrato.push_back({.015*i,60.f+.66f*float(std::sin(6.28318530718*5.*.015*i))});
    const auto vibratoNotes=humtune::graph::segment<32>(vibrato.size(),[&](size_t i){return vibrato[i];});
    need(vibratoNotes.second==1&&vibratoNotes.first[0].note==60,"vibrato must not fragment into short notes");
    for(double hz:{4.,5.,6.,7.}){
        std::vector<Frame> wide;for(int i=0;i<160;++i)wide.push_back({.015*i,60.f+.85f*float(std::sin(6.28318530718*hz*.015*i))});
        const auto notes=humtune::graph::segment<32>(wide.size(),[&](size_t i){return wide[i];});
        need(notes.second==1&&notes.first[0].note==60,"wide vibrato must remain one editable note");
    }
    std::vector<Frame> semitone;for(int i=0;i<40;++i)semitone.push_back({.015*i,i<12?60.f:61.f});
    const auto semitoneNotes=humtune::graph::segment<32>(semitone.size(),[&](size_t i){return semitone[i];});
    need(semitoneNotes.second==2&&semitoneNotes.first[1].note==61&&std::abs(semitoneNotes.first[1].start-.1725)<1.e-9,"true adjacent step preserves boundary");
    // Capture's first observation within a 15ms bucket may be irregular.
    // Missing buckets must not stretch the edge of either editable note.
    {
        std::vector<Frame> sparse{{1.001,60},{1.029,60},{1.031,60},{1.046,60},
                                  {1.137,64},{1.151,64},{1.179,64},{1.181,64}};
        auto at=[&](size_t i){return sparse[i];};
        humtune::graph::PaintCache<32> actual{.015};
        const auto& notes=actual.segments(sparse.size(),at);
        need(notes.second==2,"sparse capture separates notes");
        need(std::abs(notes.first[0].start-.9935)<1.e-9&&
             std::abs(notes.first[0].end-1.0535)<1.e-9&&
             std::abs(notes.first[1].start-1.1295)<1.e-9&&
             std::abs(notes.first[1].end-1.1885)<1.e-9,"fixed capture cadence retains accurate boundaries");
        const auto previous=humtune::graph::segment<32>(sparse.size(),at);
        need(std::abs(previous.first[0].start-notes.first[0].start)>.001,"fixture distinguishes adaptive cadence");
        actual.invalidate();sparse[4].time=1.247;
        sparse[5].time=1.261;sparse[6].time=1.289;sparse[7].time=1.291;
        const auto& afterSeek=actual.segments(sparse.size(),at);
        need(afterSeek.second==2&&std::abs(afterSeek.first[0].end-1.0535)<1.e-9&&
             std::abs(afterSeek.first[1].start-1.2395)<1.e-9,"capture cadence survives seeks");
    }
    // A repeated syllable with measured silence is not one sustained note.
    // High-energy unvoiced frames are ambiguous detector dropouts, not silence.
    struct LeveledFrame{double time;float pitch,level;};
    for(int gap:{1,2,3,4})for(bool quiet:{false,true}){
        std::vector<LeveledFrame> phrase;
        for(int i=0;i<16+gap;++i){const bool missing=i>=8&&i<8+gap;
            phrase.push_back({.015*i,missing?-1.f:60.f,missing?(quiet?.001f:.1f):.2f});}
        auto notes=humtune::graph::segment<32>(phrase.size(),[&](size_t i){return phrase[i];});
        const bool split=(quiet&&gap>=3)||gap>=4;
        need(notes.second==(split?2u:1u),"repeated syllable silence vs detector dropout");
        if(split)need(notes.first[0].note==60&&notes.first[1].note==60&&
                      std::abs(notes.first[0].end-.1125)<1.e-8&&
                      std::abs(notes.first[1].start-(8+gap)*.015+.0075)<1.e-8,
                      "rearticulation retains measured gap boundaries");
    }
    humtune::graph::Capture capture;std::vector<humtune::graph::Capture::Frame> history;uint64_t cursor=~uint64_t{0};
    capture.push(1000,220,220,0,.95f,440,.2f);capture.push(1015,247,247,0,.95f,440,.2f);
    capture.push(2000,330,330,0,.95f,440,.2f);capture.push(1000,440,440,0,.95f,440,.2f);
    need(capture.read(history,cursor)&&history.size()==3&&history[0].ms==1000&&std::abs(history[0].pitch-69)<.001f,"rewind replaces bucket, preserves other notes");
    need(!capture.read(history,cursor),"unchanged capture revision");
    capture.clear();need(capture.read(history,cursor)&&history.empty(),"capture clear does not retain stale data");
    capture.push(1000,220,220,0,.95f,440,.2f);capture.push(1000+humtune::graph::Capture::capacity*humtune::graph::Capture::bucketMs,440,440,0,.95f,440,.2f);
    need(capture.read(history,cursor)&&history.size()==1&&history[0].pitch==69,"bounded capture wrap");
    capture.clear();need(capture.read(history,cursor)&&history.empty(),"clear for onset regression");
    capture.push(0,0,0,0,0,440,0);
    capture.push(3,440,440,0,.95f,440,.2f);
    need(capture.read(history,cursor)&&history.size()==1&&history[0].pitch==69,"voiced onset after unvoiced first observation in bucket");
    capture.push(4,220,220,0,.95f,440,.2f);
    need(!capture.read(history,cursor),"retain first valid observation in a continuous bucket");
    capture.push(1,220,220,0,.95f,440,.2f);
    need(capture.read(history,cursor)&&history.size()==1&&history[0].pitch==57,"backward seek inside same bucket replaces old observation");
    capture.push(15,440,std::numeric_limits<float>::max(),0,.95f,440,.2f);
    need(capture.read(history,cursor)&&history.size()==2&&history[1].target==-1,"out-of-range target cannot enter graph");
    capture.clear();capture.push(0,0,0,0,0,440,.4f);capture.push(2,0,0,0,0,440,.8f);
    need(capture.read(history,cursor)&&history.size()==1&&history[0].pitch<0&&history[0].level==.8f,"unvoiced peak retained");
    capture.push(3,440,440,0,.95f,440,.2f);capture.push(4,220,220,0,.95f,440,.95f);
    need(capture.read(history,cursor)&&history[0].pitch==69&&history[0].level==.95f,"voiced peak update preserves pitch");
    capture.push(5,220,220,0,.95f,440,.1f);need(!capture.read(history,cursor),"lower peak no publication");
    capture.push(1,220,220,0,.95f,440,.1f);
    need(capture.read(history,cursor)&&history[0].pitch==57&&history[0].level==.1f,"rewind resets bucket peak");
    capture.push(15,0,0,0,0,440,std::numeric_limits<float>::infinity());
    need(capture.read(history,cursor)&&history.back().level==0.f,"nonfinite peak sanitized");
    {
        using namespace humtune::graph;
        const auto range=overviewRange(10.,19.985);
        need(range.valid()&&std::abs(range.end-20.)<1.e-9,"overview time range");
        need(range.centeredEnd(0.,3.)==13.&&range.centeredEnd(.5,3.)==16.5&&range.centeredEnd(1.,3.)==20.,"overview navigation bounds");
        need(range.fraction(5.)==0.&&range.fraction(21.)==1.,"overview viewport clipped");
        struct LevelFrame{double time;float level;};
        std::array<LevelFrame,5> levels{{{10.,.1f},{10.2,.9f},{15.,.3f},{19.9,.5f},{21.,1.f}}};
        OverviewBins<10> bins;bins.rebuild(levels.size(),[&](size_t i){return levels[i];},range,10);
        need(bins.columns==10&&bins.peaks[0]==.9f&&bins.peaks[1]==0.f&&bins.peaks[5]==.3f&&bins.peaks[9]==.5f,"overview max pooling and gaps");
        bins.rebuild(0,[&](size_t i){return levels[i];},range,100);need(bins.columns==10&&bins.peaks[0]==0.f,"bounded overview cache resets");
    }
    // Full sequential, single-wrap and sparse multi-wrap snapshots must
    // always stay strictly chronological and preserve every stored bucket.
    for(int mode=0;mode<3;++mode){
        capture.clear();
        for(int i=0;i<int(humtune::graph::Capture::capacity);++i){
            const auto bucket=mode==0?i:mode==1?i+3000:i+(i%3)*int(humtune::graph::Capture::capacity);
            capture.push(int64_t(bucket)*15+1,220,220,0,.95f,440,.2f);
        }
        need(capture.read(history,cursor)&&history.size()==humtune::graph::Capture::capacity,"full history retained");
        for(size_t i=1;i<history.size();++i)need(history[i-1].ms<history[i].ms,"capture chronological order");
    }
    // Sparse far-away pages, generation reset and first-write publication.
    capture.clear();need(capture.read(history,cursor)&&history.empty(),"clear sparse pages");
    for(int64_t ms:{1,122881,245746})capture.push(ms,220,220,0,.95f,440,.2f);
    need(capture.read(history,cursor)&&history.size()==3&&history.back().ms==245746,"sparse pages visible over four minutes");
    capture.clear();capture.push(245746,440,440,0,.95f,440,.3f);
    need(capture.read(history,cursor)&&history.size()==1&&history[0].pitch==69,"new epoch ignores old pages");
    humtune::graph::PaintCache<1024> paintCache;
    std::vector<Frame> longHistory;
    for(int i=0;i<8192;++i)longHistory.push_back({.015*i,i%43==0?-1.f:float(55+(i/12)%17)+.1f*std::sin(i*.21f)});
    const auto at=[&](size_t i){return longHistory[i];};
    const auto compareCache=[&](){
        const auto expected=humtune::graph::segment<1024>(longHistory.size(),at);
        const auto& actual=paintCache.segments(longHistory.size(),at);
        need(expected.second==actual.second,"cached segment count");
        for(size_t i=0;i<expected.second;++i){auto a=expected.first[i],b=actual.first[i];
            need(a.start==b.start&&a.end==b.end&&a.note==b.note&&a.frames==b.frames,"cached segment parity");}
        size_t voiced=0;for(const auto& x:longHistory)voiced+=x.pitch>=0;
        need(voiced==paintCache.voicedSamples(longHistory.size(),at),"cached voiced count");
    };
    compareCache();compareCache();
    for(int i=0;i<4000;++i){const double end=.031*i,window=1.+(i%30);size_t expected=0;
        while(expected<longHistory.size()&&end-longHistory[expected].time>window)++expected;
        need(expected==humtune::graph::firstVisible(longHistory.size(),at,end,window),"visible history range");}
    longHistory.erase(longHistory.begin(),longHistory.begin()+500);paintCache.invalidate();compareCache();
    longHistory.clear();paintCache.invalidate();compareCache();
    // Two confirmed observations per note is the maximum segmentation
    // density. The former 1024-note cache silently discarded later notes.
    humtune::graph::PaintCache<humtune::graph::Capture::capacity/2> dense;
    std::vector<Frame> denseFrames;
    for(size_t i=0;i<humtune::graph::Capture::capacity;++i)
        denseFrames.push_back({.015*i,float(60+2*((i/2)%2))});
    const auto& notes=dense.segments(denseFrames.size(),[&](size_t i){return denseFrames[i];});
    need(notes.second==denseFrames.size()/2&&notes.first[notes.second-1].end>humtune::graph::Capture::windowSeconds-.08,"retain entire dense note history");
    for(int i=0;i<5000;++i){const double start=.025*i;size_t expected=0;
        while(expected<notes.second&&notes.first[expected].end<start)++expected;
        need(expected==humtune::graph::firstIntersecting(notes,start),"visible segment lookup parity");}
    using namespace humtune::graph;
    FollowAxes axes;axes.panPitch();need(axes.time&&!axes.pitch,"pitch pan must preserve timeline follow");
    axes.hold();need(!axes.time&&!axes.pitch,"hold preserves manual pitch");axes.live();need(axes.time&&axes.pitch,"live restores both axes");
    const auto pitch=zoomPitch({48,24},6,.5);
    need(pitch.low==57&&pitch.rows==6,"pitch zoom anchored to center");
    need(zoomPitch(pitch,24,.5).low==48,"pitch zoom round trip");
    const auto top=zoomPitch({120,8},48,1.);need(top.low==80&&top.rows==48,"pitch zoom upper MIDI bound");
    const auto bottom=zoomPitch({0,8},48,0.);need(bottom.low==0&&bottom.rows==48,"pitch zoom lower MIDI bound");
    need(zoomPitch({48,24},1,.5).rows==6&&zoomPitch({48,24},100,.5).rows==48,"pitch zoom range limits");
    need(zoomPitch({48,24},6,std::numeric_limits<double>::quiet_NaN()).rows==24,"pitch zoom invalid anchor");
    need(pointerTime(0,0,100,1.,3.)==-2.,"negative blank timeline must not hit note zero");
    need(pointerTime(50,0,100,10.,4.)==8.,"pointer time maps viewport");
    need(boundedEnd(-5.,10.,20.,3.)==13.&&boundedEnd(50.,10.,20.,3.)==20.,"pan clamps to captured extent");
    need(boundedEnd(0.,10.,11.,3.)==11.,"short history has valid pan bound");
    // Trace clipping needs both bracketing observations, unlike selection and
    // inspector queries which must remain strictly inside their interval.
    std::vector<Frame> traceFrames{{0.,60.f},{.02,61.f},{.04,62.f},{.06,63.f},{.08,64.f}};
    auto traceAt=[&](size_t i){return traceFrames[i];};
    auto span=traceSpan(traceFrames.size(),traceAt,.055,.030);
    need(span.begin==1&&span.end==4,"trace includes viewport neighbors");
    span=traceSpan(traceFrames.size(),traceAt,.04,.02);
    need(span.begin==0&&span.end==4,"trace exact boundary neighbors");
    span=traceSpan(traceFrames.size(),traceAt,.035,.005);
    need(span.begin==1&&span.end==3,"trace crosses a viewport with no interior observation");
    need(traceSpan(traceFrames.size(),traceAt,.3,.1).end==0,"no trace after history");
    need(traceSpan(traceFrames.size(),traceAt,-.1,.1).end==0,"no trace before history");
    need(traceSpan(traceFrames.size(),traceAt,.04,0.).end==0,"invalid trace window");
    for(int i=0;i<500;++i){const double end=.0002*i-.01,window=.001*(1+i%40),start=end-window;
        size_t first=0,last=0;while(first<traceFrames.size()&&traceFrames[first].time<start)++first;
        while(last<traceFrames.size()&&traceFrames[last].time<=end)++last;
        const auto r=traceSpan(traceFrames.size(),traceAt,end,window);
        if(first==traceFrames.size()||last==0)need(r.end==0,"outside trace span");
        else need(r.begin==(first?first-1:0)&&r.end==std::min(last+1,traceFrames.size()),"trace span linear parity");
    }

    std::pair<std::array<Segment,4>,size_t> boundary{};boundary.second=3;
    boundary.first[0]={0.,.1,60,6};boundary.first[1]={.1,.2,61,6};boundary.first[2]={.22,.3,62,5};
    need(noteHit(boundary,.105,60)==1,"actual interval outranks adjacent tolerance");
    need(noteHit(boundary,.1,60)==1,"exclusive boundary belongs to next interval");
    need(noteHit(boundary,.21,62)==2,"gap hit chooses closest pitch");
    need(noteHit(boundary,.5,62)==-1&&noteHit(boundary,-.001,60)==-1,"empty space cannot select note");
    std::array<Store::Record,2> legacyNotes{{{100,500,57},{200,400,59}}};
    auto recordAt=[&](int i){return legacyNotes[size_t(i)];};
    need(savedHit(2,recordAt,300,57)==-1,"hidden legacy note cannot steal edit");
    need(savedHit(2,recordAt,300,59)==1&&savedHit(2,recordAt,400,57)==0,"visible saved note matches audio precedence");
    std::vector<Frame> inspector{{0.,59.f},{.02,60.f},{.04,60.5f},{.06,-1.f},{.08,61.f},{.10,75.f}};
    const auto stats=noteStats(inspector.size(),[&](size_t i){return inspector[i];},.02,.10);
    need(stats.frames==3&&std::abs(stats.center-60.5)<1.e-9&&std::abs(stats.spreadCents-std::sqrt(1./6.)*100.)<1.e-9,"note inspector interval and measured spread");
    need(noteStats(inspector.size(),[&](size_t i){return inspector[i];},.05,.07).frames==0,"unvoiced inspector interval");
    std::vector<Frame> linear;for(int i=0;i<=20;++i)linear.push_back({.02*i,60.f+.025f*i});
    const auto trend=noteStats(linear.size(),[&](size_t i){return linear[i];},0.,.401);
    need(trend.trendValid&&std::abs(trend.driftCents-50.)<.001&&trend.residualCents<.001,"linear drift versus residual");
    need(!stats.trendValid,"short note cannot estimate trend");
    need(trend.contour.valid()&&trend.contour.anchorMs==200&&trend.contour.centerCents==6025&&trend.contour.slopeCentsPerSec==125,"fitted contour model");
    std::vector<Frame> sparseTrend{{0.,60.f},{1.,60.f},{2.,60.f},{3.,60.f},{4.,60.f}};
    need(!noteStats(sparseTrend.size(),[&](size_t i){return sparseTrend[i];},0.,4.1).contour.valid(),"sparse capture cannot create contour");
    const auto focus=focusWindow(10.,10.2,0.,30.);
    need(focus.seconds==.5&&std::abs(focus.end-10.35)<1.e-9,"focus short note with context");
    const auto fit=focusWindow(0.,Capture::windowSeconds,0.,Capture::windowSeconds);
    need(fit.seconds==Capture::maxViewSeconds&&fit.end==Capture::windowSeconds,"fit bounded capture history");
    const auto sparse=focusWindow(0.,600.,0.,600.);
    need(sparse.seconds==Capture::maxViewSeconds&&sparse.end==600.,"fit recent portion of sparse capture");
    std::cout<<"PASS note statistics, focused navigation and full capture fit\n";
    std::cout<<"PASS independent navigation, exact hit priority and legacy overlap targeting\n";
    std::cout<<"PASS dense history and visible segment lookup\n";
    std::cout<<"PASS graph overlap, history, capacity, split/join, precise boundary, legacy restore, concurrent publication, robust note segmentation\n";
}
