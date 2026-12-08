#pragma once
#include "GraphEditStore.h"
namespace humtune::graph {
struct InspectorPatch {
    static constexpr int fields=6;
    static constexpr std::array<int,fields> minimum{-1,0,-50,-13,30,0},maximum{100,100,50,12,90,100};
    std::array<int,fields> values{};
    std::array<bool,fields> enabled{};
    static int value(const GraphEditStore::Record& r,int field) noexcept {
        switch(field){case 0:return r.speedMs;case 1:return r.strength;case 2:return r.cents;case 3:return r.formant;case 4:return r.contour.vibrato.rateTenths;default:return r.contour.vibrato.depth;}
    }
    bool build(const GraphEditStore::Snapshot& source,GraphEditStore::Snapshot& result) const noexcept {
        if(source.count<1||source.count>GraphEditStore::capacity||!std::any_of(enabled.begin(),enabled.end(),[](bool b){return b;}))return false;
        for(int k=0;k<fields;++k)if(enabled[size_t(k)]&&(values[size_t(k)]<minimum[size_t(k)]||values[size_t(k)]>maximum[size_t(k)]))return false;
        auto next=source;
        for(int i=0;i<next.count;++i){auto& r=next.records[size_t(i)];
            if(enabled[0])r.speedMs=values[0];
            if(enabled[1])r.strength=values[1];
            if(enabled[2])r.cents=values[2];
            if(enabled[3])r.formant=values[3];
            auto& v=r.contour.vibrato;
            if(enabled[4]||(enabled[5]&&(values[5]>0||v.valid()))){
                if(!v.valid()){if(r.endMs-r.startMs<30)return false;v={r.startMs,r.endMs,55,0};}
                if(enabled[4])v.rateTenths=values[4];
                if(enabled[5])v.depth=values[5];
            }
            if(!GraphEditStore::acceptable(r))return false;
        }
        result=next;return true;
    }
};
}
