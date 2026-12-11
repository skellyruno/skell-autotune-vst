#pragma once
#include "SkellyTuneRunes.h"
#include "BlenderArtwork.h"
#include "BrandMark.h"
#include "DialSurface.h"
#include <array>
#include <JuceHeader.h>
#include <cmath>

namespace humtune {
// Glyph bounds use actual font metrics, including long scale names.
inline float measureLabel(const juce::Font& font, const juce::String& text) {
  juce::GlyphArrangement glyphs;
  glyphs.addLineOfText(font,text,0.f,0.f);
  return glyphs.getBoundingBox(0,-1,true).getWidth();
}
// Preserve the owner-supplied bitmap and original transparency/colours.
inline juce::Image loadOwnerEmblem() {
  return juce::ImageCache::getFromMemory(
      SkellyTuneRunes::skell_emblem_png,SkellyTuneRunes::skell_emblem_pngSize);
}
inline juce::Image trimEmblem(const juce::Image& source) {
  if(!source.isValid())return source;
  int l=source.getWidth(),t=source.getHeight(),r=0,b=0;
  for(int y=0;y<source.getHeight();++y)for(int x=0;x<source.getWidth();++x)
    if(source.getPixelAt(x,y).getAlpha()>0){l=juce::jmin(l,x);t=juce::jmin(t,y);r=juce::jmax(r,x+1);b=juce::jmax(b,y+1);}
  return r>l&&b>t?source.getClippedImage({l,t,r-l,b-t}):source;
}
struct Palette {
  juce::Colour body{0xffdedbd1}, surface{0xffebe8df}, edge{0xffaba99e},
      bodyText{0xff252b26};
  juce::Colour metalHigh{0xffe4e4dc}, metalLow{0xff787e77};
  juce::Colour bgDark{0xff080e0b}, bgDeep{0xff030806}, bgPanel{0xff101211},
      bgSection{0xff18221c};
  juce::Colour accent{skellytune::brand::green}, accentBright{skellytune::brand::green},
      accentDim{0xff187a0b}, accentDeep{0xff0b2f05};
  juce::Colour textBright{0xffedf2e9}, textDim{0xffa0afa4},
      textValue{skellytune::brand::green};
  juce::Colour heatCold{0xffdbe9df}, heatWarm{skellytune::brand::green};
  juce::Colour dialTint{0xff414141}, keyTint{0xff92928d}, orbTint{skellytune::brand::green}, chamberTint{0xff182a1a};
  juce::Colour graphBackground{0xff070b09};
  float materialMix=0.f;
};
class HumHouseLookAndFeel : public juce::LookAndFeel_V4 {
public:
  Palette palette;
  float illumination = .6f, flare = 0, lightPhase = 0;
  HumHouseLookAndFeel() {
    emblem=trimEmblem(loadOwnerEmblem());
    setTheme(0);
  }
  void setScale(float value) { scale = juce::jmax(0.1f, value); }
  float getScale() const { return scale; }
  unsigned dialCacheBuilds() const noexcept { return dialBuildCount; }
  void setTheme(int theme) {
    palette = Palette{};
    currentTheme=juce::jlimit(0,4,theme);
    dialSurface=dialSurfaces[size_t(currentTheme)];
    if (theme == 1) {
      palette.body = juce::Colour(0xff060807);
      palette.surface = juce::Colour(0xff0b0f0d);
      palette.edge = juce::Colour(0xff303a33);
      palette.bodyText = juce::Colour(0xffe1e7df);
      palette.metalHigh = juce::Colour(0xffced2ce);
      palette.metalLow = juce::Colour(0xff676d68);
    } else if (theme == 2) {
      palette.body = juce::Colour(0xff041007);
      palette.surface = juce::Colour(0xff0a2110);
      palette.edge = juce::Colour(0xff1b4a10);
      palette.bodyText = juce::Colour(0xffdcffdc);
    } else if (theme == 3) {
      palette.body = juce::Colour(0xffc9c1ae);
      palette.surface = juce::Colour(0xffddd5c3);
      palette.edge = juce::Colour(0xffa69c87);
      palette.bodyText = juce::Colour(0xff292c23);
      palette.metalHigh = juce::Colour(0xffe1dac7);
      palette.metalLow = juce::Colour(0xff817d6d);
    }
    // All four appearance choices now share a BLACK outer chassis.
    // Accent/metal treatment still varies, with restrained near-black
    // panel shades to retain meaningful visual theme differentiation.
    palette.body = juce::Colours::black;
    palette.bgDark = juce::Colours::black;
    palette.bgDeep = juce::Colours::black;
    // Real screenshot review: the first pass still tinted entire panels
    // green/brown. Keep all structural surfaces achromatic near-black;
    // reserve theme hues for accents, metal trim, orb and lit controls.
    palette.bgPanel = theme==2 ? juce::Colour(0xff0b170d) : theme==3 ? juce::Colour(0xff19140f) : juce::Colour(0xff090909);
    palette.bgSection = juce::Colour(0xff111111);
    palette.surface = theme == 0 ? juce::Colour(0xff111111)
                    : theme == 1 ? juce::Colour(0xff0c0c0c)
                    : theme == 2 ? juce::Colour(0xff102117)
                                 : juce::Colour(0xff251e17);
    // Distinct material families, not just a different background tile.
    // The approved default Steel is untouched; the green note LEDs, numerical
    // readouts and wordmark remain a common functional brand language.
    if(theme==0){
      palette.surface=juce::Colour(0xff20262b);palette.bgPanel=juce::Colour(0xff13191f);palette.bgSection=juce::Colour(0xff252e36);
      palette.edge=juce::Colour(0xff465866);palette.metalHigh=juce::Colour(0xffbdcbd4);palette.metalLow=juce::Colour(0xff4b5b69);
      palette.dialTint=juce::Colour(0xff536575);palette.keyTint=juce::Colour(0xff899dad);palette.orbTint=juce::Colour(0xffb8dafa);
      palette.chamberTint=juce::Colour(0xff20364a);palette.graphBackground=juce::Colour(0xff111a22);palette.materialMix=.34f;
    }else if(theme==2){
      palette.surface=juce::Colour(0xff183525);palette.bgPanel=juce::Colour(0xff102519);palette.bgSection=juce::Colour(0xff284031);
      palette.edge=juce::Colour(0xff3b6b4a);palette.metalHigh=juce::Colour(0xffbec9a8);palette.metalLow=juce::Colour(0xff576949);
      palette.dialTint=juce::Colour(0xff435a39);palette.keyTint=juce::Colour(0xff9ba887);palette.orbTint=juce::Colour(0xff57ec81);
      palette.chamberTint=juce::Colour(0xff16432c);palette.graphBackground=juce::Colour(0xff0d2015);palette.materialMix=.30f;
    }else if(theme==3){
      palette.surface=juce::Colour(0xff382a20);palette.bgPanel=juce::Colour(0xff261c16);palette.bgSection=juce::Colour(0xff453328);
      palette.edge=juce::Colour(0xff806043);palette.metalHigh=juce::Colour(0xffe7c895);palette.metalLow=juce::Colour(0xff78563a);
      palette.dialTint=juce::Colour(0xff795b42);palette.keyTint=juce::Colour(0xffb9a38a);palette.orbTint=juce::Colour(0xfff6bd6e);
      palette.chamberTint=juce::Colour(0xff57371d);palette.graphBackground=juce::Colour(0xff241910);palette.materialMix=.38f;
    }else if(theme==4){
      // Crimson/blackened steel, with the shared functional green LEDs
      // and owner emblem unchanged across all material families.
      palette.surface=juce::Colour(0xff35151b);palette.bgPanel=juce::Colour(0xff260c12);palette.bgSection=juce::Colour(0xff48202a);
      palette.edge=juce::Colour(0xff84414d);palette.metalHigh=juce::Colour(0xffefbec4);palette.metalLow=juce::Colour(0xff69343b);
      palette.dialTint=juce::Colour(0xff82343f);palette.keyTint=juce::Colour(0xffb78f96);palette.orbTint=juce::Colour(0xffff485d);
      palette.chamberTint=juce::Colour(0xff651b28);palette.graphBackground=juce::Colour(0xff23090e);palette.materialMix=.42f;
    }
    palette.bodyText = palette.textBright;
    setColour(juce::Label::textColourId, palette.textBright);
    setColour(juce::ComboBox::textColourId, palette.textBright);
    setColour(juce::ComboBox::backgroundColourId, palette.bgDark);
    setColour(juce::ComboBox::outlineColourId, palette.edge);
    setColour(juce::PopupMenu::backgroundColourId, palette.bgPanel);
    setColour(juce::PopupMenu::textColourId, palette.textBright);
    setColour(juce::PopupMenu::highlightedBackgroundColourId,
              palette.accentDeep);
    setColour(juce::PopupMenu::highlightedTextColourId, palette.textBright);
    setColour(juce::TooltipWindow::backgroundColourId, palette.bgPanel);
    setColour(juce::TooltipWindow::textColourId, palette.textBright);
    setColour(juce::TooltipWindow::outlineColourId, palette.edge);
  }
  juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider) override {
    // The reference readout is a relative vertical-drag control inside a
    // short horizontal numeric display, not a physical fader. JUCE's default
    // thumb indent consumes the entire height at compact zoom.
    if(bool(slider.getProperties().getWithDefault("referenceReadout",false))) {
      juce::Slider::SliderLayout layout;
      layout.sliderBounds=slider.getLocalBounds();
      return layout;
    }
    return LookAndFeel_V4::getSliderLayout(slider);
  }
  void drawLinearSlider(juce::Graphics &g, int x, int y, int w, int h,
                        float position, float minimum, float maximum,
                        juce::Slider::SliderStyle style, juce::Slider &slider) override {
    if (static_cast<bool>(slider.getProperties().getWithDefault("referenceReadout", false))) {
      g.setColour(palette.textValue);
      g.setFont(juce::Font(juce::FontOptions(juce::jmax(10.5f,14.5f * scale)).withStyle("Bold")));
      g.drawFittedText(slider.getTextFromValue(slider.getValue()), x, y, w, h,
                       juce::Justification::centred, 1, .85f);
      return;
    }
    LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, position, minimum,
                                     maximum, style, slider);
  }
  // Original control geometry with a clean satin metal face, recessed
  // mounting well and continuously readable value arc.
  const juce::Image& ceramicDial() const noexcept { return dialSurface; }
  void drawRotarySlider(juce::Graphics &g, int x, int y, int w, int h,
                        float position, float start, float end,
                        juce::Slider &slider) override {
    const bool small=bool(slider.getProperties().getWithDefault("blackDial",false));
    const bool bipolar=bool(slider.getProperties().getWithDefault("bipolarDial",false));
    const float cx=x+w*.5f,cy=y+h*.5f;
    const float r=juce::jmin(w,h)*.445f;
    if(r<=0.f)return;
    const float angle=start+position*(end-start);
    const float origin=bipolar?start+.5f*(end-start):start;
    const bool live=slider.isEnabled()&&!bool(slider.getProperties().getWithDefault("tuneBypassed",false));
    const auto active=live?palette.accentBright:palette.textDim;
    // One immutable face shared between all dials and editor scales.
    if(!dialSurface.isValid()) {
      constexpr int n=256;
      dialSurface=juce::Image(juce::Image::ARGB,n,n,true);
      juce::Image::BitmapData pixels(dialSurface,juce::Image::BitmapData::writeOnly);
      for(int py=0;py<n;++py)for(int px=0;px<n;++px){
        const auto p=skellytune::dial::surface((2*px+1.f)/n-1.f,(2*py+1.f)/n-1.f,2.f/n);
        auto material=juce::Colour(p.r,p.g,p.b,p.a);
        if(p.a&&palette.materialMix>0){
          const auto tinted=palette.dialTint.withBrightness(juce::jlimit(0.f,1.f,material.getBrightness()*1.10f)).withAlpha(p.a);
          material=material.interpolatedWith(tinted,palette.materialMix);
        }
        pixels.setPixelColour(px,py,material);
      }
      dialSurfaces[size_t(currentTheme)]=dialSurface;
      ++dialBuildCount;
    }
    juce::Graphics::ScopedSaveState state(g);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    // Soft physical contact shadow; restricted to the existing slider bounds.
    const float shadowR=r*1.05f;
    const float shadowY=cy+r*.065f;
    juce::ColourGradient contact(juce::Colours::black.withAlpha(.72f),cx,shadowY,
        juce::Colours::transparentBlack,cx+shadowR,shadowY,true);
    contact.addColour(.80,juce::Colours::black.withAlpha(.70f));
    g.setGradientFill(contact);
    g.fillEllipse(cx-shadowR,shadowY-shadowR,2*shadowR,2*shadowR);
    g.setOpacity(slider.isEnabled()?1.f:.55f);
    g.drawImage(dialSurface,juce::Rectangle<float>(cx-r,cy-r,2*r,2*r));
    g.setOpacity(1.f);
    const auto ring=[&](float lo,float hi,juce::Colour ink,float width,float radial=.927f){
      if(hi-lo<.0001f)return;
      juce::Path p;p.addCentredArc(cx,cy,r*radial,r*radial,0.f,lo,hi,true);
      g.setColour(ink);g.strokePath(p,juce::PathStrokeType(width,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    };
    // Deep recessed travel groove and layered LED diffusion. Preserve the
    // actual unipolar/bipolar values; never illuminate an inactive segment.
    ring(start,end,juce::Colour(0xff050805),juce::jmax(2.2f,r*.089f));
    ring(start,end,palette.metalLow.interpolatedWith(juce::Colour(0xff344039),.62f).withAlpha(.88f),juce::jmax(.85f,r*.025f));
    const float lo=juce::jmin(origin,angle),hi=juce::jmax(origin,angle);
    if(slider.isEnabled()) {
      ring(lo,hi,active.withAlpha(.045f),juce::jmax(1.2f,r*.075f),.821f);
      ring(lo,hi,active.withAlpha(.10f),juce::jmax(.7f,r*.020f),.800f);
      ring(lo,hi,active.withAlpha(.055f),juce::jmax(1.1f,r*.055f),.990f);
      ring(lo,hi,active.withAlpha(.075f),juce::jmax(3.2f,r*.145f));
      ring(lo,hi,active.withAlpha(.12f),juce::jmax(2.7f,r*.100f));
      ring(lo,hi,active.withAlpha(.30f),juce::jmax(2.1f,r*.067f));
    }
    ring(lo,hi,active.withAlpha(.98f),juce::jmax(1.35f,r*.044f));
    const float sn=std::sin(angle),cs=-std::cos(angle);
    const auto index=[&](juce::Colour ink,float width){
      juce::Path p;p.startNewSubPath(cx+sn*r*(small?.37f:.45f),cy+cs*r*(small?.37f:.45f));
      p.lineTo(cx+sn*r*.735f,cy+cs*r*.735f);
      g.setColour(ink);g.strokePath(p,juce::PathStrokeType(width,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    };
    index(juce::Colour(0xff080d09),juce::jmax(2.2f,r*.075f));
    if(slider.isEnabled()) index(active.withAlpha(.22f),juce::jmax(2.f,r*.067f));
    index(active,juce::jmax(1.45f,r*.039f));
    index(active.interpolatedWith(juce::Colours::white,.16f).withAlpha(.66f),juce::jmax(.55f,r*.014f));
    const float glow=live?juce::jlimit(0.f,1.f,float(slider.getProperties().getWithDefault("signalGlow",0.f))):0.f;
    const float outline=slider.isMouseOverOrDragging()||slider.hasKeyboardFocus(true)?.45f:.34f*glow;
    if(outline>.001f)ring(start,end,active.withAlpha(outline),juce::jmax(.65f,r*.015f));
  }

  juce::Button *createSliderButton(juce::Slider &, bool up) override {
    auto *button = new juce::TextButton(up ? "+" : "-");
    button->getProperties().set("referenceStep", true);
    return button;
  }
  // Shared recessed header-button housing, independent of the orb material.
  void headerButtonBed(juce::Graphics& g,juce::Rectangle<float> b,bool hover,bool down) const {
    g.setColour(juce::Colour(0xff020302));g.fillEllipse(b.translated(0,.7f*scale));
    juce::ColourGradient bevel(juce::Colour(0xff414542),b.getX(),b.getY(),juce::Colour(0xff101311),b.getX(),b.getBottom(),false);
    g.setGradientFill(bevel);g.fillEllipse(b);
    const auto inner=b.reduced(1.35f*scale);
    juce::ColourGradient cap(juce::Colour(down?0xff131714:0xff292d2a),inner.getX(),inner.getY(),juce::Colour(0xff080b09),inner.getX(),inner.getBottom(),false);
    g.setGradientFill(cap);g.fillEllipse(inner);
    g.setColour(juce::Colours::black.withAlpha(.72f));g.drawEllipse(inner,.75f*scale);
    if(hover){g.setColour(palette.accentBright.withAlpha(.36f));g.drawEllipse(b.reduced(.5f*scale),juce::jmax(.65f,.75f*scale));}
  }
  void drawToggleButton(juce::Graphics &g, juce::ToggleButton &button,
                        bool hover, bool) override {
    auto b = button.getLocalBounds().toFloat().reduced(2 * scale);
    const bool on = button.getToggleState();
    if (static_cast<bool>(
            button.getProperties().getWithDefault("powerButton", false))) {
      headerButtonBed(g,b,hover||button.hasKeyboardFocus(true),button.isDown());
      b.reduce(2.7f*scale,2.7f*scale);
      if(on){g.setColour(palette.accentBright.withAlpha(.10f));g.drawEllipse(b,2.2f*scale);}
      g.setColour(on?palette.accentBright.withAlpha(.83f):palette.textDim.withAlpha(.52f));
      g.drawEllipse(b,juce::jmax(.65f,.9f*scale));
      g.setColour(on?palette.accentBright:palette.textDim);
      const float cx = b.getCentreX(), cy = b.getCentreY(),
                  r = b.getWidth() * .26f;
      juce::Path p;
      p.addCentredArc(cx, cy, r, r, 0, .65f,
                      juce::MathConstants<float>::twoPi - .65f, true);
      g.strokePath(p, juce::PathStrokeType(2.2f * scale,
                                           juce::PathStrokeType::curved,
                                           juce::PathStrokeType::rounded));
      g.drawLine(cx, cy - r - 2 * scale, cx, cy - 1 * scale, 2.2f * scale);
      return;
    }
    if (static_cast<bool>(
            button.getProperties().getWithDefault("modeButton", false))) {
      g.setColour(on ? palette.bgSection : palette.bgDark);
      g.fillRoundedRectangle(b, 3 * scale);
      g.setColour(on ? palette.accent : palette.edge);
      g.drawRoundedRectangle(b, 3 * scale, .8f * scale);
      g.setColour(on ? palette.accentBright : palette.textBright);
      g.setFont(juce::Font(juce::FontOptions(9 * scale).withStyle("Bold")));
      g.drawText(button.getButtonText(), b.toNearestInt(),
                 juce::Justification::centred, false);
      return;
    }
    juce::ColourGradient face(on ? palette.accentDeep : palette.bgSection,
                              b.getX(), b.getY(), palette.bgDark, b.getX(),
                              b.getBottom(), false);
    g.setGradientFill(face);
    g.fillRoundedRectangle(b, 6 * scale);
    g.setColour(on || hover ? palette.accent : palette.edge);
    g.drawRoundedRectangle(b, 6 * scale, 1 * scale);
    g.setColour(on ? palette.accentBright : palette.textDim);
    g.fillEllipse(b.getX() + 10 * scale, b.getCentreY() - 3 * scale, 6 * scale,
                  6 * scale);
    g.setColour(palette.textBright);
    g.setFont(juce::Font(juce::FontOptions(12 * scale)));
    g.drawText(button.getButtonText(),
               b.withTrimmedLeft(24 * scale).toNearestInt(),
               juce::Justification::centred, false);
  }
  void drawButtonBackground(juce::Graphics &g, juce::Button &button,
                            const juce::Colour &, bool hover,
                            bool down) override {
    if (static_cast<bool>(button.getProperties().getWithDefault("a4StackedStep", false))) {
      const auto b=button.getLocalBounds().toFloat().reduced(.45f*scale);
      juce::ColourGradient face(juce::Colour(0xff343b35),b.getX(),b.getY(),
          juce::Colour(0xff101612),b.getX(),b.getBottom(),false);
      g.setGradientFill(face);g.fillRect(b);
      if(down){g.setColour(juce::Colours::black.withAlpha(.32f));g.fillRect(b);}
      g.setColour((hover||button.hasKeyboardFocus(true))?palette.accentBright:juce::Colour(0xff525c54));
      g.drawRect(b,juce::jmax(.65f,.8f*scale));
      return;
    }
    if (static_cast<bool>(
            button.getProperties().getWithDefault("settingsGear", false))) {
      const auto b = button.getLocalBounds().toFloat().reduced(2*scale);
      headerButtonBed(g,b,hover||button.hasKeyboardFocus(true),down);
      const auto c = b.getCentre();
      juce::Path gear;
      for (int i = 0; i < 48; ++i) {
        const float angle = i * juce::MathConstants<float>::twoPi / 48;
        const float r =
            b.getWidth() * ((i % 6 == 0 || i % 6 == 5) ? .235f : .318f);
        const auto point =
            c + juce::Point<float>(std::sin(angle) * r, -std::cos(angle) * r);
        if (i == 0)
          gear.startNewSubPath(point);
        else
          gear.lineTo(point);
      }
      gear.closeSubPath();
      g.setColour(juce::Colours::black.withAlpha(.8f));g.fillPath(gear,juce::AffineTransform::translation(0,.75f*scale));
      juce::ColourGradient gearMetal(hover?palette.accentBright:juce::Colour(0xffc4ccc6),c.x,c.y-8*scale,hover?palette.accentDim:juce::Colour(0xff86918a),c.x,c.y+8*scale,false);
      g.setGradientFill(gearMetal);g.fillPath(gear);
      g.setColour(juce::Colour(0xff080b09));
      g.fillEllipse(c.x-2.5f*scale,c.y-2.5f*scale,5.f*scale,5.f*scale);
      return;
    }
    if (static_cast<bool>(
            button.getProperties().getWithDefault("themeEmblem", false))) {
      juce::Graphics::ScopedSaveState state(g);
      const auto bounds=button.getLocalBounds().toFloat();
      // Owner-supplied original mark, with transparent margins trimmed only.
      if(emblem.isValid()) {
        g.setOpacity(button.isEnabled()?1.f:.45f);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(emblem,bounds.reduced(.7f*scale,.7f*scale),juce::RectanglePlacement::centred);
        g.setOpacity(1.f);
      }
      // Focus must never add an intermittent line beneath the owner emblem.
      return;
    }

    const auto b = button.getLocalBounds().toFloat().reduced(.8f * scale);
    const int key =
        static_cast<int>(button.getProperties().getWithDefault("pianoKey", 0));
    const bool target = static_cast<bool>(
        button.getProperties().getWithDefault("target", false));
    const bool allowed = button.getToggleState() && button.isEnabled();
    const bool preview=bool(button.getProperties().getWithDefault("preview",false));
    const bool black = key == 2;
    const float inset = down ? 2.0f * scale : 0.0f;
    auto face = b.withTrimmedTop(inset);
    juce::Colour top =
        black ? juce::Colour(0xff373b38) : juce::Colour(0xffaaa9a3);
    juce::Colour bottom =
        black ? juce::Colour(0xff101211) : juce::Colour(0xff83857f);
    // Scale exclusions need to be immediately legible, not indicated
    // only by a tiny grey dash. Preserve ivory/ebony distinction.
    if (key!=0 && !allowed) {
      // The previous black-key lower gradient blended TOWARD a brighter
      // grey: at one third height the contrast was only ~0.009. Both
      // stops now darken monotonically. White keys remain ivory.
      top=black?juce::Colour(0xff1c1f1d):juce::Colour(0xff787973);
      bottom=black?juce::Colour(0xff080a09):juce::Colour(0xff5e605b);
    }
    if(palette.materialMix>0){
      top=top.interpolatedWith(palette.keyTint.withBrightness(top.getBrightness()),palette.materialMix);
      bottom=bottom.interpolatedWith(palette.keyTint.withBrightness(bottom.getBrightness()),palette.materialMix);
    }
    if (target && button.isEnabled() && allowed) {
      top = top.interpolatedWith(palette.accentBright, .46f);
      bottom = bottom.interpolatedWith(palette.accent, .70f);
    }
    if(preview&&button.isEnabled()){
      top=top.interpolatedWith(palette.accentBright,black?.26f:.15f);
      bottom=bottom.interpolatedWith(palette.accentBright,.25f);
    }
    if (down)
      bottom = bottom.darker(.12f);
    g.setGradientFill(juce::ColourGradient(top, face.getX(), face.getY(),
                                           bottom, face.getX(),
                                           face.getBottom(), false));
    g.fillRoundedRectangle(face, 3 * scale);
    // A gently curved top face with one coherent upper-left light source.
    // Preserve the allowed/blocked contrast, including the ebony keys.
    juce::ColourGradient keySheen(juce::Colours::white.withAlpha(black?.09f:.042f),
        face.getX()+face.getWidth()*.24f,face.getY(),
        juce::Colours::transparentWhite,face.getRight(),face.getY()+face.getHeight()*.68f,false);
    g.setGradientFill(keySheen);g.fillRoundedRectangle(face,3*scale);
    // A narrow side bevel and material falloff give keys depth at every scale.
    juce::ColourGradient sideShade(juce::Colours::black.withAlpha(black ? .28f : .20f),
        face.getX(), face.getY(), juce::Colours::transparentBlack,
        face.getX()+face.getWidth()*.22f, face.getY(), false);
    g.setGradientFill(sideShade);
    g.fillRoundedRectangle(face, 3 * scale);
    // Separate the curved playing surface from the lower vertical key lip.
    // Ebony keys have an inset crown and a raised front lip; ivory has
    // a shallow bevel, not a second outline around every key.
    if(black){
      const auto crown=face.reduced(2.2f*scale,1.4f*scale).withTrimmedBottom(7.5f*scale);
      g.setColour(juce::Colours::white.withAlpha(.08f));
      g.drawRoundedRectangle(crown,2.1f*scale,juce::jmax(.5f,.65f*scale));
      juce::ColourGradient bevel(juce::Colours::transparentBlack,face.getRight()-6*scale,face.getY(),
          juce::Colours::black.withAlpha(.40f),face.getRight(),face.getY(),false);
      g.setGradientFill(bevel);g.fillRoundedRectangle(face.withLeft(face.getRight()-6*scale),2*scale);
    }
    const auto lip=face.withTop(face.getBottom()-8.f*scale);
    juce::ColourGradient lipShade(black?juce::Colour(0xff18231c):juce::Colour(0xff83847f),
        lip.getX(),lip.getY(),black?juce::Colour(0xff010503):juce::Colour(0xff494c47),
        lip.getX(),lip.getBottom(),false);
    g.setGradientFill(lipShade);g.fillRoundedRectangle(lip,2*scale);
    g.setColour(juce::Colours::black.withAlpha(black?.50f:.16f));
    g.drawVerticalLine(juce::roundToInt(face.getRight()-1.4f*scale),face.getY()+3*scale,lip.getY());
    g.setColour(juce::Colours::white.withAlpha(black?.12f:.19f));
    g.drawLine(face.getX()+2*scale,face.getY()+4*scale,face.getX()+2*scale,lip.getY()-2*scale,juce::jmax(.5f,.65f*scale));
    g.setColour(juce::Colours::white.withAlpha(black ? .16f : .21f));
    g.drawLine(face.getX() + 3 * scale, face.getY() + 2 * scale,
               face.getRight() - 3 * scale, face.getY() + 2 * scale, scale);
    g.setColour(juce::Colours::black.withAlpha(black ? .65f : .32f));
    g.drawRoundedRectangle(face.reduced(.5f * scale), 3 * scale, scale);
    if ((preview || hover || button.hasKeyboardFocus(true)) && button.isEnabled()) {
      g.setColour(palette.accent.withAlpha(.85f));
      g.drawRoundedRectangle(face.reduced(scale), 3 * scale, 1.6f * scale);
    }
    if (key != 0) {
      const float y = face.getBottom() - 30 * scale;
      if(allowed){
        g.setColour(palette.accent.withAlpha(black?.23f:.15f));
        g.fillRoundedRectangle(face.getCentreX()-9*scale,y-scale,18*scale,5.2f*scale,2.4f*scale);
      }
      g.setColour(allowed?palette.accentBright:
          (black?juce::Colour(0xff343835):juce::Colour(0xff62645f)));
      g.fillRoundedRectangle(face.getCentreX()-7*scale,y,14*scale,3.2f*scale,1.5f*scale);
    }
  }
  void drawButtonText(juce::Graphics &g, juce::TextButton &button, bool,
                      bool) override {
    if (static_cast<bool>(button.getProperties().getWithDefault("a4StackedStep", false))) {
      // Center actual strokes, not font glyph metrics, at every scale.
      const auto c = button.getLocalBounds().toFloat().getCentre();
      const float arm = juce::jmin(2.6f*scale,button.getWidth()*.24f);
      g.setColour(button.isEnabled() ? juce::Colour(0xffc7d0c8)
                                     : juce::Colour(0xff626962));
      g.drawLine(c.x-arm, c.y, c.x+arm, c.y, juce::jmax(.8f,1.15f*scale));
      if (button.getButtonText() == "+")
        g.drawLine(c.x, c.y-arm, c.x, c.y+arm, juce::jmax(.8f,1.15f*scale));
      return;
    }
    const int key =
        static_cast<int>(button.getProperties().getWithDefault("pianoKey", 0));
    g.setColour(key == 2
                    ? juce::Colour(0xfff2f5f1)
                    : juce::Colour(0xff17231d));
    g.setFont(juce::Font(
        juce::FontOptions(juce::jmax(10.f,(key == 0 ? 13 : 15) * scale)).withStyle("Bold")));
    auto b = button.getLocalBounds();
    if (key != 0)
      b = b.removeFromBottom(juce::roundToInt(26 * scale));
    g.drawFittedText(button.getButtonText(), b, juce::Justification::centred, 1, .85f);
  }
  void drawComboBox(juce::Graphics &g, int w, int h, bool, int, int, int, int,
                    juce::ComboBox &box) override {
    auto b = juce::Rectangle<float>(1, 1, w - 2.0f, h - 2.0f);
    juce::ColourGradient inset(juce::Colour(0xff111311).interpolatedWith(palette.bgSection,palette.materialMix),b.getX(),b.getY(),
        juce::Colour(0xff171918).interpolatedWith(palette.bgPanel,palette.materialMix),b.getX(),b.getBottom(),false);
    inset.addColour(.18,juce::Colour(0xff232624).interpolatedWith(palette.bgSection,palette.materialMix));
    inset.addColour(.72,juce::Colour(0xff151816).interpolatedWith(palette.bgPanel,palette.materialMix));
    g.setGradientFill(inset);g.fillRoundedRectangle(b, 5 * scale);
    g.setColour(palette.metalHigh.withAlpha(.15f));
    g.drawRoundedRectangle(b.reduced(scale),4*scale,juce::jmax(.5f,.65f*scale));
    g.setColour((box.isMouseOver(true)||box.hasKeyboardFocus(true)) ? palette.accent.withAlpha(.75f) : juce::Colour(0xff080a09));
    g.drawRoundedRectangle(b, 5 * scale, juce::jmax(.7f,scale));
    juce::Path p;
    const float x = w - 14 * scale, y = h * .5f;
    p.startNewSubPath(x-3.5f*scale,y-1.5f*scale);
    p.lineTo(x,y+2.f*scale);p.lineTo(x+3.5f*scale,y-1.5f*scale);
    g.setColour(box.isEnabled() ? palette.accent.withAlpha(box.isMouseOver(true)||box.hasKeyboardFocus(true)?1.f:.80f) : palette.textDim);
    g.strokePath(p,juce::PathStrokeType(juce::jmax(.9f,1.3f*scale),juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
  }
  juce::Font getPopupMenuFont() override {
    return juce::Font(juce::FontOptions(juce::jmax(11.5f, 12 * scale)));
  }
  void getIdealPopupMenuItemSize(const juce::String &text, bool separator, int,
                                 int &width, int &height) override {
    const int measured=juce::roundToInt(measureLabel(getPopupMenuFont().boldened(),text)+56*scale+4);
    width = juce::jmax(170, juce::roundToInt(190 * scale), measured);
    height = separator ? 4 : juce::jmax(24, juce::roundToInt(29 * scale));
  }
  void drawPopupMenuBackground(juce::Graphics &g, int w, int h) override {
    g.fillAll(palette.surface);
    auto b = juce::Rectangle<float>(1, 1, w - 2.f, h - 2.f);
    juce::ColourGradient menuFace(palette.surface.brighter(.08f),0,b.getY(),palette.bgPanel,0,b.getBottom(),false);
    g.setGradientFill(menuFace);
    g.fillRoundedRectangle(b, 8 * scale);
    g.setColour(palette.edge);
    g.drawRoundedRectangle(b, 8 * scale, scale);
  }
  void drawPopupMenuSectionHeader(juce::Graphics &g,
                                  const juce::Rectangle<int> &area,
                                  const juce::String &text) override {
    g.setColour(palette.textDim);
    g.setFont(juce::Font(juce::FontOptions(juce::jmax(10.5f,11 * scale)).withStyle("Bold")));
    g.drawText(text.toUpperCase(), area.reduced(14 * scale, 0),
               juce::Justification::centredLeft, false);
  }
  void drawPopupMenuItem(juce::Graphics &g, const juce::Rectangle<int> &area,
                         bool separator, bool active, bool highlight,
                         bool ticked, bool submenu, const juce::String &text,
                         const juce::String &, const juce::Drawable *,
                         const juce::Colour *) override {
    auto b = area.toFloat().reduced(6 * scale, 2 * scale);
    if (separator) {
      g.setColour(palette.textDim.withAlpha(.18f));
      g.drawHorizontalLine(area.getCentreY(), b.getX() + 8 * scale,
                           b.getRight() - 8 * scale);
      return;
    }
    if ((highlight||ticked) && active) {
      g.setColour(palette.accent.withAlpha(highlight?.16f:.09f));
      g.fillRoundedRectangle(b, 5 * scale);
    }
    g.setColour((ticked ? palette.bodyText.interpolatedWith(palette.accentDim, .45f)
                        : palette.bodyText).withAlpha(active ? 1.f : .4f));
    g.setFont(ticked ? getPopupMenuFont().boldened() : getPopupMenuFont());
    g.drawFittedText(text,
               b.withTrimmedLeft(9 * scale)
                   .withTrimmedRight(35 * scale)
                   .toNearestInt(),
               juce::Justification::centredLeft, 1, .88f);
    auto check = juce::Rectangle<float>(b.getRight() - 25 * scale,
                                        b.getCentreY() - 8 * scale, 16 * scale,
                                        16 * scale);
    if (submenu) {
      g.setColour(palette.textDim);
      g.drawText(">", check.toNearestInt(), juce::Justification::centred,
                 false);
    } else if (ticked) {
      g.setColour(palette.accentBright);
      g.fillRoundedRectangle(check.withSizeKeepingCentre(7.f*scale,7.f*scale),1.f*scale);
    }
  }
  juce::Font getComboBoxFont(juce::ComboBox &) override {
    return juce::Font(juce::FontOptions(juce::jmax(10.f,13 * scale)));
  }
  void positionComboBoxText(juce::ComboBox &box, juce::Label &label) override {
    const bool key = static_cast<bool>(box.getProperties().getWithDefault("keyReadout", false));
    const auto inset = juce::roundToInt((key ? 6 : 12) * scale);
    const auto arrow = juce::roundToInt(18 * scale);
    label.setBounds(inset, 1, juce::jmax(1, box.getWidth() - inset - arrow),
                    box.getHeight() - 2);
    label.setBorderSize(juce::BorderSize<int>(0));
    label.setMinimumHorizontalScale(.75f);
    label.setFont(getComboBoxFont(box));
  }
  juce::Font getLabelFont(juce::Label &label) override {
    if (auto* box=dynamic_cast<juce::ComboBox*>(label.getParentComponent()))
      return getComboBoxFont(*box);
    if (static_cast<bool>(label.getProperties().getWithDefault("compactReadout",false)))
      return juce::Font(juce::FontOptions(juce::jmax(10.f,13*scale)).withStyle("Bold"));
    if (static_cast<bool>(label.getProperties().getWithDefault("majorReadout", false)))
      return juce::Font(juce::FontOptions(juce::jmax(12.f,21 * scale)).withStyle("Bold"));
    return juce::Font(juce::FontOptions(
        dynamic_cast<juce::Slider *>(label.getParentComponent()) ? 13 * scale
                                                                 : 12 * scale));
  }

private:
  // Filled presentation is cached once per editor; original image remains intact.
  juce::Image emblem;
  juce::Image dialSurface;
  std::array<juce::Image,5> dialSurfaces{};
  int currentTheme=0;
  unsigned dialBuildCount=0;
  float scale = 1;
};
} // namespace humtune
