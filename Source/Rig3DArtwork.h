#pragma once
#include <JuceHeader.h>
#include "Rig3D.h"
#if defined(SKELLYTUNE_HAS_3D_RIG)
#include "SkellyTuneRig3DAssets.h"
#endif

namespace skellytune::visual {
// The opt-in path now uses one indexed 3D model and one depth buffer.
// The verified baked renderer is still the default.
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
        const auto& data=models();if(!data.valid||!std::isfinite(h)||!std::isfinite(activity))return image;
        h=juce::jlimit(0.f,1.f,h);activity=juce::jlimit(0.f,1.f,activity);
        if (reduced && lastReduced && h==lastHumanize && image.isValid()) return image;
        if(!renderer.render(data.model,activity,h,phase,reduced))return image;
        if(!image.isValid())image=juce::Image(juce::Image::ARGB,renderer.size(),renderer.size(),true);
        juce::Image::BitmapData out(image,juce::Image::BitmapData::writeOnly);
        for(int y=0;y<renderer.size();++y)for(int x=0;x<renderer.size();++x){
            const auto i=static_cast<size_t>((y*renderer.size()+x)*4);
            const auto& p=renderer.rgba;
            // Use the standard byte type rather than nonexistent juce::uint8_t.
            // Renderer pixels are either opaque or fully transparent.
            out.setPixelColour(x,y,juce::Colour(p[i],p[i+1],p[i+2],p[i+3]));
        }
        lastReduced=reduced;lastHumanize=h;
#else
        juce::ignoreUnused(h,activity,phase,reduced);
#endif
        return image;
    }
private:
#if defined(SKELLYTUNE_HAS_3D_RIG)
    struct Models {
        rig3d::Model model;
        bool valid=false;
        Models(){
            using namespace SkellyTuneRig3DAssets;
            rig3d::Model skeleton,flesh;
            if(skeleton.load(rig_00_sk3d,rig_00_sk3dSize)&&flesh.load(rig_08_sk3d,rig_08_sk3dSize)){
                model=rig3d::assembleMorph(skeleton,flesh);
                valid=model.morph()&&model.bones.size()==rig3d::boneCount;
            }
        }
    };
    static const Models& models(){static const Models data;return data;}
    rig3d::Renderer renderer{256};
    float lastHumanize=-1.f;bool lastReduced=false;
#endif
    juce::Image image;
};
} // namespace skellytune::visual
