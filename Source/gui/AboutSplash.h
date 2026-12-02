#pragma once
// McEastlandAudio About splash: opens when you click a plugin's own logo, and shows the plugin's name, version,
// the maker and short tips for MIDI controllers. The same two files go in every McEastlandAudio plugin unchanged:
// the plugin passes its colours, fonts, logo and tips in through AboutInfo.
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <utility>
#include <vector>

namespace mcea
{
enum class AboutWeight { regular, medium, bold, heavy };

struct AboutStyle
{
    juce::Colour shade { juce::Colours::black.withAlpha (0.6f) };   // over the plugin behind the card
    juce::Colour card, edge, ink, label, muted, heading, accentLo, accentHi;
    /** The plugin's own font at a weight and size, with letter spacing. */
    std::function<juce::Font (AboutWeight, float size, float tracking)> font;
    /** Draws the McEastlandAudio logo centred on (cx, cy). */
    std::function<void (juce::Graphics&, float cx, float cy)> drawCompanyLogo;
};

struct AboutInfo
{
    juce::String name, tagline, version;
    /** Draws the plugin's own logo centred in the box it is given. */
    std::function<void (juce::Graphics&, juce::Rectangle<float>)> drawLogo;
    /** Short tips, a bold lead and one or two sentences each. */
    std::vector<std::pair<juce::String, juce::String>> tips;
    AboutStyle style;
    float width = 560.0f, height = 420.0f, textScale = 1.0f;
};

/** Covers the whole window; click anywhere or press Esc to close it. */
class AboutSplash final : public juce::Component
{
public:
    explicit AboutSplash (AboutInfo i);
    /** For a plugin whose colours can change, such as a theme switch: hand in fresh info before show(). */
    void setInfo (AboutInfo i) { info = std::move (i); repaint(); }
    void show();
    void close();
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override { close(); }
    bool keyPressed (const juce::KeyPress& k) override;
private:
    AboutInfo info;
};

/** An invisible button over the plugin's logo that opens the splash. */
class LogoHotspot final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LogoHotspot() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick;
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && contains (e.getPosition()) && onClick) onClick(); }
};

/** The standard tips, with the plugin's first eight controls named and how learning and forgetting work in it. */
std::vector<std::pair<juce::String, juce::String>> standardMidiTips (const juce::String& pluginName, const juce::StringArray& firstEight,
                                                                    const juce::String& howToLearn, const juce::String& howToForget,
                                                                    const juce::String& inLive = {});
} // namespace mcea
