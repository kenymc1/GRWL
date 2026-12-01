#include "ToxnLookAndFeel.h"
#include "BinaryData.h"

namespace toxn::ui
{
juce::Colour Theme::dim (float k) const { return acc.interpolatedWith (col::bg, k); }

const Theme& col::theme (int i)
{
    static const Theme t[numThemes] = {
        { "LAVA RED",  { 255, 64, 36 },   { 255, 168, 120 }, { 200, 16, 24 },  { 82, 16, 12 } },
        { "ACID LIME", { 166, 255, 36 },  { 222, 255, 150 }, { 86, 196, 0 },   { 30, 62, 8 } },
        { "CHROME",    { 196, 214, 236 }, { 250, 252, 255 }, { 112, 128, 156 }, { 40, 46, 58 } },
    };
    return t[juce::jlimit (0, numThemes - 1, i)];
}

const Theme& themeOf (const juce::Component& c)
{
    if (auto* l = dynamic_cast<ToxnLookAndFeel*> (&c.getLookAndFeel())) return l->theme();
    return col::theme (0);
}

ToxnLookAndFeel::ToxnLookAndFeel()
{
    if (auto tf = typeface (Weight::regular)) setDefaultSansSerifTypeface (tf);
    setTheme (0);
}

void ToxnLookAndFeel::setTheme (int index)
{
    themeIndex = juce::jlimit (0, col::numThemes - 1, index);
    const auto& t = theme();
    setColour (juce::ResizableWindow::backgroundColourId, col::bg);
    setColour (juce::Label::textColourId, col::text);
    setColour (juce::TextButton::buttonColourId, col::panel2);
    setColour (juce::TextButton::buttonOnColourId, t.acc);
    setColour (juce::TextButton::textColourOffId, col::text.withAlpha (0.85f));
    setColour (juce::TextButton::textColourOnId, juce::Colour (18, 12, 14));
    setColour (juce::TooltipWindow::backgroundColourId, col::panel2);
    setColour (juce::TooltipWindow::textColourId, col::text);
    setColour (juce::PopupMenu::backgroundColourId, col::panel2);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::headerTextColourId, t.hi);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, t.lo);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::AlertWindow::backgroundColourId, col::panel);
    setColour (juce::AlertWindow::textColourId, col::text);
    setColour (juce::AlertWindow::outlineColourId, t.acc);
    setColour (juce::TextEditor::backgroundColourId, col::bg);
    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::outlineColourId, col::edge);
    setColour (juce::TextEditor::focusedOutlineColourId, t.acc);
    setColour (juce::CaretComponent::caretColourId, t.hi);
}

juce::Typeface::Ptr ToxnLookAndFeel::typeface (Weight w)
{
    static juce::Typeface::Ptr faces[6];
    auto& f = faces[(int) w];
    if (f == nullptr)
    {
        switch (w)
        {
            case Weight::light:        f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterLight_otf, BinaryData::InterLight_otfSize); break;
            case Weight::regular:      f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_otf, BinaryData::InterRegular_otfSize); break;
            case Weight::medium:       f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_otf, BinaryData::InterMedium_otfSize); break;
            case Weight::bold:         f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_otf, BinaryData::InterBold_otfSize); break;
            case Weight::extraBold:    f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterExtraBold_otf, BinaryData::InterExtraBold_otfSize); break;
            case Weight::displayBlack: f = juce::Typeface::createSystemTypefaceFor (BinaryData::InterDisplayBlack_otf, BinaryData::InterDisplayBlack_otfSize); break;
        }
    }
    return f;
}

juce::Font ToxnLookAndFeel::inter (Weight w, float size, float tracking)
{
    auto tf = typeface (w);
    auto o = tf != nullptr ? juce::FontOptions (tf) : juce::FontOptions();
    o = o.withPointHeight (size);
    if (std::abs (tracking) > 0.0f) o = o.withKerningFactor (tracking / size);
    return juce::Font (o);
}

float text (juce::Graphics& g, float x, float y, const juce::String& t, juce::Colour c, float size, W w, int align, float tracking)
{
    const auto f = ToxnLookAndFeel::inter (w, size, tracking);
    const float tw = juce::GlyphArrangement::getStringWidth (f, t);
    const float left = align < 0 ? x : (align == 0 ? x - tw * 0.5f : x - tw);
    g.setColour (c);
    g.setFont (f);
    g.drawSingleLineText (t, juce::roundToInt (left), juce::roundToInt (y + f.getAscent()));
    return left + tw;
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour edge, float radius)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (edge);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

void drawGlow (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float radius, float spread, float strength)
{
    for (int i = 6; i >= 1; --i)
    {
        const float k = (float) i / 6.0f;
        g.setColour (c.withAlpha (0.04f * strength * (1.0f - k * 0.6f)));
        g.fillRoundedRectangle (r.expanded (spread * k), radius + spread * k);
    }
}

void strokeGlow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float glow)
{
    if (glow > 0.0f)
    {
        g.setColour (c.withAlpha (0.10f * glow));
        g.strokePath (p, juce::PathStrokeType (width * 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.withAlpha (0.22f * glow));
        g.strokePath (p, juce::PathStrokeType (width * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void drawPower (juce::Graphics& g, juce::Point<float> c, juce::Colour colour, float r)
{
    juce::Path p;
    p.addCentredArc (c.x, c.y, r, r, 0.0f, juce::degreesToRadians (35.0f), juce::degreesToRadians (325.0f), true);
    p.startNewSubPath (c.x, c.y - r - 1.5f);
    p.lineTo (c.x, c.y - 1.0f);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void segMeter (juce::Graphics& g, juce::Rectangle<float> r, float level, int n, juce::Colour lo, juce::Colour mid, juce::Colour top,
               float gap, float peak)
{
    const float seg = (r.getHeight() - gap * (float) (n - 1)) / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float t = ((float) i + 0.5f) / (float) n;
        const bool lit = t <= level || (peak >= 0.0f && std::abs (t - peak) < 0.5f / (float) n);
        const auto c = t < 0.7f ? lo.interpolatedWith (mid, t / 0.7f) : mid.interpolatedWith (top, (t - 0.7f) / 0.3f);
        g.setColour (lit ? c : juce::Colour (34, 32, 40));
        g.fillRect (r.getX(), r.getBottom() - (float) (i + 1) * seg - (float) i * gap, r.getWidth(), seg);
    }
}

//==============================================================================
void ToxnLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto& t = theme();
    const bool grey = (bool) s.getProperties().getWithDefault ("grey", false);
    const bool glow = (bool) s.getProperties().getWithDefault ("glow", true);
    const float trackK = (float) s.getProperties().getWithDefault ("track", 1.0);
    const auto acc = grey ? juce::Colour (150, 150, 162) : t.acc;

    auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (1.0f);
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float track = std::max (2.0f, r * 0.11f) * trackK;
    const float angle = a0 + pos * (a1 - a0);
    const float ar = r - track * 0.5f;

    juce::Path bgArc;
    bgArc.addCentredArc (c.x, c.y, ar, ar, 0.0f, a0, a1, true);
    g.setColour (juce::Colour (44, 44, 54));
    g.strokePath (bgArc, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0 && std::abs (s.getMinimum() + s.getMaximum()) < 1.0e-3;
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path val;
        val.addCentredArc (c.x, c.y, ar, ar, 0.0f, std::min (from, angle), std::max (from, angle), true);
        if (glow && ! grey)
        {
            g.setColour (acc.withAlpha (0.16f));
            g.strokePath (val, juce::PathStrokeType (track * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (acc);
        g.strokePath (val, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float br = r - track - std::max (2.0f, r * 0.12f);
    juce::ColourGradient body (juce::Colour (62, 62, 72), c.x, c.y - br, juce::Colour (22, 22, 28), c.x, c.y + br, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
    g.setColour (juce::Colour (70, 70, 82));
    g.drawEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f, 1.0f);

    juce::Path ptr;
    ptr.startNewSubPath (0.0f, -br * 0.35f);
    ptr.lineTo (0.0f, -br * 0.8f);
    g.setColour (s.isMouseOverOrDragging() && ! grey ? t.hi : juce::Colour (240, 240, 244));
    g.strokePath (ptr, juce::PathStrokeType (std::max (1.6f, br * 0.1f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void ToxnLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    const auto& t = theme();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const float radius = (float) b.getProperties().getWithDefault ("radius", 4.0);
    if (on)
    {
        if ((bool) b.getProperties().getWithDefault ("glow", false)) drawGlow (g, r, t.acc, radius, 5.0f, 1.2f);
        juce::ColourGradient gr (t.hi, r.getX(), r.getY(), t.lo, r.getX(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r, radius);
        return;
    }
    const bool dark = (bool) b.getProperties().getWithDefault ("dark", false);
    auto fill = dark ? col::panel2 : juce::Colour (34, 34, 42);
    if (over && b.isEnabled()) fill = fill.brighter (0.12f);
    if (down) fill = t.deep;
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (dark ? fill : col::edge2);
    g.drawRoundedRectangle (r, radius, 1.0f);
    juce::ignoreUnused (base);
}

void ToxnLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const auto c = b.getToggleState() ? juce::Colour (18, 12, 14) : juce::Colour (190, 190, 200);
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    auto area = b.getLocalBounds().reduced (3, 1);
    if (const int pad = (int) b.getProperties().getWithDefault ("iconPad", 0); pad > 0) area.removeFromLeft (pad - 3);
    g.drawFittedText (b.getButtonText(), area, juce::Justification::centred, 1, 0.8f);
}

juce::Font ToxnLookAndFeel::getTextButtonFont (juce::TextButton& b, int h)
{
    const float sz = (float) b.getProperties().getWithDefault ("fontSize", 0.0);
    return inter (b.getToggleState() ? Weight::extraBold : Weight::bold, sz > 0.0f ? sz : std::min (11.0f, (float) h * 0.45f));
}

juce::Font ToxnLookAndFeel::getPopupMenuFont() { return inter (Weight::medium, 11.0f); }

void ToxnLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::panel2);
    g.setColour (theme().acc.withAlpha (0.5f));
    g.drawRect (0, 0, w, h, 1);
}

juce::Rectangle<int> ToxnLookAndFeel::getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s; s.append (t, inter (Weight::regular, 10.5f), col::text);
    juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, 280.0f);
    const int w = (int) tl.getWidth() + 20, h = (int) tl.getHeight() + 14;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 18, w, h).constrainedWithin (parent);
}

void ToxnLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (col::panel2); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (theme().acc.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    juce::AttributedString s; s.append (t, inter (Weight::regular, 10.5f), col::text);
    juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, 280.0f);
    tl.draw (g, r.reduced (10.0f, 7.0f));
}
} // namespace toxn::ui
