#pragma once
// TOXN - every setting the engine needs for one block, in plain values (read from the parameters once per block).
#include <array>
#include "../ParamDefs.h"

namespace toxn
{
struct EngineParams
{
    // voice
    bool poly = false;
    float glideMs = 60.0f;
    bool glideAlways = false;     // 0.4: every new note slides from the last one, not only overlapping ones
    int glideCurve = 0;           // 0.4: 0 smooth (as before), 1 linear, 2 swoop
    int bendRange = 12;

    // 808 core
    int wave = 0;                 // sine, triangle, square, saw, fm
    float shape = 0.0f;           // 0..1
    float tuneSt = 0.0f;          // tune + fine, in semitones
    float dropSt = 12.0f, dropMs = 70.0f;
    bool holdNote = false;
    float attackMs = 0.0f, decayMs = 1400.0f, releaseMs = 120.0f;
    float click = 0.25f, sub = 0.0f;
    bool subDown = false;
    /** BODY (0.4): warm 2nd, 3rd and 4th harmonics locked to the 808's own phase. They feed the mangler (so the grit gets
        even harmonics to chew on) and, when the chain is on, also play clean after SQUASH, so 100-300 Hz is always full.
        The low mids after GRIT are also kept through FILTER, TALK and GROWL. 0 = off, as before 0.4. */
    float body = 0.0f;

    // GRIT
    bool gritOn = false;
    int gritMode = 0;             // 0 serial (1 > 2 > 3), 1 parallel, 2 bands (lows, mids, highs)
    float cleanHz = 100.0f;
    float gritXlo = 250.0f, gritXhi = 2500.0f;   // BANDS crossovers
    std::array<int, kNumStages> gritType { 3, 0, 1 };
    std::array<float, kNumStages> gritDrive { 0.45f, 0.35f, 0.35f }, gritTone {}, gritBias {}, gritMix { 1, 1, 1 };

    // FILTER
    bool filtOn = false;
    int filtType = 0;             // low-pass, band-pass, high-pass, notch
    float filtHz = 1200.0f, filtReso = 0.35f, filtDrive = 0.2f, filtKey = 0.5f;

    // TALK
    bool talkOn = false;
    int talkMode = 2;             // vowel, comb, vowel + comb
    float vowel = 0.25f, sizeSt = 0.0f, reso = 0.55f, combSt = 12.0f, combFb = 0.7f, talkMix = 1.0f;

    // MOVE
    bool moveOn = false;
    int moveRate = 2, moveShape = 0;
    bool moveEachNote = false;
    std::array<float, kMovePoints> points {};
    int move2Rate = 3, move2Wave = 0;   // MOVE 2: a second synced wobble (sine, triangle, saw down, saw up, square, random)
    float envAttackMs = 0.0f, envDecayMs = 400.0f;
    /** The mod matrix, [source][destination] (see modSourceName / modDestName). Units: PITCH, FILTER and COMB in semitones,
        the rest as fractions (1 = 100 %). CHOP only exists for MOVE. */
    std::array<std::array<float, kModDests>, kModSources> mod = []
    {
        std::array<std::array<float, kModDests>, kModSources> m {};
        m[0][kDestGrit] = 0.3f; m[0][kDestVowel] = 0.7f;
        return m;
    }();
    float& moveTo (int d) { return mod[0][(size_t) d]; }
    float wheelEnv = 0.0f;        // 0.4: how far the mod wheel turns the ENV row up (+) or down (-), -1..1

    // SQUASH
    bool squashOn = false;
    float squashAmt = 0.6f, squashUp = 0.5f, squashTime = 0.4f;
    std::array<float, 3> bandDb {};

    // PRINT
    bool printOn = false;
    int printLen = 2;
    bool printLoop = true;

    // MASTER
    float growl = 0.0f;           // the GROWL fader, 0..1
    bool midOn = false;
    float midLevel = 0.8f, midFm = 0.4f, midFb = 0.3f, postDrive = 0.0f;   // TEAROUT LAYER
    int midRatio = 0;
    int midType = 0;              // 0.4: 0 FM, 1 WAVETABLE
    int wtTable = 0;              // the factory tables, then kUserTable for your own
    float wtPos = 0.0f, wtWarp = 0.0f;
    int uniVoices = 1;            // UNISON: 1 = off
    float uniDetune = 0.25f, uniSpread = 0.5f;
    float noiseLevel = 0.0f, noiseColor = 0.5f;   // NOISE into the mangler
    float mangle = 0.5f, monoBelow = 120.0f, width = 0.3f, outDb = 0.0f;
    int clip = 1;

    // SAMPLE: your own sound, played with each note
    bool smpOn = false;
    float smpLevelDb = -6.0f;
    int smpRoute = 0;             // 0 clean (beside the chain), 1 into the mangler with the 808
    bool smpFollow = true;        // follow the keys from smpRoot, or always play at its own pitch
    int smpRoot = 36;
    float smpTune = 0.0f;         // semitones
    bool smpHold = false;         // one-shot, or stop when the note is let go
    float smpStart = 0.0f;        // 0..0.9 of the file
    float smpLowCut = 0.0f;       // Hz, 0 = off
};

/** Where the host's song is, for one block. */
struct Transport
{
    bool hasHost = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
    int numerator = 4, denominator = 4;
};

/** PRINT length in quarter notes. */
inline double printQuarters (int index) { static const double q[] = { 1.0, 2.0, 4.0, 8.0 }; return q[std::clamp (index, 0, 3)]; }

/** The MOVE shape at phase x (0..1), the same curve the lane draws. */
inline float moveCurve (const std::array<float, kMovePoints>& pts, int lines, double x) noexcept
{
    x = x - std::floor (x);
    const double pos = x * kMovePoints;
    const int i = std::min (kMovePoints - 1, (int) pos);
    const float f = (float) (pos - i);
    auto at = [&] (int k) { return pts[(size_t) ((k % kMovePoints + kMovePoints) % kMovePoints)]; };
    if (lines == 2) return at (i);
    if (lines == 1) return at (i) + (at (i + 1) - at (i)) * f;
    // smooth: cosine ease between neighbours, never overshoots
    const float e = 0.5f - 0.5f * std::cos (f * 3.14159265f);
    return at (i) + (at (i + 1) - at (i)) * e;
}
} // namespace toxn
