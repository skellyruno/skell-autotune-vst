#pragma once
#include "SkellyTuneRunes.h"
#include "BlenderArtwork.h"
#include "BrandMark.h"
#include "SkelliereDialArt.h"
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
inline juce::Image makeFilledEmblem() {
  const auto source=juce::ImageCache::getFromMemory(
      SkellyTuneRunes::skell_emblem_png,SkellyTuneRunes::skell_emblem_pngSize);
  constexpr int n=skellytune::brand::size;
  if(!source.isValid() || source.getWidth()!=n || source.getHeight()!=n)return source;
  skellytune::brand::Alpha original{};
  for(int y=0;y<n;++y)for(int x=0;x<n;++x)
    original[static_cast<size_t>(y*n+x)]=source.getPixelAt(x,y).getAlpha();
  const auto inside=skellytune::brand::silhouette(original);
  auto filled=source.createCopy();
  for(int y=0;y<n;++y)for(int x=0;x<n;++x)
    if(inside[static_cast<size_t>(y*n+x)]) {
      const auto ink=skellytune::brand::faceInk(static_cast<float>(x),static_cast<float>(y));
      filled.setPixelAt(x,y,juce::Colour(skellytune::brand::green).interpolatedWith(juce::Colours::black,ink));
    }
  return filled;
}
struct Palette {
  juce::Colour body{0xffdedbd1}, surface{0xffebe8df}, edge{0xffaba99e},
      bodyText{0xff252b26};
  juce::Colour metalHigh{0xffe4e4dc}, metalLow{0xff787e77};
  juce::Colour bgDark{0xff080e0b}, bgDeep{0xff030806}, bgPanel{0xff101713},
      bgSection{0xff18221c};
  juce::Colour accent{skellytune::brand::green}, accentBright{skellytune::brand::green},
      accentDim{0xff187a0b}, accentDeep{0xff0b2f05};
  juce::Colour textBright{0xffedf2e9}, textDim{0xffa0afa4},
      textValue{skellytune::brand::green};
  juce::Colour heatCold{0xffdbe9df}, heatWarm{skellytune::brand::green};
};
class HumHouseLookAndFeel : public juce::LookAndFeel_V4 {
public:
  Palette palette;
  float illumination = .6f, flare = 0, lightPhase = 0;
  HumHouseLookAndFeel() {
    emblem=makeFilledEmblem();
    if(emblem.isValid() && emblem.getWidth()==220 && emblem.getHeight()==220)
      emblem=emblem.getClippedImage({20,20,192,184});
    setTheme(0);
  }
  void setScale(float value) { scale = juce::jmax(0.1f, value); }
  float getScale() const { return scale; }
  unsigned dialCacheBuilds() const noexcept { return dialBuildCount; }
  void setTheme(int theme) {
    palette = Palette{};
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
    palette.bgPanel = juce::Colour(0xff090909);
    palette.bgSection = juce::Colour(0xff111111);
    palette.surface = theme == 0 ? juce::Colour(0xff111111)
                    : theme == 1 ? juce::Colour(0xff0c0c0c)
                    : theme == 2 ? juce::Colour(0xff080808)
                                 : juce::Colour(0xff171717);
    // Previous theme 0/3 used dark label text on light surfaces.
    // New near-black material requires bright labels across all themes.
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
  void drawLinearSlider(juce::Graphics &g, int x, int y, int w, int h,
                        float position, float minimum, float maximum,
                        juce::Slider::SliderStyle style, juce::Slider &slider) override {
    if (static_cast<bool>(slider.getProperties().getWithDefault("referenceReadout", false))) {
      g.setColour(palette.textValue);
      g.setFont(juce::Font(juce::FontOptions(juce::jmax(10.5f,15 * scale)).withStyle("Bold")));
      g.drawFittedText(slider.getTextFromValue(slider.getValue()), x, y, w, h,
                       juce::Justification::centred, 1, .85f);
      return;
    }
    LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, position, minimum,
                                     maximum, style, slider);
  }
  void drawRotarySlider(juce::Graphics &g, int x, int y, int w, int h,
                        float position, float start, float end,
                        juce::Slider &slider) override {
    using namespace skellytune::rackdial;
    const bool small=static_cast<bool>(slider.getProperties().getWithDefault("blackDial",false));
    const bool bipolar=static_cast<bool>(slider.getProperties().getWithDefault("bipolarDial",false));
    const float cx=x+w*.5f,cy=y+h*.5f,size=float(juce::jmin(w,h));
    // Larger control travel visually, not physically: the cap, socket, scale
    // and contact shadow fit inside the existing slider hit area at every size.
    const float capR=size*(small?.375f:.398f);
    if(capR<=0.f)return;
    const float angle=start+position*(end-start);
    const auto active=slider.isEnabled()?palette.accentBright:palette.textDim;
    if(!rackDialReady && necromancerArtworkReady()) {
      rackDialReady=litNecroCap().isValid()&&necroEngraving().isValid()
                    &&necroEngraving(true).isValid()&&capMount().isValid();
      if(rackDialReady)++dialBuildCount;
    }
    juce::Graphics::ScopedSaveState state(g);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    const auto disc=[&](float r){return juce::Rectangle<float>(cx-r,cy-r,2*r,2*r);};
    // A dark counterbore provides a clean physical boundary without a bright
    // decorative circle. The miniature dial keeps its own uncluttered face.
    g.setColour(juce::Colour(0xff030504));g.fillEllipse(disc(capR*1.085f));
    g.setColour(juce::Colour(0xff343b37));g.drawEllipse(disc(capR*1.075f),juce::jmax(.5f,capR*.014f));
    const float shadowR=capR*192.f/132.f;
    g.drawImage(capMount(),disc(shadowR));
    if(small)g.drawImage(litNecroCap(),disc(capR));
    else paintNecromancerCap(g,cx,cy,capR,position,false);
    const auto arc=[&](float radius,float lo,float hi,juce::Colour colour,float stroke){
      if(hi-lo<.0001f)return;
      juce::Path line;line.addCentredArc(cx,cy,radius,radius,0,lo,hi,true);
      g.setColour(colour);g.strokePath(line,juce::PathStrokeType(stroke,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    };
    // Restrained scale: thin engraved travel, brighter major graduations,
    // only one luminous cursor. Never crowd the small bipolar control.
    const float origin=bipolar?start+.5f*(end-start):start;
    const float track=capR*1.205f;
    if(!small){
      arc(track,start,end,juce::Colour(0xff303733),juce::jmax(.65f,capR*.018f));
      arc(track,juce::jmin(origin,angle),juce::jmax(origin,angle),active.withAlpha(.34f),juce::jmax(.8f,capR*.026f));
    }
    const int marks=small?2:10;
    for(int k=0;k<=marks;++k){
      const float a=start+(end-start)*float(k)/float(marks);
      const float sn=std::sin(a),cs=-std::cos(a);
      const bool major=k==0||k==marks/2||k==marks;
      g.setColour(major?juce::Colour(0xffa7b1aa):juce::Colour(0xff717d75));
      const float inner=small?1.09f:(major?1.095f:1.13f);
      const float outer=small?1.22f:1.175f;
      g.drawLine(cx+sn*capR*inner,cy+cs*capR*inner,cx+sn*capR*outer,cy+cs*capR*outer,
          juce::jmax(.65f,capR*(major?.030f:.021f)));
    }
    // A machined slot with a green inlay, physically separate from the logo.
    // The tip is sufficiently wide to remain visible at 60% scale.
    const float sn=std::sin(angle),cs=-std::cos(angle);
    const float inside=small?.30f:.50f, outside=.83f;
    const auto stroke=[&](juce::Colour c,float width){g.setColour(c);g.drawLine(cx+sn*capR*inside,cy+cs*capR*inside,
           cx+sn*capR*outside,cy+cs*capR*outside,width);};
    stroke(juce::Colour(0xff030504),juce::jmax(2.f,capR*.105f));
    stroke(active,juce::jmax(1.25f,capR*.059f));
    if(slider.isMouseOverOrDragging()||slider.hasKeyboardFocus(true))
      arc(capR*1.055f,start,end,active.withAlpha(.48f),juce::jmax(.65f,capR*.016f));
  }

  juce::Button *createSliderButton(juce::Slider &, bool up) override {
    auto *button = new juce::TextButton(up ? "+" : "-");
    button->getProperties().set("referenceStep", true);
    return button;
  }
  void drawToggleButton(juce::Graphics &g, juce::ToggleButton &button,
                        bool hover, bool) override {
    auto b = button.getLocalBounds().toFloat().reduced(2 * scale);
    const bool on = button.getToggleState();
    if (static_cast<bool>(
            button.getProperties().getWithDefault("powerButton", false))) {
      juce::ColourGradient rim(palette.metalHigh, b.getX(), b.getY(),
                               palette.metalLow, b.getRight(), b.getBottom(),
                               false);
      g.setGradientFill(rim);
      g.fillEllipse(b);
      b.reduce(3 * scale, 3 * scale);
      g.setColour(palette.bgDark);
      g.fillEllipse(b);
      g.setColour(on ? palette.accentBright : palette.textDim);
      g.drawEllipse(b, 1.5f * scale);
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
      const auto b = button.getLocalBounds().toFloat();
      const auto c = b.getCentre();
      juce::Path gear;
      for (int i = 0; i < 48; ++i) {
        const float angle = i * juce::MathConstants<float>::twoPi / 48;
        const float r =
            b.getWidth() * ((i % 6 == 0 || i % 6 == 5) ? .265f : .355f);
        const auto point =
            c + juce::Point<float>(std::sin(angle) * r, -std::cos(angle) * r);
        if (i == 0)
          gear.startNewSubPath(point);
        else
          gear.lineTo(point);
      }
      gear.closeSubPath();
      if (hover || button.hasKeyboardFocus(true)) {
        g.setColour(palette.bodyText.withAlpha(.14f));
        g.fillRoundedRectangle(b.reduced(scale), 5 * scale);
      }
      g.setColour(hover ? palette.accentBright : palette.textDim);
      g.fillPath(gear);
      g.setColour(palette.body);
      g.fillEllipse(c.x - 3.5f * scale, c.y - 3.5f * scale, 7 * scale, 7 * scale);
      return;
    }
    if (static_cast<bool>(
            button.getProperties().getWithDefault("themeEmblem", false))) {
      juce::Graphics::ScopedSaveState state(g);
      const auto bounds=button.getLocalBounds().toFloat();
      // Unboxed canonical mark. No second tile competes with the header.
      if(emblem.isValid()) {
        g.setOpacity(button.isEnabled()?1.f:.45f);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(emblem,bounds.reduced(.7f*scale,.7f*scale),juce::RectanglePlacement::centred);
        g.setOpacity(1.f);
      }
      if (button.isMouseOver() || button.hasKeyboardFocus(true)) {
        g.setColour(palette.accentBright.withAlpha(.75f));
        g.drawRoundedRectangle(bounds.reduced(.8f*scale),4.f*scale,juce::jmax(.65f,scale));
      }
      return;
    }

    const auto b = button.getLocalBounds().toFloat().reduced(.8f * scale);
    const int key =
        static_cast<int>(button.getProperties().getWithDefault("pianoKey", 0));
    const bool target = static_cast<bool>(
        button.getProperties().getWithDefault("target", false));
    const bool allowed = button.getToggleState() && button.isEnabled();
    const bool black = key == 2;
    const float inset = down ? 2.0f * scale : 0.0f;
    auto face = b.withTrimmedTop(inset);
    juce::Colour top =
        black ? juce::Colour(0xff35403a) : juce::Colour(0xfff8f7f0);
    juce::Colour bottom =
        black ? juce::Colour(0xff101713) : juce::Colour(0xffd2d5cd);
    // Scale exclusions need to be immediately legible, not indicated
    // only by a tiny grey dash. Preserve ivory/ebony distinction.
    if (key!=0 && !allowed) {
      // The previous black-key lower gradient blended TOWARD a brighter
      // grey: at one third height the contrast was only ~0.009. Both
      // stops now darken monotonically. White keys remain ivory.
      top=black?juce::Colour(0xff17221b):juce::Colour(0xffbbc1b7);
      bottom=black?juce::Colour(0xff060d09):juce::Colour(0xff9ea89d);
    }
    if (target && button.isEnabled() && allowed) {
      top = top.interpolatedWith(palette.accentBright, .46f);
      bottom = bottom.interpolatedWith(palette.accent, .70f);
    }
    if (down)
      bottom = bottom.darker(.12f);
    g.setGradientFill(juce::ColourGradient(top, face.getX(), face.getY(),
                                           bottom, face.getX(),
                                           face.getBottom(), false));
    g.fillRoundedRectangle(face, 3 * scale);
    // A narrow side bevel and material falloff give keys depth at every scale.
    juce::ColourGradient sideShade(juce::Colours::black.withAlpha(black ? .28f : .09f),
        face.getX(), face.getY(), juce::Colours::transparentBlack,
        face.getX()+face.getWidth()*.22f, face.getY(), false);
    g.setGradientFill(sideShade);
    g.fillRoundedRectangle(face, 3 * scale);
    // A narrow lower lip and recessed edges give each key physical depth.
    g.setColour(black ? juce::Colour(0xff020704) : juce::Colour(0xffa4aea2));
    g.fillRoundedRectangle(
        face.withTop(face.getBottom() - (black ? 7 : 5) * scale), 2 * scale);
    g.setColour(juce::Colours::white.withAlpha(black ? .16f : .65f));
    g.drawLine(face.getX() + 3 * scale, face.getY() + 2 * scale,
               face.getRight() - 3 * scale, face.getY() + 2 * scale, scale);
    g.setColour(juce::Colours::black.withAlpha(black ? .6f : .14f));
    g.drawRoundedRectangle(face.reduced(.5f * scale), 3 * scale, scale);
    if ((hover || button.hasKeyboardFocus(true)) && button.isEnabled()) {
      g.setColour(palette.accent.withAlpha(.85f));
      g.drawRoundedRectangle(face.reduced(scale), 3 * scale, 1.6f * scale);
    }
    if (key != 0) {
      const float y = face.getBottom() - 30 * scale;
      g.setColour(allowed ? (black ? palette.accentBright : palette.accentDim)
                          : (black ? juce::Colour(0xff737f77)
                                   : juce::Colour(0xff59675d)));
      g.fillRoundedRectangle(face.getCentreX() - 7 * scale, y, 14 * scale,
                             3.2f * scale, 1.5f * scale);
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
    g.setColour(palette.bgDark);
    g.fillRoundedRectangle(b, 6 * scale);
    g.setColour((box.isMouseOver(true)||box.hasKeyboardFocus(true)) ? palette.accent : palette.edge);
    g.drawRoundedRectangle(b, 6 * scale, 1 * scale);
    juce::Path p;
    const float x = w - 14 * scale, y = h * .5f;
    p.startNewSubPath(x-3.5f*scale,y-1.5f*scale);
    p.lineTo(x,y+2.f*scale);p.lineTo(x+3.5f*scale,y-1.5f*scale);
    g.setColour(box.isEnabled() ? palette.accent : palette.textDim);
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
    g.setColour(palette.surface);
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
    if (highlight && active) {
      g.setColour(palette.accent.withAlpha(.16f));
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
      juce::Path tick;
      tick.startNewSubPath(check.getX() + 2 * scale, check.getCentreY());
      tick.lineTo(check.getCentreX() - scale, check.getBottom() - 4 * scale);
      tick.lineTo(check.getRight() - 2 * scale, check.getY() + 4 * scale);
      g.setColour(palette.accentBright);
      g.strokePath(tick, juce::PathStrokeType(1.8f * scale));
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
      return juce::Font(juce::FontOptions(juce::jmax(9.5f,12*scale)).withStyle("Bold"));
    if (static_cast<bool>(label.getProperties().getWithDefault("majorReadout", false)))
      return juce::Font(juce::FontOptions(21 * scale).withStyle("Bold"));
    return juce::Font(juce::FontOptions(
        dynamic_cast<juce::Slider *>(label.getParentComponent()) ? 13 * scale
                                                                 : 12 * scale));
  }

private:
  // Filled presentation is cached once per editor; original image remains intact.
  juce::Image emblem;
  bool rackDialReady=false;
  unsigned dialBuildCount=0;
  float scale = 1;
};
} // namespace humtune
