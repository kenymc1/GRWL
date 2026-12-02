#pragma once
// TOXN - the building blocks of the chain: crossovers, the GRIT shapers, TALK's formants and comb, SQUASH's bands.
#include "Common.h"
#include "EngineParams.h"

namespace toxn
{
/** Butterworth pair (Linkwitz-Riley 4th order) lowpass or highpass, mono. */
struct LR4
{
    Biquad a, b;
    void set (Biquad::Type t, double sr, double hz) { a.design (t, sr, hz, 0.70710678); b.design (t, sr, hz, 0.70710678); }
    void reset() { a.reset(); b.reset(); }
    inline float process (float x) noexcept { return b.process (a.process (x, 0), 0); }
};

/** Splits a signal in two at a frequency: low through an LR4 lowpass, high is what's left, so they always add back exactly. */
struct Splitter
{
    LR4 lp;
    double sr = 44100.0; float hz = -1.0f;
    void prepare (double s) { sr = s; hz = -1.0f; lp.reset(); }
    void setFreq (float f) { if (std::abs (f - hz) > 0.01f) { hz = f; lp.set (Biquad::Type::lowpass, sr, std::max (10.0f, f)); } }
    void reset() { lp.reset(); }
    inline void process (float x, float& low, float& high) noexcept { low = lp.process (x); high = x - low; }
};

/** A true 24 dB/oct high-pass (LR4). Unlike the Splitter's high side, nothing below the corner leaks through. */
struct HighPass4
{
    LR4 hp;
    double sr = 44100.0; float hz = -1.0f;
    void prepare (double s) { sr = s; hz = -1.0f; hp.reset(); }
    void setFreq (float f) { if (std::abs (f - hz) > 0.01f) { hz = f; hp.set (Biquad::Type::highpass, sr, std::max (10.0f, f)); } }
    void reset() { hp.reset(); }
    inline float process (float x) noexcept { return hp.process (x); }
};

//==============================================================================
/** One GRIT stage. Runs at the oversampled rate. */
struct GritStage
{
    double sr = 88200.0;
    OnePoleLP toneLp;
    OnePoleHP dc;
    float hold = 0.0f, holdCount = 0.0f;

    void prepare (double s) { sr = s; toneLp.setCutoff (sr, 900.0); dc.setCutoff (sr, 12.0); reset(); }
    void reset() { toneLp.reset(); dc.reset(); hold = 0.0f; holdCount = 0.0f; }

    /** drive 0..2 (1 = full knob, 2 = MANGLE all the way), tone and bias -1..1. */
    inline float process (int type, float x, float drive, float tone, float bias) noexcept
    {
        float y = x;
        const float d = clampf (drive, 0.0f, 2.0f);
        const float b = bias * 0.6f;
        switch (type)
        {
            case 1: // tube: warm, rounded
            {
                const float g = dbToGain (d * 24.0f);
                y = std::tanh (x * g + b) - std::tanh (b);
                y += 0.15f * d * y * y;   // a little even harmonic
                break;
            }
            case 2: // hard clip
            {
                const float g = dbToGain (d * 30.0f);
                y = clampf (x * g + b, -1.0f, 1.0f);
                break;
            }
            case 3: // wavefolder: folds the wave back on itself for metallic screech
            {
                const float g = 1.0f + d * 7.0f;
                y = std::sin (kPi * 0.5f * (x * g + b));
                break;
            }
            case 4: // bitcrush: fewer bits and a lower sample rate
            {
                const float bits = std::max (2.0f, 14.0f - d * 6.0f);
                const float q = std::pow (2.0f, bits - 1.0f);
                const float step = 1.0f + d * d * 24.0f;
                holdCount += 1.0f;
                if (holdCount >= step) { holdCount -= step; hold = clampf (x * (1.0f + d) + b * 0.5f, -1.0f, 1.0f); }
                y = std::round (hold * q) / q;
                break;
            }
            case 5: // rectify: folds the bottom half up, an octave up and buzzy
            {
                const float g = dbToGain (d * 18.0f);
                const float u = std::tanh (x * g + b);
                y = std::abs (u) * 1.6f - 0.5f;
                y = y + (u - y) * std::max (0.0f, 1.0f - d * 1.5f);
                break;
            }
            case 6: // asym: the top and bottom clip differently
            {
                const float g = dbToGain (d * 24.0f);
                const float u = x * g + b;
                y = u > 0.0f ? std::tanh (u * 1.4f) : std::tanh (u * 0.45f) * 0.85f;
                break;
            }
            case 7: // fuzz: fat, spitty, broken
            {
                const float g = dbToGain (d * 30.0f);
                const float u = std::tanh (x * g + b);
                y = (u >= 0.0f ? 1.0f : -1.0f) * std::pow (std::abs (u), 0.35f + 0.4f * (1.0f - std::min (1.0f, d)));
                break;
            }
            default: return x;
        }
        // tilt: darker or brighter around 900 Hz
        const float lo = toneLp.process (y, 0);
        const float hi = y - lo;
        y = lo * (1.0f - 0.75f * tone) + hi * (1.0f + 0.9f * tone);
        return dc.process (y, 0);
    }
};

//==============================================================================
/** TALK: three formant bandpasses that sweep across the vowels, and a comb that follows the note. Mono. */
struct Talk
{
    double sr = 44100.0;
    Svf f[3];
    float gain[3] { 1, 0.5f, 0.3f };
    DelayLine comb;
    OnePoleLP damp;
    float combOut = 0.0f;
    int countdown = 0;

    void prepare (double s)
    {
        sr = s;
        comb.prepare ((int) (sr / 15.0) + 8);
        damp.setCutoff (sr, 7000.0);
        reset();
    }
    void reset()
    {
        for (auto& x : f) x.reset();
        comb.reset(); damp.reset(); combOut = 0.0f; countdown = 0;
    }

    /** Formant frequencies (Hz) and levels for vowel v (0..1, A E I O U), shifted by size semitones. */
    static void formants (float v, float sizeSt, float hz[3], float lv[3]) noexcept
    {
        static const float F[5][3] = { { 760, 1150, 2800 }, { 420, 1700, 2600 }, { 290, 2200, 3000 }, { 460, 820, 2800 }, { 330, 700, 2500 } };
        static const float G[5][3] = { { 1.0f, 0.7f, 0.35f }, { 1.0f, 0.55f, 0.35f }, { 1.0f, 0.5f, 0.35f }, { 1.0f, 0.75f, 0.25f }, { 1.0f, 0.6f, 0.2f } };
        const float pos = clampf (v, 0.0f, 1.0f) * 4.0f;
        const int i = std::min (3, (int) pos);
        const float t = pos - (float) i;
        const float scale = std::pow (2.0f, sizeSt / 12.0f);
        for (int k = 0; k < 3; ++k)
        {
            hz[k] = std::exp (lerpf (std::log (F[i][k]), std::log (F[i + 1][k]), t)) * scale;
            lv[k] = lerpf (G[i][k], G[i + 1][k], t);
        }
    }

    inline void updateVowel (float v, float sizeSt, float reso) noexcept
    {
        float hz[3], lv[3];
        formants (v, sizeSt, hz, lv);
        const double q = 2.5 + reso * 14.0;
        for (int k = 0; k < 3; ++k) { f[k].set (sr, hz[k], q * (k == 0 ? 0.8 : 1.0)); gain[k] = lv[k]; }
    }

    /** mode 0 vowel, 1 comb, 2 comb then vowel. combHz is the comb's pitch right now. */
    inline float process (float x, int mode, float vowel, float sizeSt, float reso, float combHz, float fb) noexcept
    {
        float y = x;
        if (mode >= 1)
        {
            const float delay = (float) (sr / clampf (combHz, 15.0f, 8000.0f));
            const float fed = x + fb * combOut;
            comb.write (fed, 0.0f);
            comb.advance();
            combOut = damp.process (comb.read (0, delay), 0);
            y = (x + combOut) * (1.0f - 0.55f * fb);
        }
        if (mode != 1)
        {
            if (--countdown <= 0) { countdown = 16; updateVowel (vowel, sizeSt, reso); }
            float s = 0.0f;
            for (int k = 0; k < 3; ++k) s += f[k].process (y, 0).bp * f[k].k * gain[k];
            y = s * (2.2f + reso * 1.2f);
        }
        return y;
    }
};

//==============================================================================
/** SQUASH: three bands, each pushed down above a threshold and lifted up below another (OTT style). Mono. */
struct Squash
{
    double sr = 44100.0;
    LR4 lp1, hp1, lp2, hp2, apLp, apHp;   // ap*: the low band goes through the second crossover too, so the bands line up
    EnvFollower env[3];
    float gainDb[3] {};
    float lastTime = -1.0f;
    float grDb[3] {};                      // for the screen: how hard each band works (+ lifted, - pushed down)

    void prepare (double s)
    {
        sr = s;
        lp1.set (Biquad::Type::lowpass, sr, 120.0); hp1.set (Biquad::Type::highpass, sr, 120.0);
        lp2.set (Biquad::Type::lowpass, sr, 2500.0); hp2.set (Biquad::Type::highpass, sr, 2500.0);
        apLp.set (Biquad::Type::lowpass, sr, 2500.0); apHp.set (Biquad::Type::highpass, sr, 2500.0);
        lastTime = -1.0f;
        reset();
    }
    void reset()
    {
        lp1.reset(); hp1.reset(); lp2.reset(); hp2.reset(); apLp.reset(); apHp.reset();
        for (auto& e : env) e.reset();
        for (auto& g : gainDb) g = 0.0f;
    }
    void setTime (float t)
    {
        if (std::abs (t - lastTime) < 1.0e-4f) return;
        lastTime = t;
        const float mult[3] = { 2.0f, 1.0f, 0.6f };
        for (int b = 0; b < 3; ++b)
            env[b].setTimes (lerpf (0.8f, 25.0f, t) * mult[b], lerpf (40.0f, 450.0f, t) * mult[b], sr);
    }

    inline float band (int b, float x, float amt, float up, float outGain) noexcept
    {
        // OTT style: every band is pulled toward one level, loud parts down and quiet parts up, so the sound gets
        // denser without getting quieter. A soft clip on each band catches the spikes the gain is too slow for.
        const float lv = gainToDb (env[b].process (std::abs (x)), -100.0f);
        static const float target[3] = { -14.0f, -11.0f, -15.0f }, ceiling[3] = { 0.75f, 0.42f, 0.32f };
        float g = 0.0f;
        if (lv > target[b]) g = (target[b] - lv) * amt * 0.85f;
        else if (lv > -60.0f) g = std::min (24.0f * up, (target[b] - lv) * amt * up * 0.9f);
        gainDb[b] += (g - gainDb[b]) * 0.02f;
        grDb[b] = gainDb[b];
        static const float makeup[3] = { 6.0f, 10.0f, 10.0f };   // the level OTT gives back after it squashes
        const float y = x * dbToGain (gainDb[b] + makeup[b] * amt);
        const float c = lerpf (1.0f, ceiling[b], amt);   // each band's ceiling comes down as SQUASH goes up
        return c * std::tanh (y / c) * outGain;
    }

    inline float process (float x, float amt, float up, const float bandGain[3]) noexcept
    {
        const float low0 = lp1.process (x), rest = hp1.process (x);
        const float low = apLp.process (low0) + apHp.process (low0);
        const float mid = lp2.process (rest), high = hp2.process (rest);
        return band (0, low, amt, up, bandGain[0]) + band (1, mid, amt, up, bandGain[1]) + band (2, high, amt, up, bandGain[2]);
    }
};
} // namespace toxn
