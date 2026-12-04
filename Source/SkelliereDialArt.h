#pragma once
// Reused from Skelliere rack's approved release-candidate 11270be7.
// Keep the original PNG, metal maths, stationary light and rotating engraving.
#include <JuceHeader.h>
#include "SkellyTuneRunes.h"
#include "SkelliereMetalMath.h"
namespace skellytune::rackdial {
using juce::Graphics;
using juce::Colour;
namespace metal=skl::ui::metal;
inline const juce::Image& necroCap(){
    static const auto image=juce::ImageFileFormat::loadFrom(
        SkellyTuneRunes::knob_cap_big_png,SkellyTuneRunes::knob_cap_big_pngSize);
    return image;
}
inline bool necromancerArtworkReady(){
    return necroCap().isValid()&&necroCap().getWidth()==256&&necroCap().getHeight()==256;
}
// Signature: stationary machined-metal reflection and rotating original engraving.
inline const juce::Image& litNecroCap(){
    static const auto image=[]{
        const auto& src=necroCap();if(!src.isValid())return juce::Image{};
        juce::Image im(juce::Image::ARGB,src.getWidth(),src.getHeight(),true);
        juce::Image::BitmapData pixels(im,juce::Image::BitmapData::writeOnly);
        const float centre=im.getWidth()*.5f;
        for(int y=0;y<im.getHeight();++y)for(int x=0;x<im.getWidth();++x){
            const float dx=(x+.5f-centre)/centre,dy=(y+.5f-centre)/centre;
            const float rad=std::sqrt(dx*dx+dy*dy),angle=std::atan2(dy,dx);
            const auto outer=src.getPixelAt(x,y);
            if(rad>=1.f)continue;
            const float lum=outer.getFloatRed()*.30f+outer.getFloatGreen()*.59f+outer.getFloatBlue()*.11f;
            // The source perimeter contains partial-alpha ring detail. Render the
            // circular metal rim with continuous coverage to avoid a dotted edge.
            const float source=.57f+(lum-.57f)*metal::smooth(.43f,.59f,rad)*(1.f-metal::smooth(.80f,.93f,rad))*.36f;
            const float v=metal::gunmetal(metal::cap(rad,angle,source).brightness);
            // Cold blackened steel, subtly reflecting the orb's green light.
            pixels.setPixelColour(x,y,juce::Colour::fromFloatRGBA(metal::sat(v*.94f),
                metal::sat(v*1.035f),metal::sat(v*.99f),metal::sat((.995f-rad)*centre+.5f)));
        }
        return im;
    }();
    return image;
}
inline const juce::Image& necroEngraving(bool highlight=false){
    static const auto image=[]{
        const auto& src=necroCap();if(!src.isValid())return juce::Image{};
        juce::Image im(juce::Image::ARGB,src.getWidth(),src.getHeight(),true);
        juce::Image::BitmapData pixels(im,juce::Image::BitmapData::writeOnly);
        const float centre=im.getWidth()*.5f;
        for(int y=0;y<im.getHeight();++y)for(int x=0;x<im.getWidth();++x){
            const float dx=(x+.5f-centre)/centre,dy=(y+.5f-centre)/centre;
            const float rad=std::sqrt(dx*dx+dy*dy);
            // Increase the original engraving's footprint 12% without redrawing it.
            const float engravedRadius=rad/1.12f;
            if(engravedRadius>=.46f)continue;
            const float scale=metal::engravingScale(engravedRadius)/1.12f;
            const float sx=centre+(x+.5f-centre)*scale-.5f,sy=centre+(y+.5f-centre)*scale-.5f;
            const int ix=juce::jlimit(0,im.getWidth()-2,int(std::floor(sx))),iy=juce::jlimit(0,im.getHeight()-2,int(std::floor(sy)));
            const float fx=sx-ix,fy=sy-iy;
            const float a0=src.getPixelAt(ix,iy).getFloatAlpha()*(1.f-fx)+src.getPixelAt(ix+1,iy).getFloatAlpha()*fx;
            const float a1=src.getPixelAt(ix,iy+1).getFloatAlpha()*(1.f-fx)+src.getPixelAt(ix+1,iy+1).getFloatAlpha()*fx;
            const float mark=metal::engravingWeight(engravedRadius,a0*(1.f-fy)+a1*fy);
            pixels.setPixelColour(x,y,Colour(0xff1a2420).interpolatedWith(Colour(0xff030605),mark).withAlpha(mark*.98f));
        }
        return im;
    }();
    if(highlight){
        static const auto lip=[] {
            auto im=necroEngraving(false).createCopy();
            if(!im.isValid())return im;
            juce::Image::BitmapData pixels(im,juce::Image::BitmapData::readWrite);
            for(int y=0;y<im.getHeight();++y)for(int x=0;x<im.getWidth();++x){
                const float a=pixels.getPixelColour(x,y).getFloatAlpha();
                pixels.setPixelColour(x,y,Colour(0xffb8c8c1).withAlpha(a*.68f));
            }
            return im;
        }();
        return lip;
    }
    return image;
}
// Preserve original ReanimateDial rotation and unmodified Silver asset.
inline void paintNecromancerCap(Graphics& g,float cx,float cy,float radius,float p,bool silver,Colour tint=juce::Colours::transparentBlack){
    juce::Graphics::ScopedSaveState save(g);g.setOpacity(1.f);
    const juce::Rectangle<float> dest(cx-radius,cy-radius,2*radius,2*radius);
    if(!necroCap().isValid())return;
    if(!silver){
        g.drawImage(litNecroCap(),dest);
        if(tint.getAlpha()>0){
            juce::Graphics::ScopedSaveState tinted(g);juce::Path face;face.addEllipse(dest.reduced(radius*.035f));g.reduceClipRegion(face);
            g.setGradientFill(juce::ColourGradient(tint.withAlpha(.66f),dest.getX(),dest.getY(),tint.darker(.7f).withAlpha(.79f),dest.getRight(),dest.getBottom(),false));g.fillEllipse(dest.reduced(radius*.035f));
        }
    }
    const auto rotation=juce::AffineTransform::rotation(p*juce::MathConstants<float>::pi*1.5f-1.18f,cx,cy);
    if(!silver){
        // Fixed light catches the lower lip of the rotating original mark.
        juce::Graphics::ScopedSaveState lip(g);
        g.addTransform(rotation.translated(radius*.012f,radius*.018f));g.drawImage(necroEngraving(true),dest);
    }
    g.addTransform(rotation);g.drawImage(silver?necroCap():necroEngraving(),dest);
}
// Only the physical thickness and contact shadow of the metal knob itself.
// There is no black dial-well image, surrounding ring or rune field.
// Cache the sidewall and engraved cutout's backing on the UI thread.
inline const juce::Image& capMount(){
    static const juce::Image cached=[]{
        constexpr int n=384;constexpr float c=192.f,rad=132.f;
        juce::Image im(juce::Image::ARGB,n,n,true);Graphics g(im);
        for(int i=20;i>=0;--i){
            const float rr=rad*.94f+float(i)*1.85f;
            g.setColour(juce::Colours::black.withAlpha(i>10?.026f:.075f));
            g.fillEllipse(c-rr+18.f,c-rr+30.f,2*rr,2*rr);
        }
        g.setColour(juce::Colours::black.withAlpha(.65f));g.fillEllipse(c-rad*.98f+3.f,c-rad*.98f+10.f,rad*1.96f,rad*1.96f);
        // Sidewall sits underneath the face; its lower edge alone is visible.
        juce::ColourGradient side(Colour(0xff6b7974),c-rad,c-rad,
            Colour(0xff080b09),c+rad,c+rad,false);
        side.addColour(.38,Colour(0xff353e39));side.addColour(.74,Colour(0xff151a17));
        g.setGradientFill(side);
        g.fillEllipse(c-rad*.985f,c-rad*.985f+13.f,rad*1.97f,rad*1.97f);
        g.setColour(juce::Colours::black.withAlpha(.46f));g.drawEllipse(c-rad*.982f,c-rad*.982f+7.f,rad*1.964f,rad*1.964f,1.3f);
        // Fluting on the exposed lower sidewall, not an added outer ring.
        for(int i=0;i<46;++i){const float a=.25f+float(i)*2.64f/45.f;
            const float x=c+std::cos(a)*rad*.968f,y=c+std::sin(a)*rad*.968f;
            g.setColour(Colour(0xffa2b3aa).withAlpha(.23f));g.drawLine(x,y+3.f,x,y+9.f,.8f);
        }
        // The PNG skull is an alpha cutout. This backing is strictly inside
        // the original metal cap and makes its engraved mark legible.
        g.setColour(Colour(0xff050806));g.fillEllipse(c-rad*.91f,c-rad*.91f,rad*1.82f,rad*1.82f);
        return im;
    }();
    return cached;
}
} // namespace skellytune::rackdial
