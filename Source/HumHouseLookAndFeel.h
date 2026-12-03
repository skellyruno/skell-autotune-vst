#pragma once
#include "SkellyTuneRunes.h"
#include "BlenderArtwork.h"
#include <JuceHeader.h>
#include <cmath>

namespace humtune {
// Glyph bounds use actual font metrics, including long scale names.
inline float measureLabel(const juce::Font& font, const juce::String& text) {
  juce::GlyphArrangement glyphs;
  glyphs.addLineOfText(font,text,0.f,0.f);
  return glyphs.getBoundingBox(0,-1,true).getWidth();
}
struct Palette {
  juce::Colour body{0xffdedbd1}, surface{0xffebe8df}, edge{0xffaba99e},
      bodyText{0xff252b26};
  juce::Colour metalHigh{0xffe4e4dc}, metalLow{0xff787e77};
  juce::Colour bgDark{0xff080e0b}, bgDeep{0xff030806}, bgPanel{0xff101713},
      bgSection{0xff18221c};
  juce::Colour accent{0xff75ce40}, accentBright{0xffacfa78},
      accentDim{0xff3b713a}, accentDeep{0xff1b3320};
  juce::Colour textBright{0xffedf2e9}, textDim{0xffa0afa4},
      textValue{0xffb8fa95};
  juce::Colour heatCold{0xffdbe9df}, heatWarm{0xff8fe85e};
};
class HumHouseLookAndFeel : public juce::LookAndFeel_V4 {
public:
  Palette palette;
  float illumination = .6f, flare = 0, lightPhase = 0;
  HumHouseLookAndFeel() {
    emblem=juce::Drawable::createFromImageData(
        SkellyTuneRunes::skell_emblem_png,SkellyTuneRunes::skell_emblem_pngSize);
    setTheme(0);
  }
  void setScale(float value) { scale = juce::jmax(0.1f, value); }
  float getScale() const { return scale; }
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
      palette.edge = juce::Colour(0xff285c35);
      palette.bodyText = juce::Colour(0xffdcffdc);
      palette.accent = juce::Colour(0xff48ff67);
      palette.accentBright = juce::Colour(0xffb0ff86);
      palette.accentDim = juce::Colour(0xff287b3e);
      palette.accentDeep = juce::Colour(0xff0a3116);
      palette.heatWarm = palette.accentBright;
      palette.textValue = palette.accentBright;
    } else if (theme == 3) {
      palette.body = juce::Colour(0xffc9c1ae);
      palette.surface = juce::Colour(0xffddd5c3);
      palette.edge = juce::Colour(0xffa69c87);
      palette.bodyText = juce::Colour(0xff292c23);
      palette.metalHigh = juce::Colour(0xffe1dac7);
      palette.metalLow = juce::Colour(0xff817d6d);
      palette.accent = juce::Colour(0xffa1ca48);
      palette.accentBright = juce::Colour(0xffc5ef75);
      palette.heatWarm = palette.accentBright;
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
      g.setFont(juce::Font(juce::FontOptions(juce::jmax(10.5f,15 * scale))));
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
    const bool small = static_cast<bool>(slider.getProperties().getWithDefault("blackDial", false));
    const bool bipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolarDial", false));
    const float cx = x + w * .5f, cy = y + h * .5f;
    const float r = juce::jmin(w, h) * .455f;
    if (r <= 0.0f) return;
    const float unit = r / 62.0f;
    const float angle = start + position * (end - start);
    const float centre = start + .5f * (end - start);
    const auto active = slider.isEnabled() ? palette.accentBright : palette.textDim;
    const auto ring = [&](float radius, float a, float b, juce::Colour colour, float thickness) {
      if (b - a <= 1.0e-5f) return;
      juce::Path path;
      path.addCentredArc(cx, cy, radius, radius, 0.0f, a, b, true);
      g.setColour(colour);
      g.strokePath(path, juce::PathStrokeType(thickness,
          juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    if (small) {
      // Recessed matte black cap within the panel's mounting pocket.
      const float face = r * .83f;
      juce::ColourGradient insetFace(juce::Colour(0xff292c2a), cx, cy-face,
          juce::Colour(0xff070908), cx, cy+face, false);
      insetFace.addColour(.55, juce::Colour(0xff131614));
      g.setGradientFill(insetFace);
      g.fillEllipse(cx-face, cy-face, 2*face, 2*face);
      g.setColour(juce::Colour(0xff3b403d));
      g.drawEllipse(cx-face, cy-face, 2*face, 2*face, .65f);
      ring(r*.94f, start, end, juce::Colour(0xff242924), .65f);
      ring(r*.94f, juce::jmin(centre,angle), juce::jmax(centre,angle),
          active.withAlpha(.66f), .95f);
      g.setColour(active.withAlpha(.9f));
      g.drawLine(cx+std::sin(angle)*face*.42f, cy-std::cos(angle)*face*.42f,
                 cx+std::sin(angle)*face*.87f, cy-std::cos(angle)*face*.87f,
                 juce::jmax(.8f,1.35f*scale));
      if (slider.isMouseOverOrDragging() || slider.hasKeyboardFocus(true)) {
        g.setColour(active.withAlpha(.6f));
        g.drawEllipse(cx-r, cy-r, 2*r, 2*r, .8f);
      }
      return;
    }
    // Smooth turned-metal collar, matte face and one clear position index.
    // No lathe rings, spokes, grip cuts, centre badge or decorative face marks.
    g.setColour(juce::Colours::black.withAlpha(.7f));
    g.fillEllipse(cx-r, cy-r+2*unit, 2*r, 2*r);
    juce::ColourGradient bezel(juce::Colour(0xffa7aaa7), cx-r, cy-r,
        juce::Colour(0xff181b19), cx+r, cy+r, false);
    bezel.addColour(.48, juce::Colour(0xff4b4e4c));
    g.setGradientFill(bezel);
    g.fillEllipse(cx-r, cy-r, 2*r, 2*r);
    const float inset = r * .92f;
    g.setColour(juce::Colour(0xff080a09));
    g.fillEllipse(cx-inset, cy-inset, 2*inset, 2*inset);
    const float track = r * .84f;
    ring(track, start, end, juce::Colour(0xff252b27), juce::jmax(1.0f, 3.3f*unit));
    const float from = bipolar ? centre : start;
    ring(track, juce::jmin(from,angle), juce::jmax(from,angle),
         active.withAlpha(.22f + .14f*illumination), juce::jmax(1.5f, 7.0f*unit));
    ring(track, juce::jmin(from,angle), juce::jmax(from,angle),
         active, juce::jmax(1.0f, 2.5f*unit));
    const float face = r * .73f;
    // A narrow bevel adds depth without decorating the cap.
    juce::ColourGradient bevel(juce::Colour(0xffd3d6d3), cx-face, cy-face,
        juce::Colour(0xff333936), cx+face, cy+face, false);
    bevel.addColour(.5, juce::Colour(0xff747a76));
    g.setGradientFill(bevel);
    g.fillEllipse(cx-face, cy-face, 2*face, 2*face);
    const float capR = face*.955f;
    juce::ColourGradient cap(juce::Colour(0xffaeb4b1), cx-face*.33f, cy-face,
        juce::Colour(0xff535a56), cx+face*.45f, cy+face, false);
    cap.addColour(.22, juce::Colour(0xff969e99));
    cap.addColour(.70, juce::Colour(0xff666e69));
    g.setGradientFill(cap);
    g.fillEllipse(cx-capR, cy-capR, 2*capR, 2*capR);
    juce::ColourGradient specular(juce::Colours::white.withAlpha(.085f), cx-capR*.35f, cy-capR*.65f,
        juce::Colours::white.withAlpha(0.0f), cx+capR*.66f, cy+capR*.55f, true);
    g.setGradientFill(specular);
    g.fillEllipse(cx-capR,cy-capR,2*capR,2*capR);
    if (skellytune::visual::available()) {
      // Rendered physical metal cap fills the existing rotary face only.
      const float imageR=face*1.1765f; // Blender cylinder radius 2.38 / 2.8
      g.drawImage(skellytune::visual::tile(19),
          juce::Rectangle<float>(cx-imageR,cy-imageR,2*imageR,2*imageR));
    }
    g.setColour(juce::Colours::black.withAlpha(.65f));
    g.drawEllipse(cx-face, cy-face, 2*face, 2*face, juce::jmax(.65f,1.2f*unit));
    ring(face*.98f, -1.55f, .35f, juce::Colours::white.withAlpha(.40f),
         juce::jmax(.6f,1.3f*unit));
    if (bipolar) {
      g.setColour(palette.textDim);
      g.drawLine(cx+std::sin(centre)*r*.92f, cy-std::cos(centre)*r*.92f,
                 cx+std::sin(centre)*r*.99f, cy-std::cos(centre)*r*.99f,
                 juce::jmax(.7f,1.1f*unit));
    }
    g.setColour(juce::Colours::black.withAlpha(.5f));
    g.drawLine(cx+std::sin(angle)*face*.56f+unit, cy-std::cos(angle)*face*.56f+unit,
               cx+std::sin(angle)*face*.89f+unit, cy-std::cos(angle)*face*.89f+unit,
               juce::jmax(1.3f,3.5f*unit));
    g.setColour(juce::Colours::white);
    g.drawLine(cx+std::sin(angle)*face*.56f, cy-std::cos(angle)*face*.56f,
               cx+std::sin(angle)*face*.89f, cy-std::cos(angle)*face*.89f,
               juce::jmax(1.0f,2.4f*unit));
    if (slider.isMouseOverOrDragging() || slider.hasKeyboardFocus(true)) {
      g.setColour(active.withAlpha(.8f));
      g.drawEllipse(cx-r, cy-r, 2*r, 2*r, juce::jmax(.8f,1.4f*unit));
    }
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
      auto b = button.getLocalBounds().toFloat().reduced(.65f * scale);
      juce::ColourGradient darkFace(juce::Colour(0xff242a26), b.getX(), b.getY(),
                                    juce::Colour(0xff040706), b.getX(), b.getBottom(), false);
      g.setGradientFill(darkFace);
      g.fillRoundedRectangle(b, 3 * scale);
      g.setColour((hover || button.hasKeyboardFocus(true))
                  ? palette.accentBright : juce::Colour(0xff363d38));
      g.drawRoundedRectangle(b, 3 * scale, .85f * scale);
      if (down) {
        g.setColour(juce::Colours::black.withAlpha(.24f));
        g.fillRoundedRectangle(b.reduced(scale), 2 * scale);
      }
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
            b.getWidth() * ((i % 6 == 0 || i % 6 == 5) ? .32f : .43f);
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
      g.setColour(palette.bodyText);
      g.fillPath(gear);
      g.setColour(palette.body);
      g.fillEllipse(c.x - 4 * scale, c.y - 4 * scale, 8 * scale, 8 * scale);
      return;
    }
    if (static_cast<bool>(
            button.getProperties().getWithDefault("themeEmblem", false))) {
      juce::Graphics::ScopedSaveState state(g);
      const auto bounds=button.getLocalBounds().toFloat();
      // The owner-confirmed skull-and-crossbones PNG is embedded verbatim, not the old
      // Skell Studio EXE skull or a regenerated approximation.
      if (emblem)
        emblem->drawWithin(g,bounds.reduced(1.5f*scale,1.5f*scale),
            juce::RectanglePlacement::centred,button.isEnabled()?1.f:.45f);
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
      const float arm = 3.0f * scale;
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
    g.setColour(box.isMouseOver(true) ? palette.accent : palette.edge);
    g.drawRoundedRectangle(b, 6 * scale, 1 * scale);
    juce::Path p;
    const float x = w - 14 * scale, y = h * .5f;
    p.addTriangle(x - 4 * scale, y - 2 * scale, x + 4 * scale, y - 2 * scale, x,
                  y + 3 * scale);
    g.setColour(box.isEnabled() ? palette.accent : palette.textDim);
    g.fillPath(p);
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
  // Instance lifetime follows the editor/message manager, never static JUCE teardown.
  std::unique_ptr<juce::Drawable> emblem;
  float scale = 1;
};
} // namespace humtune
