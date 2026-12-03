#pragma once
#include <JuceHeader.h>
#include "Rig3D.h"
#if defined(SKELLYTUNE_HAS_3D_RIG)
#include "SkellyTuneRig3DAssets.h"
#endif

namespace skellytune::visual {
// Separate opt-in renderer. Existing high-quality nine-stage baked atlas
// remains the default; this path must pass native visual/performance review.
class Rig3DArtwork {
public:
    bool available() const {
#if defined(SKELLYTUNE_HAS_3D_RIG)
        return models().valid;
#else
        return false;
#endif
    }
    const juce::Image& render(float h,float activity,double phase,bool reduced) {
#if defined(SKELLYTUNE_HAS_3D_RIG)
        const auto& data=models();if(!data.valid)return image;
        h=juce::jlimit(0.f,1.f,h);activity=juce::jlimit(0.f,1.f,activity);
        const int key=juce::roundToInt(h*64.f);
        if (reduced && lastReduced && key==lastKey && lastActivity==activity && image.isValid()) return image;
        lastReduced=reduced;lastKey=key;lastActivity=activity;
        const int lo=juce::jmin(2,key/32),amount=key-lo*32;
        if(!first.render(data.model[lo],activity,h,phase,reduced))return image;
        const bool blend=amount>0;
        if(blend&&!second.render(data.model[lo+1],activity,h,phase,reduced))return image;
        if(!image.isValid())image=juce::Image(juce::Image::ARGB,first.size(),first.size(),true);
        juce::Image::BitmapData out(image,juce::Image::BitmapData::writeOnly);
        for(int y=0;y<first.size();++y)for(int x=0;x<first.size();++x){
            const auto i=static_cast<size_t>((y*first.size()+x)*4);
            const auto& a=first.rgba;const auto& b=blend?second.rgba:a;
            const int alpha=a[i+3]*(32-amount)+b[i+3]*amount;
            if(!alpha){out.setPixelColour(x,y,juce::Colours::transparentBlack);continue;}
            auto channel=[&](int c){return static_cast<juce::uint8_t>((a[i+c]*a[i+3]*(32-amount)+b[i+c]*b[i+3]*amount+alpha/2)/alpha);};
            out.setPixelColour(x,y,juce::Colour(channel(0),channel(1),channel(2),static_cast<juce::uint8_t>((alpha+16)/32)));
        }
#else
        juce::ignoreUnused(h,activity,phase,reduced);
#endif
        return image;
    }
private:
#if defined(SKELLYTUNE_HAS_3D_RIG)
    struct Models {
        std::array<rig3d::Model,3> model;
        bool valid=false;
        Models(){
            using namespace SkellyTuneRig3DAssets;
            valid=model[0].load(rig_00_sk3d,rig_00_sk3dSize)&&model[1].load(rig_04_sk3d,rig_04_sk3dSize)&&model[2].load(rig_08_sk3d,rig_08_sk3dSize);
        }
    };
    static const Models& models(){static const Models data;return data;}
    rig3d::Renderer first{256},second{256};
    int lastKey=-1;bool lastReduced=false;float lastActivity=-1.f;
#endif
    juce::Image image;
};
} // namespace skellytune::visual
