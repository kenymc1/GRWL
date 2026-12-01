#pragma once
#include "Widgets.h"

class ToxnAudioProcessor;

namespace toxn::ui
{
/** The preset bar: step through presets, pick one from the list, SAVE, ROLL, snapshots A to D, COPY, UNDO and REDO. */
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
    juce::TextButton prev, next,
                     saveButton { "SAVE" }, roll { "ROLL" }, copy { "COPY" }, undo { "UNDO" }, redo { "REDO" };
    std::array<juce::TextButton, 4> snaps;
    NameBox name { *this };
    juce::String shownName, shownTag;
    int shownSnap = -1, shownData = -1;
    std::unique_ptr<juce::AlertWindow> saveWindow;
};
} // namespace toxn::ui
