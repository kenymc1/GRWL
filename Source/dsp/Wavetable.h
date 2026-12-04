#pragma once
// TOXN - the LAYER's WAVETABLE: a stack of single-cycle waves, stored band-limited at several sizes so high notes never alias.
#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <vector>

namespace toxn
{
/** One wavetable, ready to play. Built on the message thread, read (never changed) on the audio thread. */
struct Wavetable
{
    static constexpr int frameLen = 2048;   // samples in one wave (the size most wavetable WAVs use)
    static constexpr int numLevels = 12;    // band-limited copies, from 1024 harmonics down to 16
    static constexpr int maxFrames = 64;
    static int harmonicsAt (int level) noexcept
    {
        static const int h[numLevels] = { 1024, 724, 512, 362, 256, 181, 128, 90, 64, 45, 32, 16 };
        return h[level];
    }

    juce::String name;                      // "Grind", or the WAV's file name
    juce::String path;                      // where your own WAV was loaded from
    int numFrames = 0;
    std::vector<float> raw;                 // the waves as loaded or made (numFrames x frameLen), kept for saving and the screen
    std::vector<float> levels;              // [level][frame][frameLen + 1], the last sample repeats the first

    const float* wave (int level, int frame) const noexcept
    {
        return levels.data() + ((size_t) level * (size_t) numFrames + (size_t) frame) * (size_t) (frameLen + 1);
    }

    /** One sample at phase ph (0..1), position pos (0..1 through the waves), for a note stepping dt of a cycle per sample.
        warp bends the phase (0 = off) for a harder, nasal edge. */
    float read (double ph, float pos, double dt, float warp) const noexcept;

    /** The wave at pos as the screen draws it, with warp, n points. */
    void drawWave (float pos, float warp, float* out, int n) const noexcept;
};

/** Builds a playable table from raw waves (numFrames x frameLen, each wave made zero-mean and peak-normalised). */
std::shared_ptr<const Wavetable> makeWavetable (std::vector<float> raw, int numFrames, const juce::String& name, const juce::String& path = {});

/** The factory tables (Grind, Vocal, Fold, Pulse, Metal, Reso Saw), built once and shared. */
const std::vector<std::shared_ptr<const Wavetable>>& factoryWavetables();
constexpr int kNumFactoryTables = 6;
constexpr int kUserTable = 6;           // wt_table's last choice: YOURS

/** Turns a WAV's samples into waves: whole 2048-sample frames when there are at least two of them,
    otherwise one cycle stretched to 2048. At most maxFrames are kept, spread evenly. Returns numFrames, or 0. */
int wavesFromAudio (const float* samples, int numSamples, std::vector<float>& rawOut);
} // namespace toxn
