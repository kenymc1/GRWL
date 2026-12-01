#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "ToxnLookAndFeel.h"

namespace toxn::ui
{
/** The on-screen keyboard in TOXN's colors. Click or drag to play; notes from the MIDI clip light up too. */
class ToxnKeyboard final : public juce::MidiKeyboardComponent
{
public:
    explicit ToxnKeyboard (juce::MidiKeyboardState& s);
    void drawWhiteNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour line, juce::Colour text) override;
    void drawBlackNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver, juce::Colour fill) override;
    void drawUpDownButton (juce::Graphics&, int w, int h, bool isOver, bool isDown, bool up) override;
    juce::String getWhiteNoteText (int note) override;
};

/** The tray that drops down under TOXN's window. Laid out on a 1000-wide board, like the rest. */
class KeyTray final : public juce::Component, public juce::TooltipClient
{
public:
    static constexpr int designH = 92;
    explicit KeyTray (juce::MidiKeyboardState& s);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::String getTooltip() override;
    ToxnKeyboard& keyboard() noexcept { return keys; }
private:
    ToxnKeyboard keys;
    std::array<juce::TextButton, 2> octave;
};

/** The KEYS switch at the bottom left of the board. */
class KeysToggle final : public juce::Component, public juce::TooltipClient
{
public:
    KeysToggle() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick;
    bool shown = false;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    juce::String getTooltip() override;
private:
    bool over = false;
};
} // namespace toxn::ui
