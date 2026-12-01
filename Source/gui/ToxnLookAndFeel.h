#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "ParamDefs.h"

namespace toxn::ui
{
/** One colour theme: the accent, its lighter and darker ends, and a deep tint for fills. */
struct Theme
{
    const char* name;
    juce::Colour acc, hi, lo, deep;
    juce::Colour dim (float k = 0.55f) const;   // the accent pulled towards the background
};

namespace col
{
    const juce::Colour bg     { 14, 14, 16 };
    const juce::Colour panel  { 23, 23, 27 };
    const juce::Colour panel2 { 30, 30, 38 };
    const juce::Colour well   { 16, 16, 20 };
    const juce::Colour edge   { 40, 40, 48 };
    const juce::Colour edge2  { 52, 52, 62 };
    const juce::Colour text   { 236, 236, 240 };
    const juce::Colour label  { 176, 176, 188 };
    const juce::Colour muted  { 126, 126, 140 };
    const juce::Colour faint  { 90, 90, 102 };

    constexpr int numThemes = 3;
    /** 0 Lava Red (the default), 1 Acid Lime, 2 Chrome. */
    const Theme& theme (int i);
}

class ToxnLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ToxnLookAndFeel();

    void setTheme (int index);
    int getThemeIndex() const noexcept { return themeIndex; }
    const Theme& theme() const noexcept { return col::theme (themeIndex); }

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;

    enum class Weight { light, regular, medium, bold, extraBold, displayBlack };
    /** Inter (embedded) at a given point height, with optional letter spacing in points. */
    static juce::Font inter (Weight w, float size, float tracking = 0.0f);
    static juce::Typeface::Ptr typeface (Weight w);

private:
    int themeIndex = 0;
};

/** The theme of whatever window a component is in. Read at paint time, so a theme change shows everywhere at once. */
const Theme& themeOf (const juce::Component& c);

using W = ToxnLookAndFeel::Weight;
/** Draws text whose top sits at y. align: -1 left of x, 0 centred on x, 1 right of x. Returns the right edge. */
float text (juce::Graphics& g, float x, float y, const juce::String& t, juce::Colour c, float size, W w, int align = -1, float tracking = 0.0f);
/** A rounded panel. */
void drawPanel (juce::Graphics&, juce::Rectangle<float> r, juce::Colour fill = col::panel, juce::Colour edge = col::edge, float radius = 6.0f);
/** A soft glow around a rounded rectangle. */
void drawGlow (juce::Graphics&, juce::Rectangle<float> r, juce::Colour c, float radius, float spread, float strength = 1.0f);
/** A path stroked with a glow under it. */
void strokeGlow (juce::Graphics&, const juce::Path& p, juce::Colour c, float width, float glow = 1.0f);
/** The power symbol. */
void drawPower (juce::Graphics&, juce::Point<float> c, juce::Colour colour, float r = 5.5f);
/** Segmented level meter, bottom up. level and peak are 0..1. */
void segMeter (juce::Graphics&, juce::Rectangle<float> r, float level, int n, juce::Colour lo, juce::Colour mid, juce::Colour top,
               float gap = 1.6f, float peak = -1.0f);
} // namespace toxn::ui
