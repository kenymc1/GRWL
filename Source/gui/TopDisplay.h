#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Widgets.h"

class GrwlAudioProcessor;

namespace grwl::ui
{
/** The big display at the top left. Four looks, picked with the pills at its top right and saved with the session:
    WAVE (one hit of the 808 after the chain, with the pitch drop drawn over it), HEAT (spectrum bars),
    PRISM (before and after the chain) and WATERFALL (the last few seconds).
    It paints in board coordinates, so its numbers match the approved mock-up. */
class TopDisplay final : public juce::Component, public juce::TooltipClient
{
public:
    explicit TopDisplay (GrwlAudioProcessor&);

    /** Called by the editor about 30 times a second. */
    void update();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

    enum Mode { wave, heat, prism, waterfall, numModes };
    int getMode() const noexcept { return mode; }
    void setMode (int m);

private:
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, numBins = fftSize / 2 + 1;
    static constexpr int heatBars = 64, heatSegs = 16, curvePoints = 240, wfCols = 140, wfRows = 76;
    static constexpr int waveCols = 658;
    static constexpr double waveSeconds = 0.75;

    void captureHit();
    void analyse();
    void rebuildLut();
    float binDb (const std::array<float, numBins>& db, float freq) const;
    float rangeMaxDb (const std::array<float, numBins>& db, float f1, float f2) const;
    float rangeMeanDb (const std::array<float, numBins>& db, float f1, float f2) const;
    int switcherHit (juce::Point<float> boardPos) const;

    void paintHeader (juce::Graphics&);
    void paintWave (juce::Graphics&);
    void paintHeat (juce::Graphics&);
    void paintPrism (juce::Graphics&);
    void paintWaterfall (juce::Graphics&);

    GrwlAudioProcessor& proc;
    int mode = wave;
    int lutTheme = -1;

    // WAVE: one hit, collected from the engine's ring as it plays
    int lastHitCount = 0, readPos = 0, colsDone = 0, samplesInCol = 0, samplesPerCol = 55;
    bool haveHit = false;
    std::array<float, waveCols> colMin {}, colMax {}, colFirst {};
    float hitDrop = 0.0f, hitDropMs = 70.0f;

    // spectrum
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> work;
    std::array<float, numBins> postNow {}, preNow {}, postSmooth {}, preSmooth {};
    float sampleRate = 48000.0f;
    std::array<float, heatBars> barLevel {}, barPeak {};
    std::array<int, heatBars> barHold {};
    std::array<float, curvePoints> curvePost {}, curvePre {};
    juce::Image wfImage { juce::Image::RGB, wfCols, wfRows, true };
    std::array<juce::Colour, 256> wfLut {};

    std::array<juce::Rectangle<float>, numModes> switcherRects;
};

/** The TALK PAD: drag across to pick the vowel, up and down to change the mouth size.
    The dot shows where the vowel is right now, MOVE included, with a short trail. */
class TalkPad final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TalkPad (GrwlAudioProcessor&);
    ~TalkPad() override;
    void update();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> padArea() const;   // board coordinates
    void setFrom (juce::Point<float> boardPos);

    GrwlAudioProcessor& proc;
    juce::RangedAudioParameter* vowel;
    juce::RangedAudioParameter* size;
    bool dragging = false;
    std::array<juce::Point<float>, 28> trail {};
    int trailHead = 0, trailCount = 0;
};
} // namespace grwl::ui
