// TOXN - DSP tests. Run: ./ToxnDspTests  (exit code 0 = all passed)
#include "dsp/Engine.h"
#include <cstdio>

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")

using namespace toxn;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("   [line %d]\n", __LINE__); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

struct Note { double start, length; int note; float vel = 0.8f; };

static EngineParams defaults()
{
    EngineParams p;
    for (int i = 0; i < kMovePoints; ++i) p.points[(size_t) i] = defaultPoint (i) * 0.01f;
    return p;
}

template <typename F>
static juce::AudioBuffer<float> renderF (const EngineParams& p0, const std::vector<Note>& notes, double seconds, F&& onBlock,
                                         double sr = 48000.0, int block = 512, Engine* useEngine = nullptr)
{
    std::unique_ptr<Engine> local;   // on the heap: an Engine is ~140 KB and Windows gives main 1 MB of stack
    if (useEngine == nullptr) local = std::make_unique<Engine>();
    Engine& e = useEngine != nullptr ? *useEngine : *local;
    e.prepare (sr, block);
    const int total = (int) (sr * seconds);
    juce::AudioBuffer<float> out (2, total);
    out.clear();
    Transport t; t.hasHost = true; t.playing = true; t.bpm = 120.0;
    const double qps = t.bpm / 60.0 / sr;
    EngineParams p = p0;
    for (int pos = 0; pos < total; pos += block)
    {
        const int len = std::min (block, total - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
        juce::MidiBuffer midi;
        for (auto& n : notes)
        {
            const int on = (int) (n.start * sr), off = (int) ((n.start + n.length) * sr);
            if (on >= pos && on < pos + len) midi.addEvent (juce::MidiMessage::noteOn (1, n.note, n.vel), on - pos);
            if (off >= pos && off < pos + len) midi.addEvent (juce::MidiMessage::noteOff (1, n.note), off - pos);
        }
        t.ppq = pos * qps;
        onBlock (p, pos);
        e.process (view, midi, p, t);
    }
    return out;
}
static juce::AudioBuffer<float> render (const EngineParams& p, const std::vector<Note>& notes, double seconds, double sr = 48000.0, int block = 512,
                                        Engine* e = nullptr)
{
    return renderF (p, notes, seconds, [] (EngineParams&, int) {}, sr, block, e);
}

static float peak (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    float m = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = (int) (from * sr); i < std::min (b.getNumSamples(), (int) (to * sr)); ++i) m = std::max (m, std::abs (b.getSample (c, i)));
    return m;
}
static float rms (const juce::AudioBuffer<float>& b, double sr, double from, double to, int ch = 0)
{
    double s = 0.0; int n = 0;
    for (int i = (int) (from * sr); i < std::min (b.getNumSamples(), (int) (to * sr)); ++i) { s += b.getSample (ch, i) * b.getSample (ch, i); ++n; }
    return n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}
/** Pitch from upward zero crossings. */
static float pitchHz (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    int first = -1, last = -1, count = 0;
    for (int i = (int) (from * sr) + 1; i < (int) (to * sr); ++i)
        if (b.getSample (0, i - 1) < 0.0f && b.getSample (0, i) >= 0.0f) { if (first < 0) first = i; last = i; ++count; }
    return count > 1 ? (float) ((count - 1) * sr / (last - first)) : 0.0f;
}
/** Share of the energy above 1 kHz: a rough brightness. */
static float brightness (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    OnePoleHP hp; hp.setCutoff (sr, 1000.0);
    double hi = 0.0, all = 0.0;
    for (int i = 0; i < (int) (to * sr); ++i)
    {
        const float x = b.getSample (0, i);
        const float h = hp.process (hp.process (x, 0), 1);
        if (i >= (int) (from * sr)) { hi += h * h; all += x * x; }
    }
    return all > 0.0 ? (float) (hi / all) : 0.0f;
}
static bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}
static float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float m = 0.0f;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) m = std::max (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return m;
}

/** RMS of the side (L - R) and of the middle below about 90 Hz: is the low end mono? */
static void lowBand (const juce::AudioBuffer<float>& b, double sr, double from, double to, float& midLow, float& sideLow)
{
    LR4 a1, a2, c1, c2;   // a steep 48 dB/oct low-pass at 90 Hz, so the wide top end doesn't leak into the reading
    for (auto* f : { &a1, &a2, &c1, &c2 }) f->set (Biquad::Type::lowpass, sr, 90.0);
    double m = 0.0, s = 0.0; int n = 0;
    for (int i = 0; i < std::min (b.getNumSamples(), (int) (to * sr)); ++i)
    {
        const float l = b.getSample (0, i), r = b.getSample (1, i);
        const float ml = a2.process (a1.process (0.5f * (l + r))), sl = c2.process (c1.process (0.5f * (l - r)));
        if (i >= (int) (from * sr)) { m += ml * ml; s += sl * sl; ++n; }
    }
    midLow = n > 0 ? (float) std::sqrt (m / n) : 0.0f; sideLow = n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}
static float sideRms (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    double s = 0.0; int n = 0;
    for (int i = (int) (from * sr); i < std::min (b.getNumSamples(), (int) (to * sr)); ++i)
    { const float d = 0.5f * (b.getSample (0, i) - b.getSample (1, i)); s += d * d; ++n; }
    return n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}

static EngineParams heavy()
{
    auto p = defaults();
    p.gritOn = p.talkOn = p.moveOn = p.squashOn = true;
    p.wave = 3; p.shape = 0.5f;
    p.mangle = 1.0f;
    return p;
}

/** Like render, with mod wheel moves: (seconds, CC 1 value). */
static juce::AudioBuffer<float> renderCc (const EngineParams& p, const std::vector<Note>& notes, const std::vector<std::pair<double, int>>& ccs,
                                          double seconds, double sr = 48000.0, int block = 512)
{
    auto ep = std::make_unique<Engine>(); auto& e = *ep;
    e.prepare (sr, block);
    const int total = (int) (sr * seconds);
    juce::AudioBuffer<float> out (2, total);
    out.clear();
    Transport t; t.hasHost = true; t.playing = true; t.bpm = 120.0;
    for (int pos = 0; pos < total; pos += block)
    {
        const int len = std::min (block, total - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
        juce::MidiBuffer midi;
        for (auto& [at, v] : ccs) { const int i = (int) (at * sr); if (i >= pos && i < pos + len) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, v), i - pos); }
        for (auto& n : notes)
        {
            const int on = (int) (n.start * sr), off = (int) ((n.start + n.length) * sr);
            if (on >= pos && on < pos + len) midi.addEvent (juce::MidiMessage::noteOn (1, n.note, n.vel), on - pos);
            if (off >= pos && off < pos + len) midi.addEvent (juce::MidiMessage::noteOff (1, n.note), off - pos);
        }
        t.ppq = pos * t.bpm / 60.0 / sr;
        e.process (view, midi, p, t);
    }
    return out;
}

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);   // every line shows in the log, even if a test crashes
    const double sr = 48000.0;

    std::printf ("808 core\n");
    {
        auto p = defaults();
        auto b = render (p, { { 0.0, 1.0, 36 } }, 1.5);
        const float f = pitchHz (b, sr, 0.4, 0.9);
        CHECK (std::abs (f - 65.41f) < 1.0f, "MIDI 36 (C1 in Ableton) settles at 65.4 Hz (got %.2f)", f);
        const float early = pitchHz (b, sr, 0.0, 0.03);
        CHECK (early > 90.0f, "the pitch drop starts high (got %.1f Hz in the first 30 ms)", early);
        CHECK (peak (b, sr, 0, 1.5) < 1.0f && peak (b, sr, 0, 0.2) > 0.3f, "a clean 808 is loud and below 0 dB (peak %.2f)", peak (b, sr, 0, 1.5));
        CHECK (rms (b, sr, 0.9, 1.0) < rms (b, sr, 0.1, 0.2) * 0.5f, "808 DECAY fades while the note is held");
        CHECK (peak (b, sr, 1.3, 1.5) < 0.001f, "the note stops after its release");
        CHECK (std::abs (b.getSample (0, 0)) < 0.05f, "the first sample has no click with CLICK at 0 by default (got %.3f)", b.getSample (0, 0));
    }
    {
        auto p = defaults(); p.holdNote = true;
        auto b = render (p, { { 0.0, 2.0, 36 } }, 2.5);
        CHECK (rms (b, sr, 1.8, 1.95) > rms (b, sr, 0.3, 0.45) * 0.9f, "HOLD NOTE sustains as long as the MIDI note");
        CHECK (peak (b, sr, 2.3, 2.5) < 0.001f, "HOLD NOTE releases after the note ends");
    }
    {
        auto p = defaults(); p.glideMs = 80.0f; p.dropSt = 0.0f;
        auto b = render (p, { { 0.0, 0.6, 36 }, { 0.4, 0.6, 48 } }, 1.1);
        const float f = pitchHz (b, sr, 0.75, 0.95);
        CHECK (std::abs (f - 130.8f) < 2.0f, "overlapping notes glide to the new note (got %.1f Hz)", f);
        auto q = p; q.dropSt = 24.0f;
        auto d = render (q, { { 0.0, 0.6, 36 }, { 0.4, 0.6, 48 } }, 1.1);
        const float slide = pitchHz (d, sr, 0.40, 0.45);
        CHECK (slide < 135.0f, "a glide slides up without a new pitch drop (got %.1f Hz)", slide);
    }
    {
        auto p = defaults(); p.poly = true; p.dropSt = 0.0f; p.holdNote = true;
        auto mono = render (defaults(), { { 0.0, 0.5, 36 } }, 0.5);
        auto b = render (p, { { 0.0, 0.5, 36 }, { 0.0, 0.5, 43 }, { 0.0, 0.5, 48 } }, 0.5);
        CHECK (rms (b, sr, 0.2, 0.4) > rms (mono, sr, 0.2, 0.4) * 1.2f, "POLY plays a chord");
    }
    for (int w = 0; w < 5; ++w)
    {
        auto p = defaults(); p.wave = w; p.shape = 0.6f;
        auto b = render (p, { { 0.0, 0.5, 36 } }, 0.6);
        CHECK (allFinite (b) && peak (b, sr, 0, 0.6) < 1.0f && rms (b, sr, 0.1, 0.4) > 0.05f, "wave %d plays cleanly", w);
    }
    {
        auto p = defaults(); p.sub = 1.0f; p.subDown = true; p.dropSt = 0.0f; p.wave = 3;
        auto b = render (p, { { 0.0, 0.5, 48 } }, 0.5);
        CHECK (allFinite (b) && rms (b, sr, 0.1, 0.4) > 0.1f, "SUB adds a clean sine underneath");
    }

    std::printf ("MANGLE and modules\n");
    {
        auto clean = render (defaults(), { { 0.0, 0.8, 36 } }, 1.0);
        auto p = defaults(); p.gritOn = p.talkOn = p.moveOn = true; p.mangle = 0.0f; p.moveTo (kDestChop) = 1.0f;
        auto b = render (p, { { 0.0, 0.8, 36 } }, 1.0);
        CHECK (maxDiff (clean, b) == 0.0f, "MANGLE at 0%% gives the clean 808 exactly");
    }
    for (int type = 1; type < 8; ++type)
    {
        auto p = defaults(); p.gritOn = true; p.gritType = { type, 0, 0 }; p.gritDrive = { 0.7f, 0, 0 }; p.cleanHz = 0.0f;
        auto b = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        auto c = render (defaults(), { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (allFinite (b) && peak (b, sr, 0, 0.6) <= 1.0f && brightness (b, sr, 0.1, 0.5) > brightness (c, sr, 0.1, 0.5) * 3.0f,
               "GRIT type %d adds harmonics (%.4f vs clean %.4f)", type, brightness (b, sr, 0.1, 0.5), brightness (c, sr, 0.1, 0.5));
    }
    {
        auto p = defaults(); p.gritOn = true; p.gritMode = 1; p.gritType = { 3, 2, 1 };
        auto b = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (allFinite (b) && peak (b, sr, 0, 0.6) <= 1.0f, "GRIT in parallel stays clean of NaNs and under 0 dB");
    }
    {
        auto p = defaults(); p.talkOn = true; p.talkMode = 0; p.wave = 3; p.shape = 0.3f;
        p.vowel = 0.0f; auto a = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.vowel = 1.0f; auto u = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (brightness (a, sr, 0.1, 0.5) > brightness (u, sr, 0.1, 0.5) * 1.5f, "TALK: an A is brighter than a U (%.3f vs %.3f)",
               brightness (a, sr, 0.1, 0.5), brightness (u, sr, 0.1, 0.5));
        p.talkMode = 1; auto comb = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (allFinite (comb) && rms (comb, sr, 0.1, 0.5) > 0.02f, "TALK comb rings without blowing up");
    }
    {
        auto p = defaults(); p.moveOn = true; p.moveTo (kDestChop) = 1.0f; p.moveTo (kDestVowel) = 0.0f; p.moveTo (kDestGrit) = 0.0f; p.moveRate = 2; p.holdNote = true;
        p.dropSt = 0.0f; p.moveShape = 2;
        for (int i = 0; i < kMovePoints; ++i) p.points[(size_t) i] = i < 8 ? 1.0f : 0.0f;
        auto b = render (p, { { 0.0, 1.0, 36 } }, 1.0);
        const float hi = rms (b, sr, 0.52, 0.73), lo = rms (b, sr, 0.77, 0.98);
        CHECK (hi > 0.2f && lo < hi * 0.2f, "MOVE chops the volume in time (%.3f to %.3f)", lo, hi);
    }
    {
        auto p = defaults(); p.decayMs = 3000.0f;
        auto plain = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        p.squashOn = true; p.squashAmt = 0.9f; p.squashUp = 1.0f;
        auto sq = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        const float ratioPlain = rms (plain, sr, 1.6, 1.9) / rms (plain, sr, 0.1, 0.3);
        const float ratioSq = rms (sq, sr, 1.6, 1.9) / rms (sq, sr, 0.1, 0.3);
        CHECK (ratioSq > ratioPlain * 1.5f, "SQUASH lifts the tail (%.3f vs %.3f)", ratioSq, ratioPlain);
    }
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        auto b = render (heavy(), { { 0.0, 0.3, 36 }, { 0.25, 0.3, 39 }, { 0.6, 0.4, 31 } }, 1.2, rate);
        CHECK (allFinite (b) && peak (b, rate, 0, 1.2) <= 1.0f && rms (b, rate, 0.1, 1.0) > 0.05f, "everything on at %.0f Hz is finite, loud and under 0 dB", rate);
    }
    {
        auto a = render (heavy(), { { 0.0, 0.3, 36 }, { 0.25, 0.3, 39 } }, 0.7, sr, 512);
        auto b = render (heavy(), { { 0.0, 0.3, 36 }, { 0.25, 0.3, 39 } }, 0.7, sr, 61);
        CHECK (maxDiff (a, b) < 1.0e-4f, "the sound doesn't depend on the host's block size (diff %.6f)", maxDiff (a, b));
    }

    std::printf ("BANDS, FILTER, GROWL and the mod matrix\n");
    {
        auto p = defaults(); p.gritOn = true; p.gritType = { 0, 0, 0 }; p.wave = 3; p.shape = 0.4f;
        p.gritMode = 0; auto serial = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.gritMode = 2; auto bands = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (maxDiff (serial, bands) < 1.0e-4f, "GRIT BANDS split sums back to the input when all three are off (diff %.6f)", maxDiff (serial, bands));
    }
    {
        auto p = defaults(); p.gritOn = true; p.gritMode = 2; p.cleanHz = 0.0f; p.click = 0.0f; p.dropSt = 0.0f;
        p.gritDrive = { 0.9f, 0.9f, 0.9f };
        p.gritType = { 2, 0, 0 }; auto lows = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.gritType = { 0, 0, 2 }; auto highs = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (allFinite (lows) && peak (lows, sr, 0, 0.6) <= 1.0f, "GRIT BANDS stays finite and under 0 dB");
        CHECK (brightness (lows, sr, 0.1, 0.5) > brightness (highs, sr, 0.1, 0.5) * 3.0f,
               "GRIT BANDS only grits its own band: clipping the lows of a sine 808 tears it up, clipping the empty highs barely does (%.4f vs %.4f)",
               brightness (lows, sr, 0.1, 0.5), brightness (highs, sr, 0.1, 0.5));
    }
    {
        auto p = defaults(); p.wave = 3; p.shape = 0.3f; p.cleanHz = 0.0f;
        auto open = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.filtOn = true; p.filtType = 0; p.filtHz = 300.0f; p.filtKey = 0.0f;
        auto lp = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (brightness (lp, sr, 0.1, 0.5) < brightness (open, sr, 0.1, 0.5) * 0.3f, "FILTER low-pass darkens a saw (%.4f vs %.4f)",
               brightness (lp, sr, 0.1, 0.5), brightness (open, sr, 0.1, 0.5));
        p.filtType = 1; p.filtReso = 1.0f; p.filtDrive = 1.0f; p.filtHz = 2000.0f; p.mangle = 1.0f;
        auto bp = render (p, { { 0.0, 0.3, 36 }, { 0.3, 0.3, 43 } }, 0.6);
        CHECK (allFinite (bp) && peak (bp, sr, 0, 0.6) <= 1.0f && rms (bp, sr, 0.1, 0.5) > 0.01f, "FILTER band-pass at full resonance and drive stays finite and under 0 dB (peak %.3f, rms %.4f)", peak (bp, sr, 0, 0.6), rms (bp, sr, 0.1, 0.5));
    }
    {
        auto p = defaults(); p.filtOn = true; p.filtKey = 1.0f; p.filtHz = 500.0f; p.dropSt = 0.0f; p.holdNote = true;
        auto e1p = std::make_unique<Engine>(), e2p = std::make_unique<Engine>(); auto& e1 = *e1p; auto& e2 = *e2p;
        render (p, { { 0.0, 0.5, 36 } }, 0.4, sr, 512, &e1);
        render (p, { { 0.0, 0.5, 48 } }, 0.4, sr, 512, &e2);
        const float r = e2.cutoffNow.load() / e1.cutoffNow.load();
        CHECK (std::abs (r - 2.0f) < 0.05f, "FILTER key follow at 100%% opens an octave for an octave up (ratio %.3f)", r);
    }
    {
        auto p = defaults(); p.moveOn = true; p.moveTo (kDestVowel) = 0.0f; p.moveTo (kDestGrit) = 0.0f;
        p.wave = 3; p.shape = 0.3f; p.cleanHz = 0.0f; p.holdNote = true; p.dropSt = 0.0f;
        p.filtOn = true; p.filtHz = 150.0f; p.filtKey = 0.0f;
        p.mod[1][kDestFilter] = 48.0f; p.envDecayMs = 250.0f;
        auto b = render (p, { { 0.0, 1.0, 36 } }, 1.0);
        CHECK (brightness (b, sr, 0.0, 0.08) > brightness (b, sr, 0.6, 0.9) * 3.0f, "ENV > FILTER opens the filter at the hit and closes it (%.4f vs %.4f)",
               brightness (b, sr, 0.0, 0.08), brightness (b, sr, 0.6, 0.9));
    }
    {
        auto p = defaults(); p.moveOn = true; p.moveTo (kDestVowel) = 0.0f; p.moveTo (kDestGrit) = 0.0f; p.dropSt = 0.0f; p.holdNote = true;
        p.mod[2][kDestPitch] = 12.0f;
        auto hard = render (p, { { 0.0, 0.8, 36, 1.0f } }, 0.8);
        const float f = pitchHz (hard, sr, 0.3, 0.7);
        CHECK (std::abs (f - 130.8f) < 2.0f, "VELOCITY > PITCH: a full-velocity hit plays 12 semitones up (got %.1f Hz)", f);
        p.moveOn = false;
        auto off = render (p, { { 0.0, 0.8, 36, 1.0f } }, 0.8);
        CHECK (std::abs (pitchHz (off, sr, 0.3, 0.7) - 65.41f) < 1.0f, "the matrix rests when MOVE is off");
    }
    {
        auto p = defaults(); p.moveOn = true; p.moveTo (kDestVowel) = 0.0f; p.moveTo (kDestGrit) = 0.0f;
        p.wave = 4; p.shape = 0.0f; p.holdNote = true; p.dropSt = 0.0f; p.mod[1][kDestShape] = 1.0f; p.envDecayMs = 200.0f;
        auto b = render (p, { { 0.0, 1.0, 36 } }, 1.0);
        CHECK (brightness (b, sr, 0.0, 0.06) > brightness (b, sr, 0.6, 0.9) * 3.0f, "ENV > SHAPE on the FM wave gives a bright FM hit that settles (%.4f vs %.4f)",
               brightness (b, sr, 0.0, 0.06), brightness (b, sr, 0.6, 0.9));
    }
    {
        auto p = defaults(); p.holdNote = true; p.dropSt = 0.0f;
        auto e1p = std::make_unique<Engine>(), e2p = std::make_unique<Engine>(); auto& e1 = *e1p; auto& e2 = *e2p;
        p.growl = 0.6f; auto mid = render (p, { { 0.0, 0.5, 36 } }, 0.4, sr, 512, &e1);
        CHECK (std::abs (e1.pitchNow.load() - 36.0f) < 0.01f, "GROWL at 60%% keeps the 808 in tune (MIDI %.2f)", e1.pitchNow.load());
        p.growl = 1.0f; auto top = render (p, { { 0.0, 0.5, 36 } }, 0.4, sr, 512, &e2);
        CHECK (std::abs (e2.pitchNow.load() - 36.0f) < 0.01f, "GROWL at 100%% keeps the note in tune too (MIDI %.2f)", e2.pitchNow.load());
        auto q = defaults(); q.wave = 3; q.cleanHz = 0.0f;
        q.growl = 0.3f; auto wah = render (q, { { 0.0, 0.5, 36 } }, 0.5);
        q.growl = 0.9f; auto crush = render (q, { { 0.0, 0.5, 36 } }, 0.5);
        CHECK (allFinite (crush) && peak (crush, sr, 0, 0.5) <= 1.0f && rms (crush, sr, 0.1, 0.4) > 0.02f, "GROWL at 90%% is finite, under 0 dB and not silent");
        CHECK (brightness (crush, sr, 0.1, 0.4) > brightness (wah, sr, 0.1, 0.4) * 1.5f, "GROWL gets brighter and crunchier as it goes up (%.4f vs %.4f)",
               brightness (crush, sr, 0.1, 0.4), brightness (wah, sr, 0.1, 0.4));
        auto clean = render (defaults(), { { 0.0, 0.5, 36 } }, 0.5);
        auto zero = defaults(); zero.growl = 0.0f;
        CHECK (maxDiff (clean, render (zero, { { 0.0, 0.5, 36 } }, 0.5)) == 0.0f, "GROWL at 0 leaves the sound exactly as it was");
    }
    {
        auto p = heavy(); p.gritMode = 2; p.filtOn = true; p.filtType = 1; p.growl = 0.65f;
        p.mod[0][kDestFilter] = 24.0f; p.mod[1][kDestGrowl] = 0.3f; p.mod[2][kDestShape] = 0.5f;
        auto a = render (p, { { 0.0, 0.3, 36 }, { 0.25, 0.3, 39 } }, 0.7, sr, 512);
        auto b = render (p, { { 0.0, 0.3, 36 }, { 0.25, 0.3, 39 } }, 0.7, sr, 61);
        CHECK (allFinite (a) && peak (a, sr, 0, 0.7) <= 1.0f, "every new feature on at once is finite and under 0 dB");
        CHECK (maxDiff (a, b) < 1.0e-4f, "with every new feature on, the sound still doesn't depend on the block size (diff %.6f)", maxDiff (a, b));
    }

    std::printf ("LAYER, SQUASH, TALK DRIVE\n");
    {
        auto p = defaults(); p.holdNote = true; p.dropSt = 0.0f; p.cleanHz = 120.0f;
        auto off = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.midOn = true; p.midLevel = 0.8f; p.midFm = 0.5f; p.midFb = 0.3f;
        auto on = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (allFinite (on) && peak (on, sr, 0, 0.6) <= 1.0f, "LAYER on is finite and under 0 dB");
        CHECK (brightness (on, sr, 0.1, 0.5) > brightness (off, sr, 0.1, 0.5) * 2.0f, "LAYER adds a bright FM mid layer (%.4f vs %.4f)",
               brightness (on, sr, 0.1, 0.5), brightness (off, sr, 0.1, 0.5));
        auto lvl0 = p; lvl0.midLevel = 0.0f;
        CHECK (maxDiff (off, render (lvl0, { { 0.0, 0.6, 36 } }, 0.6)) < 1.0e-6f, "LAYER at level 0 leaves the sound as it was");
        auto lo = p; lo.midFm = 0.05f; lo.midFb = 0.0f;
        auto hi = p; hi.midFm = 0.9f; hi.midFb = 0.6f;
        auto a = render (lo, { { 0.0, 0.6, 36 } }, 0.6), b = render (hi, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (brightness (b, sr, 0.1, 0.5) > brightness (a, sr, 0.1, 0.5) * 1.3f, "more LAYER FM is brighter (%.4f vs %.4f)",
               brightness (b, sr, 0.1, 0.5), brightness (a, sr, 0.1, 0.5));
        auto a1 = render (hi, { { 0.0, 0.3, 36 }, { 0.3, 0.3, 41 } }, 0.6, sr, 512);
        auto a2 = render (hi, { { 0.0, 0.3, 36 }, { 0.3, 0.3, 41 } }, 0.6, sr, 77);
        CHECK (maxDiff (a1, a2) < 1.0e-4f, "LAYER doesn't depend on the block size (diff %.6f)", maxDiff (a1, a2));
    }
    {
        auto p = heavy(); p.midOn = true; p.squashOn = false;
        auto dry = render (p, { { 0.0, 0.8, 36 } }, 0.8);
        p.squashOn = true; p.squashAmt = 0.8f;
        auto sq = render (p, { { 0.0, 0.8, 36 } }, 0.8);
        CHECK (allFinite (sq) && peak (sq, sr, 0, 0.8) <= 1.0f, "SQUASH is finite and under 0 dB");
        CHECK (rms (sq, sr, 0.1, 0.7) > rms (dry, sr, 0.1, 0.7) * 0.7f, "SQUASH keeps the level up instead of cutting it (%.3f vs %.3f)",
               rms (sq, sr, 0.1, 0.7), rms (dry, sr, 0.1, 0.7));
        const float crest = peak (sq, sr, 0.1, 0.7) / std::max (1.0e-6f, rms (sq, sr, 0.1, 0.7));
        CHECK (crest < 3.2f, "SQUASH makes it dense (crest %.2f)", crest);
    }
    {
        auto p = heavy(); p.talkOn = true; p.postDrive = 0.0f;
        auto a = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.postDrive = 0.7f;
        auto b = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        CHECK (allFinite (b) && peak (b, sr, 0, 0.6) <= 1.0f, "TALK DRIVE is finite and under 0 dB");
        CHECK (maxDiff (a, b) > 0.01f, "TALK DRIVE changes the sound");
    }

    std::printf ("FILTER types, MOVE 2, UNISON, NOISE\n");
    {
        // the new controls at their defaults leave the sound exactly as it was
        auto p = heavy(); p.midOn = true; p.filtOn = true;
        const std::vector<Note> riff { { 0.0, 0.5, 36 }, { 0.6, 0.6, 39 } };
        auto a = render (p, riff, 1.3);
        auto q = p; q.uniDetune = 0.9f; q.uniSpread = 1.0f; q.noiseColor = 0.9f; q.move2Rate = 5; q.move2Wave = 5;
        auto b = render (q, riff, 1.3);
        CHECK (maxDiff (a, b) == 0.0f, "with UNISON off, NOISE at 0 and MOVE 2 unrouted, nothing changes (diff %.2g)", maxDiff (a, b));
    }
    {
        auto p = heavy(); p.midOn = true; p.width = 0.0f;
        p.uniVoices = 5; p.uniDetune = 0.5f; p.uniSpread = 1.0f;
        auto b = render (p, { { 0.0, 1.0, 36 } }, 1.0);
        auto p1 = p; p1.uniVoices = 1;
        auto a = render (p1, { { 0.0, 1.0, 36 } }, 1.0);
        CHECK (allFinite (b) && peak (b, sr, 0, 1.0) <= 1.0f, "UNISON is finite and under 0 dB");
        CHECK (sideRms (b, sr, 0.1, 0.9) > 0.02f && sideRms (a, sr, 0.1, 0.9) < 1.0e-6f,
               "UNISON SPREAD makes it wide (side %.3f, off %.2g)", sideRms (b, sr, 0.1, 0.9), sideRms (a, sr, 0.1, 0.9));
        float ml = 0.0f, sl = 0.0f;
        lowBand (b, sr, 0.1, 0.9, ml, sl);
        CHECK (sl < ml * 0.03f, "the low end stays mono with UNISON on (side lows %.4f vs middle lows %.4f)", sl, ml);
        auto c = render (p, { { 0.0, 1.0, 36 } }, 1.0, sr, 97);
        CHECK (maxDiff (b, c) < 1.0e-4f, "UNISON sounds the same at any block size (diff %.2g)", maxDiff (b, c));
        auto off = p; off.midOn = false;
        auto d = render (off, { { 0.0, 1.0, 36 } }, 1.0);
        auto off1 = off; off1.uniVoices = 1;
        CHECK (maxDiff (d, render (off1, { { 0.0, 1.0, 36 } }, 1.0)) == 0.0f, "UNISON sleeps while the LAYER is off");
    }
    {
        auto p = defaults(); p.midOn = true; p.midLevel = 0.2f; p.gritOn = true; p.mangle = 0.5f;
        p.noiseLevel = 0.6f; p.noiseColor = 0.1f;
        auto dark = render (p, { { 0.0, 0.8, 36 } }, 0.8);
        p.noiseColor = 0.95f;
        auto bright = render (p, { { 0.0, 0.8, 36 } }, 0.8);
        auto q = p; q.noiseLevel = 0.0f;
        auto none = render (q, { { 0.0, 0.8, 36 } }, 0.8);
        CHECK (allFinite (bright) && maxDiff (none, bright) > 0.01f, "NOISE adds to the sound");
        const float bd = brightness (dark, sr, 0.05, 0.7), bb = brightness (bright, sr, 0.05, 0.7);
        CHECK (bb > bd * 1.3f, "NOISE COLOR turns it from rumble to hiss (above 1 kHz: %.3f to %.3f)", bd, bb);
        float ml = 0.0f, sl = 0.0f;
        lowBand (bright, sr, 0.05, 0.7, ml, sl);
        float ml0 = 0.0f, sl0 = 0.0f;
        lowBand (none, sr, 0.05, 0.7, ml0, sl0);
        CHECK (std::abs (ml - ml0) < ml0 * 0.1f, "NOISE leaves the sub alone (lows %.3f vs %.3f)", ml, ml0);
    }
    {
        auto p = defaults(); p.wave = 3; p.holdNote = true; p.filtOn = true; p.filtHz = 900.0f; p.filtReso = 0.3f;
        auto lp = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.filtType = 2; auto hp = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        p.filtType = 3; auto notch = render (p, { { 0.0, 0.6, 36 } }, 0.6);
        const float bl = brightness (lp, sr, 0.1, 0.55), bh = brightness (hp, sr, 0.1, 0.55);
        CHECK (allFinite (hp) && allFinite (notch), "HIGH-PASS and NOTCH are finite");
        CHECK (bh > bl * 2.0f, "HIGH-PASS is brighter than LOW-PASS at the same cutoff (%.3f vs %.3f)", bh, bl);
        CHECK (maxDiff (notch, lp) > 0.01f && maxDiff (notch, hp) > 0.01f, "NOTCH is its own sound");
        float ml = 0.0f, sl = 0.0f, mlh = 0.0f, slh = 0.0f;
        lowBand (lp, sr, 0.1, 0.55, ml, sl); lowBand (hp, sr, 0.1, 0.55, mlh, slh);
        CHECK (mlh > ml * 0.8f, "HIGH-PASS thins the mangled part, not the clean sub (lows %.3f vs %.3f)", mlh, ml);
    }
    {
        auto p = defaults(); p.wave = 3; p.holdNote = true; p.filtOn = true; p.filtHz = 600.0f; p.moveOn = true;
        p.mod = {}; p.mangle = 0.5f;
        auto still = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        p.mod[3][kDestFilter] = 24.0f; p.move2Rate = 4;
        auto sine = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        p.move2Wave = 4; auto square = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        p.move2Wave = 5; auto rnd = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        CHECK (maxDiff (still, sine) > 0.02f, "MOVE 2 in the matrix moves the FILTER");
        CHECK (maxDiff (sine, square) > 0.02f && allFinite (rnd), "MOVE 2's waves sound different, random is finite");
        auto rnd2 = render (p, { { 0.0, 2.0, 36 } }, 2.0, sr, 128);
        CHECK (maxDiff (rnd, rnd2) < 5.0e-3f, "MOVE 2 random is the same at any block size (diff %.2g)", maxDiff (rnd, rnd2));
        p.moveOn = false; auto offB = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        CHECK (maxDiff (still, offB) == 0.0f, "MOVE 2 sleeps with MOVE's power off");
    }
    {
        auto p = heavy(); p.midOn = true; p.filtOn = true; p.filtType = 3; p.squashOn = true; p.mangle = 1.0f; p.growl = 1.0f;
        p.uniVoices = 7; p.uniDetune = 1.0f; p.uniSpread = 1.0f; p.noiseLevel = 1.0f; p.noiseColor = 1.0f;
        p.mod[3][kDestGrowl] = 1.0f; p.move2Wave = 5; p.poly = true;
        auto b = render (p, { { 0.0, 1.0, 36 }, { 0.0, 1.0, 43 }, { 0.2, 0.8, 48 } }, 1.2);
        CHECK (allFinite (b) && peak (b, sr, 0, 1.2) <= 1.0f, "everything new at full, in POLY, stays finite and under 0 dB (peak %.2f)", peak (b, sr, 0, 1.2));
    }

    std::printf ("PRINT\n");
    {
        auto p = heavy();
        auto pd = Engine::renderPrint (p, sr, 120.0, nullptr);
        CHECK (pd->samples.size() == (size_t) (2.0 * sr) && pd->layers == 1, "a 1-bar print at 120 bpm is 2 seconds long (%d samples)", (int) pd->samples.size());
        float m = 0.0f; for (float x : pd->samples) m = std::max (m, std::abs (x));
        CHECK (m > 0.1f, "the print has sound in it");

        auto ep = std::make_unique<Engine>(); auto& e = *ep;   // on the heap: an Engine is ~140 KB and Windows gives main 1 MB of stack
        e.setPrint (pd);
        auto q = defaults(); q.printOn = true; q.printLoop = true;
        auto b = render (q, { { 0.0, 3.0, 48 } }, 3.0, sr, 512, &e);
        CHECK (allFinite (b) && rms (b, sr, 2.2, 2.9) > 0.02f, "a print one octave up loops past its end");

        // pitch follows the note: print a clean sine and play it an octave up
        auto c = defaults(); c.dropSt = 0.0f; c.holdNote = true;
        auto sine = Engine::renderPrint (c, sr, 120.0, nullptr);
        auto e2p = std::make_unique<Engine>(); auto& e2 = *e2p; e2.setPrint (sine);
        auto q2 = defaults(); q2.printOn = true;
        auto b2 = render (q2, { { 0.0, 1.0, 48 } }, 1.0, sr, 512, &e2);
        const float f = pitchHz (b2, sr, 0.3, 0.8);
        CHECK (std::abs (f - 130.8f) < 2.0f, "a print plays at the note's pitch (got %.1f Hz)", f);

        auto again = Engine::renderPrint (q, sr, 120.0, pd);
        CHECK (again->layers == 2, "printing over a print stacks a layer");
    }

    std::printf ("0.4: BODY\n");
    {
        auto p = heavy(); p.body = 0.0f;
        auto a = render (p, { { 0.0, 1.5, 29 } }, 1.5);
        auto q = p; q.mod[kSrcWheel][kDestGrowl] = 0.8f; q.wheelEnv = 0.5f;   // routed, but the wheel stays down
        auto b = render (q, { { 0.0, 1.5, 29 } }, 1.5);
        CHECK (maxDiff (a, b) == 0.0f, "with the mod wheel down, WHEEL routes change nothing (diff %.6f)", maxDiff (a, b));
        auto c = p; c.body = 0.6f;
        auto bb = render (c, { { 0.0, 1.5, 29 } }, 1.5);
        CHECK (allFinite (bb) && peak (bb, sr, 0, 1.5) < 1.0f, "BODY stays finite and under 0 dB");
        // energy around 100-300 Hz: band-pass both with the same filter
        auto band = [&] (const juce::AudioBuffer<float>& x)
        {
            juce::dsp::IIR::Filter<float> f; f.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 175.0, 0.9);
            double s2 = 0.0; int n = 0;
            for (int i = 0; i < x.getNumSamples(); ++i) { const float y = f.processSample (x.getSample (0, i)); if (i > (int) (0.3 * sr)) { s2 += y * y; ++n; } }
            return (float) std::sqrt (s2 / std::max (1, n));
        };
        const float before = band (a), after = band (bb);
        CHECK (after > before * 1.2f, "BODY fills the low mids of a heavy growl (%.4f > %.4f)", after, before);
    }

    std::printf ("0.4: GLIDE\n");
    {
        auto p = defaults(); p.dropSt = 0.0f; p.glideMs = 300.0f; p.holdNote = true;
        auto gap = render (p, { { 0.0, 0.4, 36 }, { 0.5, 1.0, 48 } }, 1.5);
        const float f0 = pitchHz (gap, sr, 0.55, 0.62);
        CHECK (f0 > 120.0f, "OVERLAP: a note after a gap starts on its own pitch (%.1f Hz)", f0);
        auto q = p; q.glideAlways = true;
        auto alw = render (q, { { 0.0, 0.4, 36 }, { 0.5, 1.0, 48 } }, 1.5);
        const float f1 = pitchHz (alw, sr, 0.52, 0.58);
        CHECK (f1 < 100.0f, "ALWAYS: a note after a gap slides in from the last note (%.1f Hz)", f1);
        CHECK (std::abs (pitchHz (alw, sr, 1.1, 1.4) - 130.8f) < 2.0f, "ALWAYS: and lands on its own pitch");
        auto pp = q; pp.poly = true;
        auto poly = render (pp, { { 0.0, 0.4, 36 }, { 0.5, 1.0, 48 } }, 1.5);
        CHECK (pitchHz (poly, sr, 0.52, 0.58) < 100.0f, "ALWAYS works in POLY too");

        auto curve = [&] (int c)
        {
            auto r = defaults(); r.dropSt = 0.0f; r.glideMs = 600.0f; r.holdNote = true; r.glideCurve = c;
            auto b = render (r, { { 0.0, 1.2, 48 }, { 0.5, 1.0, 60 } }, 1.5);
            return pitchHz (b, sr, 0.78, 0.82);
        };
        const float smooth = curve (0), linear = curve (1), swoop = curve (2);
        CHECK (swoop < linear && linear < smooth, "SWOOP hangs back, LINEAR is in between, SMOOTH rushes (%.0f < %.0f < %.0f Hz)", swoop, linear, smooth);
        auto r = defaults(); r.dropSt = 0.0f; r.glideMs = 600.0f; r.holdNote = true; r.glideCurve = 1;
        auto b = render (r, { { 0.0, 2.0, 48 }, { 0.5, 1.5, 60 } }, 2.0);
        CHECK (std::abs (pitchHz (b, sr, 1.3, 1.6) - 261.6f) < 3.0f, "LINEAR lands on the note");
    }

    std::printf ("0.4: MOD WHEEL\n");
    {
        auto p = defaults(); p.dropSt = 0.0f; p.holdNote = true; p.moveOn = false;
        p.mod[kSrcWheel][kDestPitch] = 12.0f;
        auto b = renderCc (p, { { 0.0, 1.5, 36 } }, { { 0.5, 127 } }, 1.5);
        CHECK (std::abs (pitchHz (b, sr, 0.2, 0.45) - 65.4f) < 1.5f, "wheel down: the note as played");
        const float up = pitchHz (b, sr, 1.0, 1.4);
        CHECK (std::abs (up - 130.8f) < 2.0f, "WHEEL > PITCH +12 with the wheel up: an octave higher, with MOVE off (%.1f Hz)", up);
        auto g = heavy(); g.mod[kSrcWheel][kDestGrowl] = 1.0f; g.moveOn = false;
        auto w0 = renderCc (g, { { 0.0, 1.5, 29 } }, {}, 1.5);
        auto w1 = renderCc (g, { { 0.0, 1.5, 29 } }, { { 0.0, 127 } }, 1.5);
        auto gf = g; gf.growl = 1.0f; gf.mod[kSrcWheel][kDestGrowl] = 0.0f;
        auto w2 = renderCc (gf, { { 0.0, 1.5, 29 } }, {}, 1.5);
        juce::AudioBuffer<float> d1 (2, w1.getNumSamples()), d0 (2, w1.getNumSamples());
        for (int c = 0; c < 2; ++c) for (int i = 0; i < w1.getNumSamples(); ++i)
        { d1.setSample (c, i, w1.getSample (c, i) - w2.getSample (c, i)); d0.setSample (c, i, w0.getSample (c, i) - w2.getSample (c, i)); }
        CHECK (rms (d1, sr, 0.5, 1.4) < rms (d0, sr, 0.5, 1.4) * 0.1f, "WHEEL > GROWL 100%% with the wheel up sounds like the GROWL fader up (%.4f vs %.4f)",
               rms (d1, sr, 0.5, 1.4), rms (d0, sr, 0.5, 1.4));
    }

    std::printf ("0.4: WAVETABLE\n");
    {
        const auto& tables = factoryWavetables();
        CHECK ((int) tables.size() == kNumFactoryTables, "%d factory wavetables", (int) tables.size());
        bool ok = true;
        for (auto& t : tables) ok = ok && t != nullptr && t->numFrames == 32;
        CHECK (ok, "each has 32 waves");
        float lastB = -1.0f; bool differ = true;
        for (int k = 0; k < kNumFactoryTables; ++k)
        {
            auto p = defaults(); p.midOn = true; p.midType = 1; p.wtTable = k; p.wtPos = 0.7f; p.gritOn = true;
            auto b = render (p, { { 0.0, 0.8, 36 }, { 0.8, 0.7, 84 } }, 1.5);
            ok = ok && allFinite (b) && rms (b, sr, 0.2, 0.7) > 0.02f && peak (b, sr, 0, 1.5) < 1.0f;
            const float br = brightness (b, sr, 0.2, 0.7);
            if (std::abs (br - lastB) < 1.0e-5f) differ = false;
            lastB = br;
        }
        CHECK (ok, "every table plays, low and high, finite and under 0 dB");
        CHECK (differ, "the tables sound different from each other");
        // a sine table at a high note: band-limited, so almost nothing but the fundamental
        {
            std::vector<float> raw ((size_t) Wavetable::frameLen);
            for (int i = 0; i < Wavetable::frameLen; ++i) raw[(size_t) i] = (float) (2.0 * i / Wavetable::frameLen - 1.0);   // a saw
            auto saw = makeWavetable (raw, 1, "saw");
            // at 4 kHz only 5 harmonics fit below 22 kHz: every sample read must stay within the band-limited wave's range
            double s2 = 0.0; float mx = 0.0f;
            const double dt = 4000.0 / 44100.0;
            double ph = 0.0;
            for (int i = 0; i < 44100; ++i) { const float y = saw->read (ph, 0.0f, dt, 0.0f); mx = std::max (mx, std::abs (y)); s2 += y * y; ph += dt; if (ph >= 1.0) ph -= 1.0; }
            CHECK (mx < 1.3f && s2 > 100.0, "a saw at 4 kHz plays band-limited (peak %.2f)", mx);
            auto ep = std::make_unique<Engine>(); auto& e = *ep; e.setUserWavetable (saw);
            auto p = defaults(); p.midOn = true; p.midType = 1; p.wtTable = kUserTable; p.gritOn = true;
            auto b = render (p, { { 0.0, 1.0, 36 } }, 1.0, sr, 512, &e);
            auto q = p; q.wtTable = 0;
            auto c = render (q, { { 0.0, 1.0, 36 } }, 1.0);
            CHECK (allFinite (b) && maxDiff (b, c) > 0.01f, "YOURS plays your own table");
        }
        std::vector<float> raw;
        std::vector<float> src (3 * Wavetable::frameLen + 100, 0.25f);
        CHECK (wavesFromAudio (src.data(), (int) src.size(), raw) == 3, "a WAV of three 2048-sample waves loads as three");
        std::vector<float> one (600, 0.1f);
        CHECK (wavesFromAudio (one.data(), 600, raw) == 1 && raw.size() == (size_t) Wavetable::frameLen, "a single cycle is stretched to 2048");
    }

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
