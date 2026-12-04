#pragma once
#include "PluginProcessor.h"
#include "gui/ToxnLookAndFeel.h"
#include "gui/Widgets.h"
#include "gui/TopDisplay.h"
#include "gui/Panels.h"
#include "gui/PresetBar.h"
#include "gui/Keys.h"
#include "gui/AboutSplash.h"
#include "gui/DragOut.h"

/** TOXN's window. Everything sits on a 1000 x 700 board that scales with the window. */
class ToxnAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ToxnAudioProcessorEditor (ToxnAudioProcessor&);
    ~ToxnAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designW = 1000, designH = 700;

    /** For the tests and the preview tool. */
    void selectModule (int m);
    void applyTheme (int t);
    void setAnalyzerMode (int m) { display.setMode (m); }
    /** Drops the on-screen keyboard down under the board, or tucks it away. The window grows or shrinks to fit. */
    void setKeysShown (bool show);
    /** Opens MACROS over the module editor, or puts the module back. */
    void setMacrosShown (bool show);

private:
    class Board final : public juce::Component
    {
    public:
        explicit Board (ToxnAudioProcessorEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintBoard (g); }
        ToxnAudioProcessorEditor& ed;
    };

    /** The three colour swatches at the bottom right. */
    class ThemePicker final : public juce::Component, public juce::TooltipClient
    {
    public:
        explicit ThemePicker (ToxnAudioProcessorEditor& e) : ed (e) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        juce::String getTooltip() override;
    private:
        int hit (juce::Point<float>) const;
        ToxnAudioProcessorEditor& ed;
        int hover = -1;
    };

    void paintBoard (juce::Graphics&);
    void paintLogo (juce::Graphics&);
    void paintCompanyLogo (juce::Graphics&, float cx, float cy);
    mcea::AboutInfo makeAboutInfo();
    void timerCallback() override;
    juce::String hoverText() const;

    ToxnAudioProcessor& proc;
    toxn::ui::ToxnLookAndFeel lnf;
    Board board { *this };
    toxn::ui::ChoiceChips voice;
    toxn::ui::Knob glide, bend, output;
    toxn::ui::PresetBar presetBar;
    toxn::ui::TopDisplay display;
    toxn::ui::TalkPad talkPad;
    toxn::ui::ChainTiles tiles;
    std::array<std::unique_ptr<toxn::ui::ModuleEditor>, toxn::kNumModules> editors;
    toxn::ui::MacroPanel macroPanel;
    juce::TextButton macrosButton { "MACROS" };
    bool macrosShown = false;
    toxn::ui::MasterPanel master;
    toxn::ui::CorePanel core;
    toxn::ui::MoveLane lane;
    ThemePicker themePicker { *this };
    toxn::ui::KeysToggle keysToggle;
    toxn::ui::KeyTray keyTray;
    toxn::ui::DragOut dragOut;
    mcea::LogoHotspot logoHotspot;
    std::unique_ptr<mcea::AboutSplash> about;
    bool keysShown = false;

    int selected = -1;
    juce::String info, tempoText;
    int seenLearn = 0;
    juce::uint32 learnedUntil = 0;
    bool tempoSync = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToxnAudioProcessorEditor)
};
