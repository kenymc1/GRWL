#include "TopDisplay.h"
#include "PluginProcessor.h"
#include "Widgets.h"

namespace toxn::ui
{
namespace
{
juce::Colour rgb (int r, int g, int b, float a = 1.0f) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }

struct Stop { float pos; juce::Colour c; };
juce::Colour ramp (const std::vector<Stop>& stops, float t)
{
    t = juce::jlimit (0.0f, 1.0f, t);
    for (size_t i = 1; i < stops.size(); ++i)
        if (t <= stops[i].pos)
            return stops[i - 1].c.interpolatedWith (stops[i].c, (t - stops[i - 1].pos) / std::max (1.0e-6f, stops[i].pos - stops[i - 1].pos));
    return stops.back().c;
}
/** The theme's own heat ramp: deep tint, dark end, accent, light end, near white. */
std::vector<Stop> themeRamp (const Theme& t)
{
    return { { 0.0f, t.deep }, { 0.3f, t.lo }, { 0.6f, t.acc }, { 0.84f, t.hi }, { 1.0f, rgb (255, 252, 246) } };
}

const juce::Colour boxFill = rgb (19, 19, 23), unlit = rgb (31, 31, 38), grid = rgb (32, 32, 40), labelCol = rgb (110, 110, 124);

// the drawing area, in board coordinates
constexpr float ax = 30.0f, ay = 140.0f, aw = 658.0f, ah = 76.0f;
constexpr float sy0 = 140.0f, sy1 = 224.0f;   // WAVE uses the full height
constexpr float dbLo = -66.0f;

float freqX (float f, float x0, float w) { return x0 + w * std::log10 (f / 20.0f) / 3.0f; }
float dbY (float db, float y0, float h) { return y0 + h * (1.0f - (juce::jlimit (dbLo, 0.0f, db) - dbLo) / -dbLo); }

const char* modeName (int m) { static const char* k[] = { "WAVE", "HEAT", "PRISM", "WATERFALL" }; return k[m]; }
const char* modeTitle (int m) { static const char* k[] = { "SCOPE", "SPECTRUM", "BEFORE / AFTER", "HISTORY" }; return k[m]; }
const char* modeHint (int m)
{
    static const char* k[] = { "what one hit of the 808 looks like after the chain",
                               "your bass across the frequencies, low to high",
                               "grey is the clean 808, bright is after the chain",
                               "the last few seconds, low notes at the bottom" };
    return k[m];
}

void freqLabels (juce::Graphics& g, float x0, float w, float y)
{
    for (auto [f, t] : { std::pair { 30.0f, "30" }, { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" },
                         { 1000.0f, "1k" }, { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
        text (g, freqX (f, x0, w), y, t, labelCol, 7.0f, W::medium, 0);
}

int lnfTheme (const juce::Component& c)
{
    if (auto* l = dynamic_cast<ToxnLookAndFeel*> (&c.getLookAndFeel())) return l->getThemeIndex();
    return 0;
}
} // namespace

//==============================================================================
TopDisplay::TopDisplay (ToxnAudioProcessor& p) : proc (p)
{
    work.resize ((size_t) fftSize * 2, 0.0f);
    postSmooth.fill (-120.0f); preSmooth.fill (-120.0f);
    curvePost.fill (-120.0f); curvePre.fill (-120.0f);
    wfImage.clear (wfImage.getBounds(), boxFill);
    mode = p.getAnalyzer();
    lastHitCount = p.getEngine().hitCount.load();
}

void TopDisplay::setMode (int m)
{
    mode = juce::jlimit (0, (int) numModes - 1, m);
    proc.setAnalyzer (mode);
    repaint();
}

juce::String TopDisplay::getTooltip()
{
    switch (mode)
    {
        case heat:      return "HEAT: your bass across the frequency range, low on the left, high on the right. Pick another look with the pills at the top right.";
        case prism:     return "PRISM: the grey line is the clean 808 before any mangling, the bright fill is what comes out of the chain.";
        case waterfall: return "WATERFALL: the last few seconds of sound scrolling to the left, low notes at the bottom, high at the top.";
        default:        return "WAVE: each new note draws one hit of the 808 after the whole chain, with the pitch drop as a dashed line. "
                               "Pick HEAT, PRISM or WATERFALL with the pills at the top right.";
    }
}

int TopDisplay::switcherHit (juce::Point<float> pos) const
{
    for (int i = 0; i < numModes; ++i)
        if (switcherRects[(size_t) i].expanded (1.0f, 3.0f).contains (pos)) return i;
    return -1;
}

void TopDisplay::mouseDown (const juce::MouseEvent& e)
{
    const int hit = switcherHit (e.position + getPosition().toFloat());
    if (hit >= 0 && hit != mode) setMode (hit);
}

void TopDisplay::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (switcherHit (e.position + getPosition().toFloat()) >= 0 ? juce::MouseCursor::PointingHandCursor
                                                                           : juce::MouseCursor::NormalCursor);
}

//==============================================================================
void TopDisplay::captureHit()
{
    auto& eng = proc.getEngine();
    constexpr int mask = Engine::scopeSize - 1;
    const int hc = eng.hitCount.load (std::memory_order_acquire);
    if (hc != lastHitCount)
    {
        lastHitCount = hc;
        haveHit = true;
        readPos = eng.hitPos.load (std::memory_order_relaxed);
        colsDone = 0; samplesInCol = 0;
        const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
        samplesPerCol = std::max (1, (int) std::lround (sr * waveSeconds / waveCols));
        hitDrop = proc.getPlain ("print_on") > 0.5f ? 0.0f : proc.getPlain ("drop_amt");
        hitDropMs = proc.getPlain ("drop_time");
    }
    if (! haveHit || colsDone >= waveCols) return;

    const int end = eng.scopePos.load (std::memory_order_acquire);
    int avail = (end - readPos) & mask;
    if (avail > Engine::scopeSize - 2048) { colsDone = waveCols; return; }   // the screen fell too far behind; keep what we have
    while (avail-- > 0 && colsDone < waveCols)
    {
        const float s = eng.scopePost[(size_t) readPos].load (std::memory_order_relaxed);
        readPos = (readPos + 1) & mask;
        auto c = (size_t) colsDone;
        if (samplesInCol == 0) { colMin[c] = colMax[c] = colFirst[c] = s; }
        else { colMin[c] = std::min (colMin[c], s); colMax[c] = std::max (colMax[c], s); }
        if (++samplesInCol >= samplesPerCol) { samplesInCol = 0; ++colsDone; }
    }
}

float TopDisplay::binDb (const std::array<float, numBins>& db, float freq) const
{
    const float b = freq * (float) fftSize / sampleRate;
    const int i = juce::jlimit (0, numBins - 2, (int) b);
    const float fr = juce::jlimit (0.0f, 1.0f, b - (float) i);
    return db[(size_t) i] + (db[(size_t) i + 1] - db[(size_t) i]) * fr;
}

float TopDisplay::rangeMaxDb (const std::array<float, numBins>& db, float f1, float f2) const
{
    float v = binDb (db, std::sqrt (f1 * f2));
    const int k1 = (int) std::ceil (f1 * (float) fftSize / sampleRate), k2 = (int) std::floor (f2 * (float) fftSize / sampleRate);
    for (int k = std::max (1, k1); k <= std::min (numBins - 1, k2); ++k) v = std::max (v, db[(size_t) k]);
    return v;
}

float TopDisplay::rangeMeanDb (const std::array<float, numBins>& db, float f1, float f2) const
{
    const int k1 = (int) std::ceil (f1 * (float) fftSize / sampleRate), k2 = (int) std::floor (f2 * (float) fftSize / sampleRate);
    if (k2 - k1 < 1) return binDb (db, std::sqrt (f1 * f2));
    double pw = 0.0; int n = 0;
    for (int k = std::max (1, k1); k <= std::min (numBins - 1, k2); ++k) { pw += std::pow (10.0, db[(size_t) k] / 10.0); ++n; }
    return n > 0 ? (float) (10.0 * std::log10 (pw / n + 1.0e-12)) : binDb (db, std::sqrt (f1 * f2));
}

void TopDisplay::rebuildLut()
{
    const std::vector<Stop> wf { { 0.0f, boxFill }, { 0.2f, themeOf (*this).deep }, { 0.45f, themeOf (*this).lo },
                                 { 0.68f, themeOf (*this).acc }, { 0.86f, themeOf (*this).hi }, { 1.0f, rgb (255, 252, 246) } };
    for (int i = 0; i < 256; ++i) wfLut[(size_t) i] = ramp (wf, (float) i / 255.0f);
}

void TopDisplay::analyse()
{
    auto& eng = proc.getEngine();
    sampleRate = (float) (proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0);
    const int end = eng.scopePos.load (std::memory_order_acquire);

    auto spectrum = [&] (std::array<std::atomic<float>, Engine::scopeSize>& ring, std::array<float, numBins>& out)
    {
        for (int i = 0; i < fftSize; ++i)
            work[(size_t) i] = ring[(size_t) ((end - fftSize + i) & (Engine::scopeSize - 1))].load (std::memory_order_relaxed);
        std::fill (work.begin() + fftSize, work.end(), 0.0f);
        window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        const float norm = 4.0f / (float) fftSize;   // a full scale sine reads 0 dB
        for (int k = 0; k < numBins; ++k)
        {
            const float f = std::max (10.0f, (float) k * sampleRate / (float) fftSize);
            const float tilt = 1.5f * std::log2 (f / 1000.0f) + 3.0f;   // a gentle tilt so the grit up top reads next to the sub
            out[(size_t) k] = juce::Decibels::gainToDecibels (work[(size_t) k] * norm, -140.0f) + tilt;
        }
    };
    spectrum (eng.scopePost, postNow);
    spectrum (eng.scopePre, preNow);

    for (int k = 0; k < numBins; ++k)   // quick rise, smooth fall
    {
        auto& s = postSmooth[(size_t) k]; s = postNow[(size_t) k] > s ? postNow[(size_t) k] : std::max (postNow[(size_t) k], s - 1.4f);
        auto& r = preSmooth[(size_t) k];  r = preNow[(size_t) k] > r ? preNow[(size_t) k] : std::max (preNow[(size_t) k], r - 1.4f);
    }

    for (int b = 0; b < heatBars; ++b)
    {
        const float f1 = 20.0f * std::pow (1000.0f, (float) b / heatBars), f2 = 20.0f * std::pow (1000.0f, (float) (b + 1) / heatBars);
        const float lv = juce::jlimit (0.0f, 1.0f, (rangeMaxDb (postSmooth, f1, f2) - dbLo) / -dbLo);
        barLevel[(size_t) b] = lv;
        if (lv >= barPeak[(size_t) b]) { barPeak[(size_t) b] = lv; barHold[(size_t) b] = 18; }
        else if (barHold[(size_t) b] > 0) --barHold[(size_t) b];
        else barPeak[(size_t) b] = std::max (lv, barPeak[(size_t) b] - 0.014f);
    }

    for (int i = 0; i < curvePoints; ++i)
    {
        const float f = 20.0f * std::pow (1000.0f, (float) i / (curvePoints - 1));
        curvePost[(size_t) i] = rangeMeanDb (postSmooth, f / 1.06f, f * 1.06f);
        curvePre[(size_t) i] = rangeMeanDb (preSmooth, f / 1.06f, f * 1.06f);
    }

    if (mode == waterfall)
    {
        wfImage.moveImageSection (0, 0, 1, 0, wfCols - 1, wfRows);
        juce::Image::BitmapData bd (wfImage, wfCols - 1, 0, 1, wfRows, juce::Image::BitmapData::writeOnly);
        for (int r = 0; r < wfRows; ++r)
        {
            const float t = 1.0f - ((float) r + 0.5f) / wfRows;
            const float f = 20.0f * std::pow (1000.0f, t);
            const float e = juce::jlimit (0.0f, 1.0f, (rangeMaxDb (postNow, f / 1.03f, f * 1.03f) + 66.0f) / 60.0f);
            bd.setPixelColour (0, r, wfLut[(size_t) juce::jlimit (0, 255, (int) (std::pow (e, 1.5f) * 255.0f))]);
        }
    }
}

void TopDisplay::update()
{
    const int th = lnfTheme (*this);
    if (th != lutTheme)
    {
        lutTheme = th;
        rebuildLut();
        wfImage.clear (wfImage.getBounds(), boxFill);
    }
    captureHit();
    if (mode != wave) analyse();
    repaint();
}

//==============================================================================
void TopDisplay::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    const juce::Rectangle<float> box ((float) getX(), (float) getY(), (float) getWidth(), (float) getHeight());
    drawPanel (g, box, boxFill, col::edge, 6.0f);
    {
        juce::Graphics::ScopedSaveState s (g);
        switch (mode)
        {
            case heat:      paintHeat (g); break;
            case prism:     paintPrism (g); break;
            case waterfall: paintWaterfall (g); break;
            default:        paintWave (g); break;
        }
    }
    paintHeader (g);
}

void TopDisplay::paintHeader (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const float right = text (g, 30.0f, 121.0f, modeTitle (mode), t.acc, 8.5f, W::bold, -1, 1.2f);
    text (g, right + 10.0f, 121.5f, modeHint (mode), col::muted, 8.0f, W::medium);

    // the switcher pills, right-aligned to the drawing area
    const auto f = LnF::inter (W::bold, 7.5f, 0.3f);
    std::array<float, numModes> wds {};
    float total = 0.0f;
    for (int i = 0; i < numModes; ++i) { wds[(size_t) i] = juce::GlyphArrangement::getStringWidth (f, modeName (i)) + 18.0f; total += wds[(size_t) i] + 4.0f; }
    float x = 688.0f - total + 4.0f;
    g.setFont (f);
    for (int i = 0; i < numModes; ++i)
    {
        const juce::Rectangle<float> r (x, 118.0f, wds[(size_t) i], 14.0f);
        switcherRects[(size_t) i] = r;
        if (i == mode)
        {
            g.setGradientFill (juce::ColourGradient (t.hi, r.getX(), r.getY(), t.lo, r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (rgb (18, 12, 14));
        }
        else
        {
            g.setColour (col::panel2); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (col::edge2); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            g.setColour (rgb (170, 170, 182));
        }
        g.drawText (modeName (i), r.translated (0.0f, 0.3f), juce::Justification::centred, false);
        x += wds[(size_t) i] + 4.0f;
    }
}

void TopDisplay::paintWave (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const float x0 = 30.0f, x1 = 688.0f, mid = (sy0 + sy1) * 0.5f, half = (sy1 - sy0) * 0.44f;
    g.setColour (grid);
    for (float fr : { 0.25f, 0.5f, 0.75f }) g.fillRect (x0 + (x1 - x0) * fr, sy0, 1.0f, sy1 - sy0);
    g.setColour (rgb (38, 38, 48));
    g.fillRect (x0, mid, x1 - x0, 1.0f);

    if (! haveHit)
    {
        text (g, (x0 + x1) * 0.5f, mid - 14.0f, "PLAY A NOTE", col::label, 9.0f, W::bold, 0, 1.6f);
        text (g, (x0 + x1) * 0.5f, mid + 2.0f, "each new note draws one hit of the 808 here", col::muted, 8.0f, W::medium, 0);
        return;
    }
    const int n = std::max (1, std::min (colsDone + (samplesInCol > 0 ? 1 : 0), waveCols));
    const float dx = (x1 - x0) / (float) waveCols;
    auto yOf = [&] (float v) { return mid - juce::jlimit (-1.1f, 1.1f, v) * half; };

    juce::Path band;
    band.startNewSubPath (x0, yOf (colMax[0]));
    for (int i = 1; i < n; ++i) band.lineTo (x0 + dx * (float) i, yOf (colMax[(size_t) i]));
    for (int i = n - 1; i >= 0; --i) band.lineTo (x0 + dx * (float) i, yOf (colMin[(size_t) i]));
    band.closeSubPath();
    g.setColour (t.acc.withAlpha (0.20f));
    g.fillPath (band);
    g.setColour (t.acc.withAlpha (0.45f));
    g.strokePath (band, juce::PathStrokeType (0.8f));

    juce::Path line;
    line.startNewSubPath (x0, yOf (colFirst[0]));
    for (int i = 1; i < n; ++i) line.lineTo (x0 + dx * (float) i, yOf (colFirst[(size_t) i]));
    strokeGlow (g, line, t.acc.interpolatedWith (juce::Colours::white, 0.25f), 1.2f, 0.8f);

    // the pitch drop, as a dashed line falling from the top
    if (hitDrop > 0.5f)
    {
        const float tau = std::max (0.0005f, hitDropMs * 0.001f / 3.0f);
        juce::Path pe;
        const int steps = 90;
        for (int i = 0; i <= steps; ++i)
        {
            const float tt = (float) waveSeconds * 0.6f * (float) i / steps;
            const float k = std::exp (-tt / tau);
            const float x = x0 + (x1 - x0) * tt / (float) waveSeconds, y = sy0 + 6.0f + (sy1 - sy0 - 20.0f) * (1.0f - k);
            if (i == 0) pe.startNewSubPath (x, y); else pe.lineTo (x, y);
        }
        juce::Path dashed;
        const float dash[] = { 3.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, pe, dash, 2);
        g.setColour (rgb (250, 250, 255, 0.85f));
        g.fillPath (dashed);

        const juce::String lbl = "PITCH DROP  +" + juce::String (juce::roundToInt (hitDrop)) + " st in " + juce::String (juce::roundToInt (hitDropMs)) + " ms";
        const auto f = LnF::inter (W::bold, 7.5f);
        const float tw = juce::GlyphArrangement::getStringWidth (f, lbl);
        const float lx = 688.0f - tw - 30.0f;
        g.setColour (boxFill.withAlpha (0.9f));
        g.fillRoundedRectangle (lx - 8.0f, sy0 - 2.0f, tw + 34.0f, 14.0f, 3.0f);
        g.setColour (rgb (250, 250, 255));
        g.fillRect (lx - 2.0f, sy0 + 5.0f, 12.0f, 1.0f);
        text (g, lx + 16.0f, sy0 + 1.0f, lbl, rgb (220, 220, 228), 7.5f, W::bold);
    }
}

void TopDisplay::paintHeat (juce::Graphics& g)
{
    const auto r = themeRamp (themeOf (*this));
    const float bw = aw / heatBars, gap = 1.3f, sh = (ah - gap * (heatSegs - 1)) / heatSegs;
    for (int b = 0; b < heatBars; ++b)
    {
        const float bx = ax + (float) b * bw, lv = barLevel[(size_t) b];
        const int lit = (int) std::floor (lv * heatSegs + 0.5f);
        if (lit > 0)
        {
            const float top = ay + ah - (float) lit * (sh + gap);
            g.setColour (ramp (r, lv).withAlpha (0.13f));
            g.fillRoundedRectangle (bx - 1.2f, top - 1.5f, bw + 2.4f, ay + ah - top + 1.5f, 2.0f);
        }
        for (int i = 0; i < heatSegs; ++i)
        {
            const float tt = ((float) i + 0.5f) / heatSegs;
            const float yy = ay + ah - (float) (i + 1) * sh - (float) i * gap;
            g.setColour (tt <= lv ? ramp (r, tt) : unlit);
            g.fillRect (bx + 0.8f, yy, bw - 1.6f, sh);
        }
        if (barPeak[(size_t) b] > 0.02f)
        {
            const int pi = std::min ((int) (barPeak[(size_t) b] * heatSegs), heatSegs - 1);
            const float yy = ay + ah - (float) (pi + 1) * sh - (float) pi * gap;
            g.setColour (rgb (255, 250, 240));
            g.fillRect (bx + 0.8f, yy, bw - 1.6f, sh * 0.6f);
        }
    }
    freqLabels (g, ax, aw, ay + ah + 1.5f);
}

void TopDisplay::paintPrism (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    g.setColour (grid);
    for (float f : { 30.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        g.fillRect (freqX (f, ax, aw), ay, 1.0f, ah);
    for (float db : { -12.0f, -24.0f, -36.0f, -48.0f })
        g.fillRect (ax, dbY (db, ay, ah), aw, 1.0f);

    auto curve = [&] (const std::array<float, curvePoints>& v)
    {
        juce::Path p;
        for (int i = 0; i < curvePoints; ++i)
        {
            const float x = ax + aw * (float) i / (curvePoints - 1), y = dbY (v[(size_t) i], ay, ah);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };
    const auto before = curve (curvePre), after = curve (curvePost);
    auto fill = after;
    fill.lineTo (ax + aw, ay + ah); fill.lineTo (ax, ay + ah); fill.closeSubPath();
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (fill);
        juce::ColourGradient hz (t.lo, ax, 0.0f, t.hi, ax + aw, 0.0f, false);
        hz.addColour (0.45, t.acc);
        g.setGradientFill (hz);
        g.fillRect (ax, ay, aw, ah);
        juce::ColourGradient vt (boxFill.withAlpha (0.1f), 0.0f, ay, boxFill.withAlpha (0.95f), 0.0f, ay + ah, false);
        vt.addColour (0.55, boxFill.withAlpha (0.5f));
        g.setGradientFill (vt);
        g.fillRect (ax, ay, aw, ah);
    }
    g.setColour (rgb (150, 150, 165, 0.6f));
    g.strokePath (before, juce::PathStrokeType (1.1f));
    strokeGlow (g, after, t.hi.interpolatedWith (juce::Colours::white, 0.4f), 1.4f, 0.9f);

    freqLabels (g, ax, aw, ay + ah + 1.5f);
    text (g, ax + aw - 4.0f, ay + 2.0f, "AFTER", t.hi, 7.5f, W::bold, 1);
    text (g, ax + aw - 40.0f, ay + 2.0f, "BEFORE", rgb (130, 130, 145), 7.5f, W::bold, 1);
}

void TopDisplay::paintWaterfall (juce::Graphics& g)
{
    const float x0 = 58.0f, w = 630.0f;
    const juce::Rectangle<float> area (x0, ay, w, ah);
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip; clip.addRoundedRectangle (area, 3.0f);
        g.reduceClipRegion (clip);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (wfImage, area);
        g.setGradientFill (juce::ColourGradient (boxFill, x0, 0.0f, boxFill.withAlpha (0.0f), x0 + 30.0f, 0.0f, false));
        g.fillRect (x0, ay, 30.0f, ah);
    }
    g.setColour (themeOf (*this).hi.withAlpha (0.6f));
    g.fillRect (x0 + w - 1.5f, ay, 1.0f, ah);
    for (auto [f, tx] : { std::pair { 50.0f, "50" }, { 200.0f, "200" }, { 1000.0f, "1k" }, { 5000.0f, "5k" } })
        text (g, x0 - 5.0f, ay + ah * (1.0f - std::log10 (f / 20.0f) / 3.0f) - 4.0f, tx, labelCol, 7.0f, W::medium, 1);
    text (g, x0 + w - 4.0f, ay + 2.0f, "NOW", themeOf (*this).hi, 7.5f, W::bold, 1);
    text (g, x0, ay + ah + 1.5f, "the last 4 seconds", labelCol, 7.0f, W::medium);
}

//==============================================================================
TalkPad::TalkPad (ToxnAudioProcessor& p)
    : proc (p), vowel (p.apvts.getParameter ("talk_vowel")), size (p.apvts.getParameter ("talk_size"))
{
    setTooltip ("TALK PAD: drag across to pick the vowel (A, E, I, O, U), up for a smaller mouth, down for a bigger one. "
                "The dot follows the vowel as MOVE sweeps it. Dragging here turns TALK on.");
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

TalkPad::~TalkPad()
{
    if (dragging) { vowel->endChangeGesture(); size->endChangeGesture(); proc.endBulkEdit(); }
}

juce::Rectangle<float> TalkPad::padArea() const { return { 722.0f, 138.0f, 248.0f, 86.0f }; }

void TalkPad::setFrom (juce::Point<float> pos)
{
    const auto a = padArea().reduced (14.0f, 8.0f);
    const float vx = juce::jlimit (0.0f, 1.0f, (pos.x - a.getX()) / a.getWidth());
    const float vy = juce::jlimit (0.0f, 1.0f, (pos.y - a.getY()) / a.getHeight());
    vowel->setValueNotifyingHost (vowel->convertTo0to1 (vx * 100.0f));
    size->setValueNotifyingHost (size->convertTo0to1 (12.0f - 24.0f * vy));
}

void TalkPad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMidiMenu (*this, "talk_vowel"); return; }   // the vowel, left to right, is the one to play
    proc.beginBulkEdit();   // switching TALK on and the drag are one undo step
    if (proc.getPlain ("talk_on") < 0.5f) proc.setParamPlain ("talk_on", 1.0f);
    dragging = true;
    vowel->beginChangeGesture(); size->beginChangeGesture();
    setFrom (e.position + getPosition().toFloat());
}

void TalkPad::mouseDrag (const juce::MouseEvent& e) { if (dragging) setFrom (e.position + getPosition().toFloat()); }

void TalkPad::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    vowel->endChangeGesture(); size->endChangeGesture();
    proc.endBulkEdit();
}

void TalkPad::update()
{
    const auto a = padArea().reduced (14.0f, 8.0f);
    const float v = proc.getEngine().vowelNow.load();
    const float sz = proc.getPlain ("talk_size");
    const juce::Point<float> pt (a.getX() + a.getWidth() * v, a.getY() + a.getHeight() * (12.0f - sz) / 24.0f);
    trail[(size_t) trailHead] = pt;
    trailHead = (trailHead + 1) % (int) trail.size();
    trailCount = std::min (trailCount + 1, (int) trail.size());
    repaint();
}

void TalkPad::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    const auto& t = themeOf (*this);
    const bool on = proc.getPlain ("talk_on") > 0.5f;
    drawPanel (g, { (float) getX(), (float) getY(), (float) getWidth(), (float) getHeight() }, boxFill, col::edge, 6.0f);
    text (g, 722.0f, 121.0f, "TALK PAD", on ? t.acc : col::muted, 8.5f, W::bold, -1, 1.2f);
    text (g, 970.0f, 121.5f, on ? "drag to make it speak" : "drag to switch TALK on", col::muted, 7.5f, W::medium, 1);

    const auto pad = padArea();
    drawPanel (g, pad, col::well, rgb (36, 36, 44), 4.0f);
    g.setColour (rgb (28, 28, 34));
    for (int i = 1; i < 4; ++i) g.fillRect (pad.getX() + pad.getWidth() * (float) i / 4.0f, pad.getY() + 2.0f, 1.0f, pad.getHeight() - 4.0f);
    for (int i = 1; i < 4; ++i) g.fillRect (pad.getX() + 2.0f, pad.getY() + pad.getHeight() * (float) i / 4.0f, pad.getWidth() - 4.0f, 1.0f);

    const auto a = pad.reduced (14.0f, 8.0f);
    const float vNow = proc.getEngine().vowelNow.load();
    static const char* vw[] = { "A", "E", "I", "O", "U" };
    for (int i = 0; i < 5; ++i)
    {
        const bool near = on && std::abs (vNow - (float) i * 0.25f) < 0.125f;
        text (g, a.getX() + a.getWidth() * (float) i * 0.25f, pad.getBottom() - 20.0f, vw[i],
              near ? t.hi : rgb (96, 96, 110), 12.0f, W::displayBlack, 0);
    }
    text (g, pad.getX() + 5.0f, pad.getY() + 3.0f, "SMALL", rgb (78, 78, 90), 6.5f, W::bold);
    text (g, pad.getX() + 5.0f, pad.getBottom() - 30.0f, "BIG", rgb (78, 78, 90), 6.5f, W::bold);

    if (trailCount < 2) return;
    const auto acc = on ? t.acc : rgb (90, 90, 102);
    const int n = trailCount;
    for (int k = 1; k < n; ++k)
    {
        const auto p0 = trail[(size_t) ((trailHead - n + k - 1 + (int) trail.size() * 2) % (int) trail.size())];
        const auto p1 = trail[(size_t) ((trailHead - n + k + (int) trail.size() * 2) % (int) trail.size())];
        g.setColour (acc.withAlpha (0.12f + 0.75f * (float) k / (float) n));
        g.drawLine ({ p0, p1 }, 2.0f);
    }
    const auto hp = trail[(size_t) ((trailHead - 1 + (int) trail.size()) % (int) trail.size())];
    if (on)
    {
        g.setColour (acc.withAlpha (0.18f)); g.fillEllipse (hp.x - 10.0f, hp.y - 10.0f, 20.0f, 20.0f);
        g.setColour (acc.withAlpha (0.35f)); g.fillEllipse (hp.x - 7.0f, hp.y - 7.0f, 14.0f, 14.0f);
    }
    g.setColour (on ? t.hi : rgb (120, 120, 132)); g.fillEllipse (hp.x - 5.0f, hp.y - 5.0f, 10.0f, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.4f)); g.drawEllipse (hp.x - 5.0f, hp.y - 5.0f, 10.0f, 10.0f, 1.0f);
}
} // namespace toxn::ui
