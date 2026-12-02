#include "AboutSplash.h"

namespace mcea
{
AboutSplash::AboutSplash (AboutInfo i) : info (std::move (i))
{
    setWantsKeyboardFocus (true);
    setVisible (false);
}

void AboutSplash::show()
{
    setAlpha (0.0f);
    setVisible (true);
    toFront (true);
    juce::Desktop::getInstance().getAnimator().fadeIn (this, 140);
    grabKeyboardFocus();
}

void AboutSplash::close()
{
    if (isVisible()) setVisible (false);
}

bool AboutSplash::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey || k == juce::KeyPress::returnKey || k == juce::KeyPress::spaceKey) { close(); return true; }
    return false;
}

void AboutSplash::paint (juce::Graphics& g)
{
    const auto& s = info.style;
    const float k = info.textScale;
    auto font = [&] (AboutWeight w, float size, float tracking = 0.0f)
    {
        return s.font ? s.font (w, size * k, tracking) : juce::Font (juce::FontOptions (size * k * 1.4f));
    };
    auto line = [&] (float y, const juce::String& t, juce::Colour c, const juce::Font& f, float x, float w, juce::Justification j)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, juce::Rectangle<float> (x, y, w, f.getHeight() + 2.0f), j, false);
        return f.getHeight();
    };

    const auto all = getLocalBounds().toFloat();
    g.setColour (s.shade);
    g.fillRect (all);

    const juce::Rectangle<float> card (all.getCentreX() - info.width * 0.5f, all.getCentreY() - info.height * 0.5f, info.width, info.height);
    juce::DropShadow (juce::Colours::black.withAlpha (0.45f), 28, { 0, 8 }).drawForRectangle (g, card.toNearestInt());
    g.setColour (s.card);
    g.fillRoundedRectangle (card, 16.0f);
    g.setColour (s.edge);
    g.drawRoundedRectangle (card.reduced (0.5f), 16.0f, 1.0f);

    // the plugin's own logo, then what it is and which version
    if (info.drawLogo) info.drawLogo (g, { card.getX() + 20.0f, card.getY() + 22.0f, card.getWidth() - 40.0f, 70.0f });
    float y = card.getY() + 100.0f;
    if (info.tagline.isNotEmpty())
        y += line (y, info.tagline.toUpperCase(), s.ink, font (AboutWeight::heavy, 10.0f, 1.8f), card.getX(), card.getWidth(), juce::Justification::centred) + 6.0f;
    y += line (y, "Version " + info.version, s.muted, font (AboutWeight::medium, 9.5f), card.getX(), card.getWidth(), juce::Justification::centred) + 10.0f;
    juce::ColourGradient rule (s.accentLo, card.getCentreX() - 60.0f, y, s.accentHi, card.getCentreX() + 60.0f, y, false);
    g.setGradientFill (rule);
    g.fillRoundedRectangle (card.getCentreX() - 60.0f, y, 120.0f, 2.0f, 1.0f);

    // MIDI controllers
    y += 16.0f;
    const float x = card.getX() + 40.0f, tw = card.getWidth() - 80.0f;
    y += line (y, "MIDI CONTROLLERS", s.heading, font (AboutWeight::heavy, 8.0f, 2.0f), x, tw, juce::Justification::centredLeft) + 6.0f;
    for (const auto& t : info.tips)
    {
        juce::AttributedString a;
        a.append (t.first + "  ", font (AboutWeight::bold, 9.5f), s.ink);
        a.append (t.second, font (AboutWeight::regular, 9.5f), s.label);
        a.setWordWrap (juce::AttributedString::byWord);
        a.setLineSpacing (2.0f);
        juce::TextLayout tl;
        tl.createLayout (a, tw);
        tl.draw (g, { x, y, tw, tl.getHeight() });
        y += tl.getHeight() + 9.0f;
    }

    // the maker, and how to close
    if (s.drawCompanyLogo) s.drawCompanyLogo (g, card.getCentreX(), card.getBottom() - 46.0f);
    line (card.getBottom() - 30.0f, "Click anywhere or press Esc to close", s.muted, font (AboutWeight::regular, 8.0f), card.getX(), card.getWidth(),
          juce::Justification::centred);
}

std::vector<std::pair<juce::String, juce::String>> standardMidiTips (const juce::String& name, const juce::StringArray& firstEight,
                                                                    const juce::String& howToLearn, const juce::String& howToForget,
                                                                    const juce::String& inLive)
{
    juce::StringArray up;
    for (auto s : firstEight) up.add (s.toUpperCase());
    juce::String list = up.size() > 1 ? up.joinIntoString (", ", 0, up.size() - 1) + " and " + up[up.size() - 1] : up.joinIntoString ({});
    return {
        { "Knobs that follow the plugin.", "Many keyboards and controllers put a plugin's first eight controls on their knobs. In " + name + " those are " + list + "." },
        { "MIDI learn.", howToLearn },
        { "Saved with your set.", "Your knobs come back when you open the set. " + howToForget },
        { "In Ableton Live.", inLive.isNotEmpty() ? inLive
                              : "Route a MIDI track to " + name + "'s track (MIDI To), with your controller as its MIDI From and its Monitor set to In." },
    };
}
} // namespace mcea
