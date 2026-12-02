#pragma once
#include "Widgets.h"

class ToxnAudioProcessor;

namespace toxn::ui
{
/** The preset bar: step through presets, pick one from the list, SAVE, RANDOM, snapshots A to D, COPY, UNDO and REDO. */
class PresetBar final : public juce::Component
{
public:
    explicit PresetBar (ToxnAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;
    void refresh();
private:
    class NameBox final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit NameBox (PresetBar& b) : bar (b) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override { bar.showMenu(); }
        PresetBar& bar;
    };
    void showMenu();
    void save();
    void copyMenu();

    ToxnAudioProcessor& proc;
    /** A chip that also remembers how it was clicked, so a right-click can open a menu. */
    struct MenuChip final : juce::TextButton
    {
        using juce::TextButton::TextButton;
        using juce::TextButton::clicked;
        juce::ModifierKeys lastMods;
        void clicked (const juce::ModifierKeys& m) override { lastMods = m; }
    };
    void randomMenu();
    juce::TextButton prev, next,
                     saveButton { "SAVE" }, copy { "COPY" }, undo { "UNDO" }, redo { "REDO" };
    MenuChip roll { "RANDOM" };
    std::array<juce::TextButton, 4> snaps;
    NameBox name { *this };
    juce::String shownName, shownTag;
    int shownSnap = -1, shownData = -1;
    std::unique_ptr<juce::AlertWindow> saveWindow;
};
} // namespace toxn::ui
