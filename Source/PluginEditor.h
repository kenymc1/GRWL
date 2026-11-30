#pragma once
#include "PluginProcessor.h"
#include "gui/GrwlLookAndFeel.h"
#include "gui/Widgets.h"
#include "gui/TopDisplay.h"
#include "gui/Panels.h"
#include "gui/PresetBar.h"
#include "gui/Keys.h"

/** GRWL's window. Everything sits on a 1000 x 700 board that scales with the window. */
class GrwlAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GrwlAudioProcessorEditor (GrwlAudioProcessor&);
    ~GrwlAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designW = 1000, designH = 700;

    /** For the tests and the preview tool. */
    void selectModule (int m);
    void applyTheme (int t);
    void setAnalyzerMode (int m) { display.setMode (m); }
    /** Drops the on-screen keyboard down under the board, or tucks it away. The window grows or shrinks to fit. */
    void setKeysShown (bool show);

private:
    class Board final : public juce::Component
    {
    public:
        explicit Board (GrwlAudioProcessorEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintBoard (g); }
        GrwlAudioProcessorEditor& ed;
    };

    /** The three colour swatches at the bottom right. */
    class ThemePicker final : public juce::Component, public juce::TooltipClient
    {
    public:
        explicit ThemePicker (GrwlAudioProcessorEditor& e) : ed (e) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        juce::String getTooltip() override;
    private:
        int hit (juce::Point<float>) const;
        GrwlAudioProcessorEditor& ed;
        int hover = -1;
    };

    void paintBoard (juce::Graphics&);
    void paintLogo (juce::Graphics&);
    void timerCallback() override;
    juce::String hoverText() const;

    GrwlAudioProcessor& proc;
    grwl::ui::GrwlLookAndFeel lnf;
    Board board { *this };
    grwl::ui::ChoiceChips voice;
    grwl::ui::Knob glide, bend, output;
    grwl::ui::PresetBar presetBar;
    grwl::ui::TopDisplay display;
    grwl::ui::TalkPad talkPad;
    grwl::ui::ChainTiles tiles;
    std::array<std::unique_ptr<grwl::ui::ModuleEditor>, grwl::kNumModules> editors;
    grwl::ui::MasterPanel master;
    grwl::ui::CorePanel core;
    grwl::ui::MoveLane lane;
    ThemePicker themePicker { *this };
    grwl::ui::KeysToggle keysToggle;
    grwl::ui::KeyTray keyTray;
    bool keysShown = false;

    int selected = -1;
    juce::String info, tempoText;
    bool tempoSync = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrwlAudioProcessorEditor)
};
