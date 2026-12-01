#pragma once
#include "Widgets.h"

class ToxnAudioProcessor;

namespace toxn::ui
{
/** A panel that lays out and paints in board coordinates (the 1000 x 700 design), so its numbers match the mock-up. */
class BoardPanel : public juce::Component
{
public:
    void paint (juce::Graphics& g) override;
    /** Places a child at board coordinates. */
    void put (juce::Component& c, float x, float y, float w, float h);
    /** Places a knob whose dial (radius r) has its title starting at y. */
    void putKnob (class Knob& k, float cx, float titleY, float r, float width = 0.0f);
protected:
    virtual void paintBoard (juce::Graphics&) = 0;
    juce::Rectangle<float> box() const { return getBounds().toFloat(); }
};

/** Wraps text into a column starting at (x, y). */
void para (juce::Graphics&, const juce::String& t, float x, float y, float w, float size, juce::Colour c, W weight = W::medium, float leading = 1.25f);

//==============================================================================
/** The six tiles of the chain: 808 > GRIT > TALK > MOVE > SQUASH > PRINT. Click one to open it below. */
class ChainTiles final : public BoardPanel, public juce::TooltipClient
{
public:
    ChainTiles (ToxnAudioProcessor&, std::function<void (int)> onSelect);
    void update();
    void setSelected (int m) { selected = m; repaint(); }
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
private:
    void paintBoard (juce::Graphics&) override;
    juce::Rectangle<float> tile (int i) const;
    int hit (juce::Point<float> boardPos) const;
    juce::String subtitle (int m) const;
    bool isOn (int m) const;

    ToxnAudioProcessor& proc;
    std::function<void (int)> onSelect;
    int selected = 1, hover = -1;
    juce::OwnedArray<PowerButton> power;
    std::array<std::array<float, 48>, kNumModules> history {};
    int histPos = 0;
    std::array<float, kNumModules> level {};
};

//==============================================================================
/** The editor under the chain for the module picked above. */
class ModuleEditor : public BoardPanel
{
public:
    ModuleEditor (ToxnAudioProcessor& p, int m) : proc (p), module (m) {}
    virtual void update() {}
protected:
    void paintBoard (juce::Graphics&) override;
    virtual void paintBody (juce::Graphics&) {}
    /** Paints a sub card with a numbered badge and a title. */
    void card (juce::Graphics&, juce::Rectangle<float> r, const juce::String& badge, const juce::String& title, bool on = true);
    bool moduleOn() const;
    ToxnAudioProcessor& proc;
    const int module;
    juce::String blurb;
};

std::unique_ptr<ModuleEditor> makeModuleEditor (ToxnAudioProcessor&, int module);

//==============================================================================
/** The GROWL fader: one vertical fader for a wah sweep, then bitcrush, then a pitch rise. */
class GrowlFader final : public juce::Slider
{
public:
    explicit GrowlFader (APVTS&);
    void paint (juce::Graphics&) override;
    float live = -1.0f;   // the fader plus its modulation, 0..1, drawn as a glowing marker (-1 hides it)
    juce::Rectangle<float> trackArea() const;
private:
    std::unique_ptr<APVTS::SliderAttachment> attach;
};

/** MASTER: MANGLE, GROWL, SUB MONO, WIDTH, CLIP and the output meters. */
class MasterPanel final : public BoardPanel
{
public:
    explicit MasterPanel (ToxnAudioProcessor&);
    void update();
    void resized() override;
private:
    void paintBoard (juce::Graphics&) override;
    ToxnAudioProcessor& proc;
    Knob mangle, mono, width, clip;
    GrowlFader growl;
    std::array<float, 2> lvl {}, pk {};
    std::array<int, 2> hold {};
};

/** 808 CORE: the wave and the five controls you reach for most. */
class CorePanel final : public BoardPanel
{
public:
    explicit CorePanel (ToxnAudioProcessor&);
    void resized() override;
private:
    void paintBoard (juce::Graphics&) override;
    ToxnAudioProcessor& proc;
    ChoiceChips wave;
    Knob decay, drop, time, click, sub;
};

/** The MOVE lane: draw the wobble with the mouse. */
class MoveLane final : public BoardPanel, public juce::TooltipClient
{
public:
    explicit MoveLane (ToxnAudioProcessor&);
    ~MoveLane() override;
    void update();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
private:
    void paintBoard (juce::Graphics&) override;
    juce::Rectangle<float> lane() const { return { 470.0f, 556.0f, 500.0f, 62.0f }; }
    void drawTo (juce::Point<float> boardPos);
    int rateHit (juce::Point<float> boardPos) const;
    ToxnAudioProcessor& proc;
    bool dragging = false;
    int lastPoint = -1;
    float lastValue = 0.0f;
    float phase = -1.0f;
};
} // namespace toxn::ui
