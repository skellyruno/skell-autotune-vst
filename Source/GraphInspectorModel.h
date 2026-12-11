#pragma once
#include "GraphEditStore.h"
namespace humtune::graph {
struct InspectorPatch {
    static constexpr int fields=8;
    using Models=std::array<skellytune::classic::NoteContour,GraphEditStore::capacity>;
    static constexpr std::array<int,fields> minimum{-1,0,-50,-13,30,0,0,0},maximum{100,100,50,12,90,100,100,100};
    bool relative=false;
    std::array<int,fields> values{};
    std::array<bool,fields> enabled{};
    static int value(const GraphEditStore::Record& r,int field) noexcept {
        switch(field){case 0:return r.speedMs;case 1:return r.strength;case 2:return r.cents;case 3:return r.formant;case 4:return r.contour.vibrato.rateTenths;case 5:return r.contour.vibrato.depth;case 6:return r.contour.drift;case 7:return r.contour.variation;default:return 0;}
    }
    static constexpr int deltaLimit(int field) noexcept{return maximum[size_t(field)]-minimum[size_t(field)]-((field==0||field==3)?1:0);}
    bool build(const GraphEditStore::Snapshot& source,GraphEditStore::Snapshot& result,const Models* measured=nullptr) const noexcept {
        if(source.count<1||source.count>GraphEditStore::capacity||!std::any_of(enabled.begin(),enabled.end(),[](bool b){return b;}))return false;
        for(int k=0;k<fields;++k)if(enabled[size_t(k)]){
            const auto v=values[size_t(k)];
            if(relative?(v< -deltaLimit(k)||v>deltaLimit(k)):(v<minimum[size_t(k)]||v>maximum[size_t(k)]))return false;
        }
        auto next=source;
        for(int i=0;i<next.count;++i){auto& r=next.records[size_t(i)];
            if(!GraphEditStore::acceptable(r))return false;
            // Relative editing must preserve differences, not clamp notes
            // independently or silently replace inherited global settings.
            auto requested=values;
            if(relative)for(int k=0;k<fields;++k)if(enabled[size_t(k)]){
                const int current=value(r,k);
                if(values[size_t(k)]==0){requested[size_t(k)]=current;continue;}
                if((k==0||k==3)&&current==minimum[size_t(k)])return false;
                const int lo=minimum[size_t(k)]+((k==0||k==3)?1:0);
                const int v=current+values[size_t(k)];
                if(v<lo||v>maximum[size_t(k)])return false;
                requested[size_t(k)]=v;
            }
            if(enabled[0])r.speedMs=requested[0];
            if(enabled[1])r.strength=requested[1];
            if(enabled[2])r.cents=requested[2];
            if(enabled[3])r.formant=requested[3];
            auto& v=r.contour.vibrato;
            if((enabled[4]&&(!relative||values[4]!=0))||(enabled[5]&&(requested[5]>0||v.valid()))){
                if(!v.valid()){if(r.endMs-r.startMs<30)return false;v={r.startMs,r.endMs,55,0};}
                if(enabled[4])v.rateTenths=requested[4];
                if(enabled[5])v.depth=requested[5];
            }
            // Install a measured trend only if expression retention actually
            // requires it. Keep the saved trend, curve and vibrato anchors.
            if(enabled[6]||enabled[7]){
                const int drift=enabled[6]?requested[6]:r.contour.drift;
                const int variation=enabled[7]?requested[7]:r.contour.variation;
                if((drift||variation)&&!r.contour.valid()){
                    if(!measured||!(*measured)[size_t(i)].valid())return false;
                    const auto curve=r.contour.curve;const auto vibrato=r.contour.vibrato;
                    r.contour=(*measured)[size_t(i)];
                    r.contour.curve=curve;r.contour.vibrato=vibrato;
                }
                r.contour.drift=drift;r.contour.variation=variation;
            }
            if(!GraphEditStore::acceptable(r))return false;
        }
        result=next;return true;
    }
};
}
