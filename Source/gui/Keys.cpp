#include "Keys.h"

namespace toxn::ui
{
namespace
{
juce::Colour rgb (int r, int g, int b, float a = 1.0f) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }
}

ToxnKeyboard::ToxnKeyboard (juce::MidiKeyboardState& s) : juce::MidiKeyboardComponent (s, horizontalKeyboard)
{
    setAvailableRange (24, 84);        // C0 to C5 in Ableton's naming: the 808 lives around C0 to C2
    setOctaveForMiddleC (3);           // C3 = MIDI 60, as in Ableton Live
    setVelocity (0.85f, true);         // click lower on a key to play it harder
    setScrollButtonsVisible (false);   // the tray has its own octave arrows
    setBlackNoteLengthProportion (0.62f);
    setWantsKeyboardFocus (false);     // never steal the space bar or other shortcuts from the DAW
    setMouseClickGrabsKeyboardFocus (false);
}

void ToxnKeyboard::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> a, bool isDown, bool isOver, juce::Colour, juce::Colour)
{
    const auto& t = themeOf (*this);
    auto r = a.reduced (0.6f, 0.0f);
    juce::ColourGradient body (rgb (214, 214, 222), r.getX(), r.getY(), rgb (176, 176, 188), r.getX(), r.getBottom(), false);
    g.setGradientFill (body);
    g.fillRoundedRectangle (r.withTrimmedTop (-3.0f), 3.0f);
    if (isDown)
    {
        juce::ColourGradient lit (t.hi, r.getX(), r.getY(), t.acc, r.getX(), r.getBottom(), false);
        g.setGradientFill (lit);
        g.fillRoundedRectangle (r.withTrimmedTop (-3.0f), 3.0f);
    }
    else if (isOver)
    {
        g.setColour (t.acc.withAlpha (0.22f));
        g.fillRoundedRectangle (r.withTrimmedTop (-3.0f), 3.0f);
    }
    g.setColour (rgb (20, 20, 24, 0.85f));
    g.drawVerticalLine ((int) a.getRight() - 1, a.getY(), a.getBottom());
    const auto name = getWhiteNoteText (note);
    if (name.isNotEmpty())
        text (g, r.getCentreX(), r.getBottom() - 12.0f, name, isDown ? rgb (20, 12, 12) : rgb (88, 88, 100), 6.5f, W::bold, 0);
}

void ToxnKeyboard::drawBlackNote (int, juce::Graphics& g, juce::Rectangle<float> a, bool isDown, bool isOver, juce::Colour)
{
    const auto& t = themeOf (*this);
    auto r = a.reduced (0.8f, 0.0f);
    g.setColour (rgb (8, 8, 10));
    g.fillRoundedRectangle (r.withTrimmedTop (-3.0f).expanded (0.6f, 0.0f), 2.5f);
    juce::ColourGradient body (rgb (46, 46, 54), r.getX(), r.getY(), rgb (24, 24, 30), r.getX(), r.getBottom(), false);
    if (isDown) body = juce::ColourGradient (t.acc, r.getX(), r.getY(), t.lo, r.getX(), r.getBottom(), false);
    g.setGradientFill (body);
    g.fillRoundedRectangle (r.withTrimmedTop (-3.0f).withTrimmedBottom (2.5f), 2.0f);
    if (isOver && ! isDown) { g.setColour (t.acc.withAlpha (0.3f)); g.fillRoundedRectangle (r.withTrimmedTop (-3.0f), 2.0f); }
}

void ToxnKeyboard::drawUpDownButton (juce::Graphics& g, int w, int h, bool isOver, bool isDown, bool up)
{
    const auto& t = themeOf (*this);
    g.fillAll (isDown ? t.deep : (isOver ? col::panel2 : col::panel));
    juce::Path p;
    const float cx = (float) w * 0.5f, cy = (float) h * 0.5f, k = up ? 1.0f : -1.0f;
    p.addTriangle (cx - k * 2.5f, cy - 4.0f, cx - k * 2.5f, cy + 4.0f, cx + k * 3.0f, cy);
    g.setColour (isOver ? t.hi : col::label);
    g.fillPath (p);
}

juce::String ToxnKeyboard::getWhiteNoteText (int note)
{
    return note % 12 == 0 ? juce::MidiMessage::getMidiNoteName (note, true, true, 3) : juce::String();
}

// ---------------------------------------------------------------------------------------------- the tray

KeyTray::KeyTray (juce::MidiKeyboardState& s) : keys (s)
{
    addAndMakeVisible (keys);
    for (int i = 0; i < 2; ++i)
    {
        auto& b = octave[(size_t) i];
        b.setButtonText (i == 0 ? "-" : "+");
        b.setTooltip (i == 0 ? "KEYS: move the keyboard down an octave." : "KEYS: move the keyboard up an octave.");
        b.getProperties().set ("fontSize", 11.0);
        b.onClick = [this, i]
        {
            const int low = juce::jlimit (0, 60, keys.getRangeStart() + (i == 0 ? -12 : 12));
            keys.setAvailableRange (low, low + 60);
            repaint();
        };
        addAndMakeVisible (b);
    }
}

void KeyTray::resized()
{
    keys.setBounds (112, 8, 856, 72);
    keys.setKeyWidth (856.0f / 36.0f);   // five octaves across, C0 to C5 to start
    octave[0].setBounds (30, 46, 30, 18);
    octave[1].setBounds (64, 46, 30, 18);
}

void KeyTray::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    g.fillAll (col::bg);
    drawPanel (g, { 16.0f, 0.0f, 968.0f, 86.0f });
    text (g, 30.0f, 12.0f, "KEYS", t.acc, 11.0f, W::extraBold, -1, 2.0f);
    const int low = keys.getRangeStart(), high = keys.getRangeEnd();
    text (g, 30.0f, 30.0f, juce::MidiMessage::getMidiNoteName (low, true, true, 3) + " to " + juce::MidiMessage::getMidiNoteName (high, true, true, 3),
          col::label, 8.5f, W::bold);
    text (g, 30.0f, 68.0f, "OCTAVE", col::muted, 7.0f, W::bold, -1, 0.8f);
}

juce::String KeyTray::getTooltip()
{
    return "KEYS: click or drag to play TOXN. Click lower on a key to play it harder. Notes from your MIDI clip light up here too. - and + move it an octave.";
}

// ---------------------------------------------------------------------------------------------- the switch

void KeysToggle::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const float cy = (float) getHeight() * 0.5f;
    // a little keyboard
    const juce::Rectangle<float> kb (2.0f, cy - 6.0f, 22.0f, 12.0f);
    g.setColour (shown ? t.acc : (over ? col::label : col::muted));
    g.drawRoundedRectangle (kb, 2.0f, 1.1f);
    for (int i = 1; i < 4; ++i) g.fillRect (kb.getX() + (float) i * 5.5f - 0.5f, kb.getY() + 1.0f, 1.0f, kb.getHeight() - 2.0f);
    for (int i : { 1, 2 }) g.fillRect (kb.getX() + (float) i * 5.5f - 1.6f, kb.getY() + 1.0f, 3.2f, 6.0f);
    text (g, 32.0f, cy - 4.5f, "KEYS", shown ? t.hi : (over ? col::text : col::muted), 7.0f, W::bold, -1, 0.8f);
    // a chevron: down to open, up to close
    juce::Path ch;
    const float x = 62.0f, k = shown ? -1.0f : 1.0f;
    ch.startNewSubPath (x - 3.5f, cy - 1.8f * k);
    ch.lineTo (x, cy + 1.8f * k);
    ch.lineTo (x + 3.5f, cy - 1.8f * k);
    g.setColour (shown ? t.hi : col::muted);
    g.strokePath (ch, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::String KeysToggle::getTooltip()
{
    return shown ? "KEYS: hide the on-screen keyboard." : "KEYS: show an on-screen keyboard under TOXN, to play it with the mouse and see the notes it gets.";
}
} // namespace toxn::ui
