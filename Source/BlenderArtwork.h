#pragma once
#include <JuceHeader.h>
#include "BodyArticulation.h"
#if defined(SKELLYTUNE_HAS_BLENDER_ASSETS)
#include "SkellyTuneBlenderAssets.h"
#endif

namespace skellytune::visual {
constexpr int tileSize=384, columns=5, rows=4, stages=9;
inline const juce::Image& atlas()
{
    static const juce::Image image = [] {
#if defined(SKELLYTUNE_HAS_BLENDER_ASSETS)
        return juce::ImageCache::getFromMemory(SkellyTuneBlenderAssets::atlas_png,
                                                SkellyTuneBlenderAssets::atlas_pngSize);
#else
        return juce::Image{};
#endif
    }();
    return image;
}
inline bool available()
{
    const auto& a=atlas();
    return a.isValid() && a.getWidth()==tileSize*columns && a.getHeight()==tileSize*rows;
}
inline juce::Image tile(int i)
{
    if (!available() || i<0 || i>=columns*rows) return {};
    return atlas().getClippedImage({(i%columns)*tileSize,(i/columns)*tileSize,tileSize,tileSize});
}
// Interpolate premultiplied RGBA bytes only when the Humanize setting changes.
// Fixed atlas and two reusable images, no Blender or GPU required in the host.
class FigureFrames {
public:
    bool update(float h)
    {
        if (!available()) return false;
        const int key=juce::roundToInt(juce::jlimit(0.f,1.f,h)*128.f);
        if (key==lastKey && body.isValid() && head.isValid()) return true;
        lastKey=key;
        const int lower=juce::jmin(stages-2,key/16);
        const int amount=key-lower*16;
        blend(body,tile(lower),tile(lower+1),amount);
        blend(head,tile(stages+lower),tile(stages+lower+1),amount);
        return body.isValid() && head.isValid();
    }
    const juce::Image& articulatedBody(float activity,float motion,float humanize,double phase,bool reduced)
    {
        if (!body.isValid()) return body;
        const auto pose=articulation::pose(activity,motion,humanize,phase,reduced);
        if (pose.still) return body;
        if (!posed.isValid()) posed=juce::Image(juce::Image::ARGB,tileSize,tileSize,true);
        const auto input=body.convertedToFormat(juce::Image::ARGB);
        const juce::Image::BitmapData src(input,juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst(posed,juce::Image::BitmapData::writeOnly);
        if (src.pixelStride!=4 || dst.pixelStride!=4 ||
            !articulation::warp(src.data,src.lineStride,dst.data,dst.lineStride,tileSize,pose))
            return body; // never show a partially rasterized or inverted mesh
        return posed;
    }
    juce::Image body,head;
private:
    juce::Image posed;
    int lastKey=-1;
    static void blend(juce::Image& dest,const juce::Image& first,const juce::Image& next,int amount)
    {
        if (amount==0) {dest=first; return;}
        if (amount==16) {dest=next; return;}
        // Source PNG tiles are ARGB premultiplied by JUCE. Interpolating
        // all four bytes avoids a dark transparent dip during crossfade.
        const auto a=first.convertedToFormat(juce::Image::ARGB);
        const auto b=next.convertedToFormat(juce::Image::ARGB);
        juce::Image result(juce::Image::ARGB,tileSize,tileSize,false);
        const juce::Image::BitmapData ar(a,juce::Image::BitmapData::readOnly);
        const juce::Image::BitmapData br(b,juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dr(result,juce::Image::BitmapData::writeOnly);
        for(int y=0;y<tileSize;++y) {
            const auto* ap=ar.getLinePointer(y);
            const auto* bp=br.getLinePointer(y);
            auto* dp=dr.getLinePointer(y);
            for(int x=0;x<tileSize*4;++x)
                dp[x]=static_cast<juce::uint8>((ap[x]*(16-amount)+bp[x]*amount+8)/16);
        }
        dest=result;
    }
};
} // namespace skellytune::visual
