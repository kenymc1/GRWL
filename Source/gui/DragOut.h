#pragma once
// TOXN - the DRAG chip under the board: drag what you last played straight into your DAW as a WAV.
#include "Widgets.h"

class ToxnAudioProcessor;

namespace toxn::ui
{
class DragOut final : public juce::Component, public juce::TooltipClient
{
public:
    explicit DragOut (ToxnAudioProcessor&);
    void update();   // the editor's timer
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    juce::String getTooltip() override;

    /** Writes the take (or reuses the file already written for it). Empty file and an error if there is nothing to drag. */
    juce::File fileForDrag (juce::String& error);
private:
    void showMenu();
    ToxnAudioProcessor& proc;
    std::vector<std::pair<float, float>> peaks;
    long long stamp = -1;
    juce::uint32 lastCopy = 0;
    float seconds = 0.0f;
    bool hasTake = false, recording = false, hover = false, dragging = false;
    juce::String note, error;
    juce::uint32 errorUntil = 0;
    // the file written for the current take, so dragging the same take twice doesn't make two files
    juce::File written;
    long long writtenStamp = -2;
    juce::String writtenName;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace toxn::ui
