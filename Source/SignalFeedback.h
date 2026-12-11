#pragma once
#include <algorithm>
#include <cmath>
namespace skellytune::feedback {
struct Signal {
    float confidence=0, correction=0, direction=0, locked=0;
    int detected=-1,target=-1;
    void update(float hz,float goal,float cents,float conf,float level,int note,int targetNote,float dt,bool powered) noexcept {
        const bool voiced=powered&&std::isfinite(hz)&&hz>0&&std::isfinite(goal)&&goal>0&&
            std::isfinite(conf)&&conf>.35f&&std::isfinite(level)&&level>.002f;
        const float c=voiced?std::clamp(conf,0.f,1.f):0.f;
        const float a=voiced&&std::isfinite(cents)?std::clamp(std::abs(cents)/100.f,0.f,1.f):0.f;
        const float e=voiced?float(1200.*std::log2(double(goal)/hz)):0.f;
        const float dir=voiced?std::clamp(e/60.f,-1.f,1.f):0.f;
        const float l=voiced&&std::isfinite(cents)?c*(1.f-std::clamp(std::abs(e-cents)/35.f,0.f,1.f)):0.f;
        const auto smooth=[dt](float from,float to){return from+(to-from)*(1.f-std::exp(-std::clamp(dt,0.f,.1f)/.09f));};
        confidence=smooth(confidence,c);correction=smooth(correction,a);direction=smooth(direction,dir);locked=smooth(locked,l);
        detected=voiced&&note>=0?note%12:-1;target=voiced&&targetNote>=0?targetNote%12:-1;
        if(!powered)*this={};
    }
    float runeGain(int bank,float location) const noexcept {
        const auto pos=std::clamp(location,0.f,.9999f);
        if(bank==0){const int pc=int(pos*12.f);return .48f+(pc==detected?.30f*confidence:0.f)+(pc==target?.22f*locked:0.f);}
        return .44f+.34f*confidence*(pos<confidence?1.f:.15f)+.22f*correction;
    }
};
}
