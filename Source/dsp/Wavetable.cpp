#include "Wavetable.h"
#include <juce_dsp/juce_dsp.h>
#include <cmath>

namespace toxn
{
namespace
{
constexpr double twoPi = 6.283185307179586;
constexpr int N = Wavetable::frameLen;

/** Bends the phase: the first half of the wave squeezed into less of the cycle. Returns how much faster it runs at most. */
inline double warpPhase (double ph, float warp, double& squeeze) noexcept
{
    squeeze = 1.0;
    if (warp <= 0.001f) return ph;
    const double k = 0.5 - 0.47 * (double) warp;
    squeeze = 0.5 / k;
    return ph < k ? ph * 0.5 / k : 0.5 + (ph - k) * 0.5 / (1.0 - k);
}

void normaliseWave (float* w)
{
    double mean = 0.0;
    for (int i = 0; i < N; ++i) mean += w[i];
    mean /= N;
    float peak = 0.0f;
    for (int i = 0; i < N; ++i) { w[i] -= (float) mean; peak = std::max (peak, std::abs (w[i])); }
    if (peak > 1.0e-6f) for (int i = 0; i < N; ++i) w[i] /= peak;
}

/** A wave from the amplitudes of its harmonics (sine phase), amps[h] for h = 1..amps.size() - 1. */
void waveFromHarmonics (const std::vector<float>& amps, float* out)
{
    juce::dsp::FFT fft (11);
    std::vector<std::complex<float>> spec ((size_t) N), time ((size_t) N);
    for (size_t h = 1; h < amps.size() && h < (size_t) N / 2; ++h)
    {
        spec[h] = std::complex<float> (0.0f, -amps[h]);
        spec[(size_t) N - h] = std::complex<float> (0.0f, amps[h]);
    }
    fft.perform (spec.data(), time.data(), true);
    for (int i = 0; i < N; ++i) out[i] = time[(size_t) i].real();
}

std::vector<float> makeFactory (int table, int frames)
{
    std::vector<float> raw ((size_t) (frames * N));
    for (int f = 0; f < frames; ++f)
    {
        const double t = frames > 1 ? (double) f / (frames - 1) : 0.0;
        float* w = raw.data() + (size_t) f * N;
        switch (table)
        {
            case 0:   // GRIND: a sine that turns into a ripping hard-sync sweep
            {
                const double r = 1.0 + 7.0 * std::pow (t, 1.3);
                for (int i = 0; i < N; ++i)
                {
                    const double ph = (double) i / N;
                    w[i] = (float) (std::sin (twoPi * ph * r) * (1.0 - 0.25 * t) + 0.25 * t * std::sin (twoPi * ph));
                }
                break;
            }
            case 1:   // VOCAL: two formants walking A > E > I > O > U, on a voice-like stack of harmonics
            {
                static const double f1[] = { 730, 530, 270, 570, 300 }, f2[] = { 1090, 1840, 2290, 840, 870 };
                const double v = t * 4.0;
                const int a = std::min (3, (int) v);
                const double fr = v - a;
                const double F1 = (f1[a] + (f1[a + 1] - f1[a]) * fr) / 55.0, F2 = (f2[a] + (f2[a + 1] - f2[a]) * fr) / 55.0;
                std::vector<float> amps (400);
                for (size_t h = 1; h < amps.size(); ++h)
                {
                    const double hh = (double) h;
                    const double g = std::exp (-0.5 * std::pow ((hh - F1) / 1.6, 2.0)) + 0.7 * std::exp (-0.5 * std::pow ((hh - F2) / 2.4, 2.0));
                    amps[h] = (float) ((0.12 + 1.6 * g) / std::pow (hh, 0.6));
                }
                amps[1] += 0.6f;
                waveFromHarmonics (amps, w);
                break;
            }
            case 2:   // FOLD: a sine folded over on itself, harder and harder, leaning off centre for even harmonics
            {
                const double g = 1.0 + 9.0 * t, b = 0.6 * t;
                for (int i = 0; i < N; ++i) w[i] = (float) std::sin (g * std::sin (twoPi * i / N) + b);
                break;
            }
            case 3:   // PULSE: a square that narrows to a thin, buzzing pulse
            {
                const double pw = 0.5 - 0.46 * t;
                for (int i = 0; i < N; ++i)
                {
                    const double ph = (double) i / N;
                    w[i] = (float) ((ph < pw ? 1.0 : -1.0) * (1.0 - 0.3 * t) + 0.3 * t * (2.0 * ph - 1.0));
                }
                break;
            }
            case 4:   // METAL: the wave rung against a rising harmonic, for clangy, robotic tones
            {
                const double k = 1.0 + 14.0 * t;
                const int k0 = (int) k;
                const double fr = k - k0;
                for (int i = 0; i < N; ++i)
                {
                    const double x = twoPi * i / N;
                    w[i] = (float) (std::sin (x) * ((1.0 - fr) * std::sin (k0 * x) + fr * std::sin ((k0 + 1) * x)) + 0.3 * std::sin (x));
                }
                break;
            }
            default:  // RESO SAW: a resonant peak sweeping up a saw
            {
                const double c = 2.0 * std::pow (2.0, t * 5.0);
                std::vector<float> amps (600);
                for (size_t h = 1; h < amps.size(); ++h)
                {
                    const double hh = (double) h, wdt = 1.0 + 0.08 * c;
                    amps[h] = (float) ((1.0 + 10.0 * std::exp (-std::pow ((hh - c) / wdt, 2.0))) / hh);
                }
                waveFromHarmonics (amps, w);
                break;
            }
        }
    }
    return raw;
}
} // namespace

//==============================================================================
float Wavetable::read (double ph, float pos, double dt, float warp) const noexcept
{
    if (numFrames <= 0) return 0.0f;
    double squeeze;
    const double p = warpPhase (ph, warp, squeeze);
    const double allowed = 0.5 / std::max (1.0e-7, dt * squeeze);
    int level = 0;
    while (level < numLevels - 1 && (double) harmonicsAt (level) > allowed) ++level;
    const float fpos = juce::jlimit (0.0f, 1.0f, pos) * (float) (numFrames - 1);
    const int f0 = (int) fpos, f1 = std::min (f0 + 1, numFrames - 1);
    const float ff = fpos - (float) f0;
    const double x = (p - std::floor (p)) * frameLen;
    const int i = std::min (frameLen - 1, (int) x);
    const float fr = (float) (x - i);
    const float* a = wave (level, f0);
    const float ya = a[i] + (a[i + 1] - a[i]) * fr;
    if (ff <= 0.0f || f1 == f0) return ya;
    const float* b = wave (level, f1);
    const float yb = b[i] + (b[i + 1] - b[i]) * fr;
    return ya + (yb - ya) * ff;
}

void Wavetable::drawWave (float pos, float warp, float* out, int n) const noexcept
{
    for (int k = 0; k < n; ++k)
        out[k] = read ((double) k / (double) std::max (1, n - 1) * 0.99999, pos, 1.0 / 4096.0, warp);
}

std::shared_ptr<const Wavetable> makeWavetable (std::vector<float> raw, int numFrames, const juce::String& name, const juce::String& path)
{
    numFrames = juce::jlimit (0, Wavetable::maxFrames, numFrames);
    if (numFrames == 0 || (int) raw.size() < numFrames * N) return nullptr;
    auto t = std::make_shared<Wavetable>();
    t->name = name;
    t->path = path;
    t->numFrames = numFrames;
    raw.resize ((size_t) (numFrames * N));
    for (int f = 0; f < numFrames; ++f) normaliseWave (raw.data() + (size_t) f * N);
    t->raw = std::move (raw);
    t->levels.assign ((size_t) Wavetable::numLevels * (size_t) numFrames * (size_t) (N + 1), 0.0f);

    juce::dsp::FFT fft (11);
    std::vector<std::complex<float>> in ((size_t) N), spec ((size_t) N), cut ((size_t) N), back ((size_t) N);
    for (int f = 0; f < numFrames; ++f)
    {
        const float* w = t->raw.data() + (size_t) f * N;
        for (int i = 0; i < N; ++i) in[(size_t) i] = { w[i], 0.0f };
        fft.perform (in.data(), spec.data(), false);
        float scale = 1.0f;
        for (int L = 0; L < Wavetable::numLevels; ++L)
        {
            const int h = Wavetable::harmonicsAt (L);
            std::fill (cut.begin(), cut.end(), std::complex<float> {});
            for (int k = 1; k <= h && k < N / 2; ++k) { cut[(size_t) k] = spec[(size_t) k]; cut[(size_t) (N - k)] = spec[(size_t) (N - k)]; }
            fft.perform (cut.data(), back.data(), true);
            if (L == 0)   // whatever the FFT's own scaling, the fullest copy comes out at the wave's own level
            {
                float peak = 0.0f;
                for (auto& c : back) peak = std::max (peak, std::abs (c.real()));
                scale = peak > 1.0e-9f ? 1.0f / peak : 0.0f;
            }
            float* dst = const_cast<float*> (t->wave (L, f));
            for (int i = 0; i < N; ++i) dst[i] = back[(size_t) i].real() * scale;
            dst[N] = dst[0];
        }
    }
    return t;
}

const std::vector<std::shared_ptr<const Wavetable>>& factoryWavetables()
{
    static const std::vector<std::shared_ptr<const Wavetable>> tables = []
    {
        static const char* names[kNumFactoryTables] = { "Grind", "Vocal", "Fold", "Pulse", "Metal", "Reso Saw" };
        std::vector<std::shared_ptr<const Wavetable>> v;
        for (int k = 0; k < kNumFactoryTables; ++k) v.push_back (makeWavetable (makeFactory (k, 32), 32, names[k]));
        return v;
    }();
    return tables;
}

int wavesFromAudio (const float* s, int n, std::vector<float>& raw)
{
    raw.clear();
    if (s == nullptr || n < 16) return 0;
    if (n >= 2 * N)
    {
        const int have = n / N;
        const int keep = std::min (have, Wavetable::maxFrames);
        raw.resize ((size_t) keep * N);
        for (int f = 0; f < keep; ++f)
        {
            const int src = keep > 1 ? (int) std::lround ((double) f * (have - 1) / (keep - 1)) : 0;
            std::copy (s + (size_t) src * N, s + (size_t) (src + 1) * N, raw.begin() + (ptrdiff_t) f * N);
        }
        return keep;
    }
    raw.resize ((size_t) N);   // one cycle, stretched (or squeezed) to 2048 samples
    for (int i = 0; i < N; ++i)
    {
        const double x = (double) i * n / N;
        const int a = (int) x;
        const float fr = (float) (x - a);
        raw[(size_t) i] = s[a % n] + (s[(a + 1) % n] - s[a % n]) * fr;
    }
    return 1;
}
} // namespace toxn
