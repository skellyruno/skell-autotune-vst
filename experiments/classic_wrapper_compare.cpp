// Offline exact-source A/B. Generate ClassicEngine.reference.h from the
// baseline commit (rename only the class); see OG_WRAPPER_CPU_20261210.md.
#include "ClassicEngine.reference.h"
#include "../Source/ClassicEngine.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <vector>

struct Sample {float l,r;};
struct Result {
    std::vector<Sample> audio;
    std::vector<float> telemetry;
    std::vector<humtune::graph::Capture::Frame> capture;
    double elapsedUs=0.;
    int latency=0;
};

template<class Engine>
Result render(int rate,int block,bool stereo,const std::vector<Sample>& input,bool automate){
    auto e=std::make_unique<Engine>();
    e->prepare(rate,block);
    Result result;result.latency=e->getLatencySamples();result.audio=input;
    result.telemetry.reserve((input.size()/block+1)*5);
    std::vector<float> l(block),r(block);
    humtune::graph::Capture capture;
    int previousStage=-1;
    for(size_t off=0;off<input.size();off+=block){
        const int count=int(std::min(size_t(block),input.size()-off));
        const int stage=int(off*8/input.size());
        for(int i=0;i<count;++i){l[i]=input[off+i].l;r[i]=input[off+i].r;}
        if(stage!=previousStage){
            previousStage=stage;
            e->setRootNote(stage%2?9:7);e->setRetuneSpeed(.13f);
            e->setWideFormantSemitones(automate?float(stage%3==0?12:stage%3==1?-12:0):12.f);
            e->setReferenceFreq(440.f+stage*.4f);e->setFlexTune(.35f);e->setHumanize(.6f);
            if(automate){
                e->setEnabled(stage!=4);
                if(stage==3)e->setCustomScale({});else e->clearCustomScale();
                skellytune::classic::NoteContour contour;
                if(stage==6)contour.curve={375,438,{-100,-75,-50,-25,0,25,50,75,100}};
                e->setManualCorrection(stage==6?57:-1,17,83,13,stage==6?6:-13,contour);
            }
        }
        float* q[]={l.data(),r.data()};
        const double stamp=off*1000./rate;
        capture.beginBlock(stamp,count,rate,true);
        const auto start=std::chrono::steady_clock::now();
        e->process(q,stereo?2:1,count,&capture,stamp);
        result.elapsedUs+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        for(int i=0;i<count;++i)result.audio[off+i]={l[i],r[i]};
        result.telemetry.insert(result.telemetry.end(),{e->getDetectedHz(),e->getTargetHz(),e->getConfidence(),e->getCorrectionCents(),float(e->getTargetMidiNote())});
    }
    uint64_t revision=~uint64_t{0};capture.read(result.capture,revision);
    return result;
}

bool identical(const Result& a,const Result& b){
    if(a.latency!=b.latency||a.telemetry!=b.telemetry||a.capture.size()!=b.capture.size()||a.audio.size()!=b.audio.size())return false;
    for(size_t i=0;i<a.audio.size();++i)
        if(std::memcmp(&a.audio[i].l,&b.audio[i].l,sizeof(float))||std::memcmp(&a.audio[i].r,&b.audio[i].r,sizeof(float)))return false;
    for(size_t i=0;i<a.capture.size();++i){const auto& x=a.capture[i];const auto& y=b.capture[i];
        if(x.ms!=y.ms||x.pitch!=y.pitch||x.target!=y.target||x.cents!=y.cents||x.level!=y.level)return false;
    }
    return true;
}

int main(){
    std::cout<<"rate,stereo,repeat,baseline_us,candidate_us\n";
    for(int rate:{44100,48000,96000,192000})for(int block:{1,32,127,512})for(bool stereo:{false,true}){
        std::vector<Sample> input(rate/2);double phase=0.;
        for(size_t i=0;i<input.size();++i){
            const double time=double(i)/rate;
            phase+=6.283185307179586*(110.+(i>input.size()/2?110:0)+8*std::sin(time*20))/rate;
            const float a=.2f*std::sin(phase)+.03f*std::sin(3*phase);
            input[i]={a,float(.7*a+.02*std::sin(7*phase))};
        }
        const auto a=render<humtune::ClassicEngineReference>(rate,block,stereo,input,true);
        const auto b=render<humtune::ClassicEngine>(rate,block,stereo,input,true);
        if(!identical(a,b)){std::cerr<<"FAIL "<<rate<<','<<block<<','<<stereo<<'\n';return 1;}
        if(block==32)for(int rep=0;rep<5;++rep){
            Result x,y;
            if(rep%2==0){x=render<humtune::ClassicEngineReference>(rate,block,stereo,input,false);y=render<humtune::ClassicEngine>(rate,block,stereo,input,false);}
            else {y=render<humtune::ClassicEngine>(rate,block,stereo,input,false);x=render<humtune::ClassicEngineReference>(rate,block,stereo,input,false);}
            if(!identical(x,y)){std::cerr<<"FAIL benchmark parity\n";return 2;}
            std::cout<<rate<<','<<stereo<<','<<rep<<','<<x.elapsedUs<<','<<y.elapsedUs<<'\n';
        }
    }
    std::cerr<<"PASS exact audio, telemetry, capture and PDC across 32 rate/block/channel combinations\n";
}
