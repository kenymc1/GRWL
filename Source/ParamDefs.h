#pragma once
// GRWL - every parameter, its range, default and the plain-language tooltip shown when you hover it.
// One table drives the plugin, the screen, presets and ROLL.
#include <array>
#include <string>
#include <vector>
#include <algorithm>

namespace grwl
{
constexpr int kNumStages = 3;     // GRIT stages
constexpr int kMovePoints = 16;   // points on the MOVE shape

enum Module { kCore = 0, kGrit, kTalk, kMove, kSquash, kPrint, kNumModules };

struct ParamDef
{
    enum Kind { Float, Bool, Choice, Int };
    std::string id, name;
    Kind kind = Float;
    float min = 0, max = 1, def = 0, centre = 0;   // centre != 0 gives a skewed knob
    std::string unit;
    std::vector<std::string> choices;
    std::string tip;
};

inline const std::vector<std::string>& gritTypes()
{
    static const std::vector<std::string> t { "Off", "Tube", "Hard Clip", "Wavefolder", "Bitcrush", "Rectify", "Asym", "Fuzz" };
    return t;
}
inline const std::vector<std::string>& moveRates()
{
    static const std::vector<std::string> t { "1 Bar", "1/2", "1/4", "1/8", "1/16", "1/4 T", "1/8 T", "1/16 T", "1/4 D", "1/8 D" };
    return t;
}
/** Length of one MOVE cycle in quarter notes. */
inline double moveRateQuarters (int i)
{
    static const double q[] = { 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 1.5, 0.75 };
    return q[std::clamp (i, 0, 9)];
}
inline std::string stageId (int k, const char* suffix) { return "grit" + std::to_string (k + 1) + "_" + suffix; }
inline std::string pointId (int i) { return "move_p" + std::to_string (i); }

/** The default MOVE shape: a rounded wobble, a fast trill, a hump and a falling saw. */
inline float defaultPoint (int i)
{
    static const float p[kMovePoints] = { 0, 100, 0, 100, 0, 60, 100, 60, 0, 100, 0, 100, 100, 70, 35, 0 };
    return p[i];
}

inline const std::vector<ParamDef>& paramDefs()
{
    static const std::vector<ParamDef> defs = []
    {
        using P = ParamDef;
        std::vector<P> d;
        auto F = [&] (std::string id, std::string name, float mn, float mx, float df, std::string unit, std::string tip, float centre = 0)
        { P p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = df; p.unit = unit; p.tip = tip; p.centre = centre; d.push_back (p); };
        auto B = [&] (std::string id, std::string name, bool df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Bool; p.max = 1; p.def = df ? 1.0f : 0.0f; p.tip = tip; d.push_back (p); };
        auto C = [&] (std::string id, std::string name, std::vector<std::string> ch, int df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Choice; p.max = (float) ch.size() - 1; p.def = (float) df; p.choices = ch; p.tip = tip; d.push_back (p); };
        auto I = [&] (std::string id, std::string name, int mn, int mx, int df, std::string unit, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Int; p.min = (float) mn; p.max = (float) mx; p.def = (float) df; p.unit = unit; p.tip = tip; d.push_back (p); };

        // ---- voice (header)
        C ("voice_mode", "Voice", { "Mono", "Poly" }, 0,
           "MONO: one note at a time. Overlap two notes in your MIDI clip and the 808 glides between them. POLY: up to 8 notes at once.");
        F ("glide", "Glide", 0, 1000, 60, "ms", "How long the 808 takes to slide to the next note when notes overlap (MONO only).", 120);
        I ("bend", "Bend Range", 1, 24, 12, "st", "How far your pitch wheel bends, in semitones.");

        // ---- 808 core
        C ("osc_wave", "Wave", { "Sine", "Triangle", "Square", "Saw", "FM" }, 0,
           "The waveform of the 808. SINE is the classic boom. The others have more top end for the mangling to grab.");
        F ("osc_shape", "Shape", 0, 100, 0, "%",
           "Adds harmonics to the wave: drive on SINE and TRIANGLE, pulse width on SQUARE, a detuned second saw on SAW, FM depth on FM.");
        I ("osc_tune", "Tune", -24, 24, 0, "st", "Tunes the 808 up or down in semitones.");
        F ("osc_fine", "Fine", -100, 100, 0, "ct", "Fine tuning in cents.");
        F ("drop_amt", "Drop", 0, 48, 12, "st", "The pitch drop at the start of each note: how far above the note it starts, in semitones. This is the 808's punch.");
        F ("drop_time", "Drop Time", 5, 1000, 70, "ms", "How long the pitch takes to fall to the note.", 120);
        C ("amp_mode", "Length Mode", { "808 Decay", "Hold Note" }, 0,
           "808 DECAY: each note fades out over DECAY, like a classic 808. HOLD NOTE: the sound holds for as long as the MIDI note does.");
        F ("amp_attack", "Attack", 0, 200, 0, "ms", "Fade-in at the start of each note. 0 is the hardest hit.", 20);
        F ("amp_decay", "Decay", 50, 10000, 1400, "ms", "How long the 808 rings out (808 DECAY mode).", 1200);
        F ("amp_release", "Release", 5, 3000, 120, "ms", "Fade-out after you let go of the note.", 250);
        F ("click", "Click", 0, 100, 25, "%", "A short click on the attack, so the 808 cuts through on small speakers.");
        F ("sub_level", "Sub", 0, 100, 0, "%", "Adds a clean sine underneath, so the low end stays solid however hard you mangle the top.");
        C ("sub_oct", "Sub Octave", { "Same", "-1 Oct" }, 0, "Plays the sub at the note, or an octave below it.");

        // ---- GRIT
        B ("grit_on", "Grit On", false, "GRIT: three distortions in a row. Stack them for screech, or keep one for warm growl.");
        C ("grit_order", "Grit Order", { "1 > 2 > 3", "Parallel" }, 0,
           "1 > 2 > 3: each stage feeds the next, for the heaviest sound. PARALLEL: the three stages are blended side by side.");
        F ("grit_clean", "Clean Low End", 0, 300, 100, "Hz",
           "Keeps everything below this frequency clean, so the sub stays solid while GRIT and TALK tear up the top. All the way down is off.");
        for (int k = 0; k < kNumStages; ++k)
        {
            const std::string n = "Grit " + std::to_string (k + 1);
            const int defType[] = { 3, 0, 1 };
            C (stageId (k, "type"), n + " Type", gritTypes(), defType[k],
               "TUBE warm, HARD CLIP brutal, WAVEFOLDER metallic screech, BITCRUSH lo-fi, RECTIFY an octave up, ASYM buzzy, FUZZ fat and broken.");
            F (stageId (k, "drive"), n + " Drive", 0, 100, k == 0 ? 45.0f : 35.0f, "%", "How hard this stage is pushed.");
            F (stageId (k, "tone"), n + " Tone", -100, 100, 0, "%", "Darker to brighter after this stage.");
            F (stageId (k, "bias"), n + " Bias", -100, 100, 0, "%", "Pushes the wave off centre for buzzier, uneven distortion.");
            F (stageId (k, "mix"), n + " Mix", 0, 100, 100, "%", "Blend of this stage with what goes into it.");
        }

        // ---- TALK
        B ("talk_on", "Talk On", false, "TALK: formant and comb filters that make the bass speak.");
        C ("talk_mode", "Talk Mode", { "Vowel", "Comb", "Vowel + Comb" }, 2,
           "VOWEL shapes the sound like a mouth saying A, E, I, O, U. COMB adds a metallic, ringing tone that follows the note.");
        F ("talk_vowel", "Vowel", 0, 100, 25, "%", "Which vowel the bass says, from A through E, I and O to U. Drag the TALK PAD across.");
        F ("talk_size", "Mouth Size", -12, 12, 0, "st", "Shifts the vowels down for a bigger mouth or up for a smaller one. Drag the TALK PAD up and down.");
        F ("talk_reso", "Talk Reso", 0, 100, 55, "%", "How sharp and vocal the vowels sound.");
        F ("comb_tune", "Comb Tune", -24, 24, 12, "st", "Pitch of the comb ring, in semitones from the note.");
        F ("comb_fb", "Comb Feedback", 0, 95, 70, "%", "How long and metallic the comb rings.");
        F ("talk_mix", "Talk Mix", 0, 100, 100, "%", "Blend of TALK with what goes into it.");

        // ---- MOVE
        B ("move_on", "Move On", false, "MOVE: a wobble you draw, in time with your track.");
        C ("move_rate", "Move Rate", moveRates(), 2, "How long the drawn shape takes to play through once, in time with your track.");
        C ("move_shape", "Move Lines", { "Smooth", "Straight", "Steps" }, 0, "How the points are joined: smooth curves, straight lines, or hard steps.");
        C ("move_retrig", "Move Start", { "Song", "Each Note" }, 0,
           "SONG: the wobble locks to your track's bars. EACH NOTE: it starts over on every new note.");
        for (int i = 0; i < kMovePoints; ++i)
            F (pointId (i), "Move Point " + std::to_string (i + 1), 0, 100, defaultPoint (i), "%", "A point of the MOVE shape. Drag it up and down in the lane.");
        F ("move_to_vowel", "Move > Vowel", -100, 100, 70, "%", "How far MOVE sweeps the TALK vowel. This is the classic talking wobble.");
        F ("move_to_grit", "Move > Grit", -100, 100, 30, "%", "How far MOVE pushes the GRIT drive.");
        F ("move_to_pitch", "Move > Pitch", -24, 24, 0, "st", "How far MOVE bends the pitch, in semitones.");
        F ("move_to_vol", "Move > Volume", 0, 100, 0, "%", "How much MOVE chops the volume, for riddim-style gaps.");
        F ("move_to_comb", "Move > Comb", -24, 24, 0, "st", "How far MOVE sweeps the comb's pitch, for a laser sound.");

        // ---- SQUASH
        B ("squash_on", "Squash On", false, "SQUASH: heavy three-band compression that brings up the grit and the detail.");
        F ("squash_amt", "Squash", 0, 100, 60, "%", "How hard the three bands are squashed.");
        F ("squash_up", "Squash Up", 0, 100, 50, "%", "How much the quiet detail is lifted up, for that in-your-face sound.");
        F ("squash_time", "Squash Time", 0, 100, 40, "%", "Faster to slower squashing. Fast is tighter, slow lets more punch through.");
        F ("squash_low", "Squash Low", -12, 12, 0, "dB", "Level of the low band (below 120 Hz) after squashing.");
        F ("squash_mid", "Squash Mid", -12, 12, 0, "dB", "Level of the mid band after squashing.");
        F ("squash_high", "Squash High", -12, 12, 0, "dB", "Level of the high band (above 2.5 kHz) after squashing.");

        // ---- PRINT
        B ("print_on", "Play Print", false,
           "Plays your printed sound instead of the 808, so the whole chain mangles it again. Press PRINT first.");
        C ("print_len", "Print Length", { "1 Beat", "2 Beats", "1 Bar", "2 Bars" }, 2, "How long a PRINT records, in time with your track.");
        B ("print_loop", "Print Loop", true, "Loops the print while you hold a note, so long notes keep going.");

        // ---- MASTER
        F ("mangle", "Mangle", 0, 100, 50, "%",
           "Pushes every module at once. 50% plays them as you set them, 0% is the clean 808, 100% is twice as hard.");
        F ("mono_below", "Sub Mono", 0, 400, 120, "Hz", "Keeps everything below this frequency in mono, so the low end is solid on any system.", 150);
        F ("width", "Width", 0, 100, 30, "%", "Spreads the grit and talk above SUB MONO across the speakers.");
        C ("clip", "Clip", { "Off", "Soft", "Hard" }, 1, "A last clipper so GRWL never goes over 0 dB. SOFT is smooth, HARD is louder and rougher.");
        F ("out_gain", "Output", -24, 12, 0, "dB", "Level coming out of GRWL.");
        return d;
    }();
    return defs;
}

inline const ParamDef* findDef (const std::string& id)
{
    for (auto& p : paramDefs()) if (p.id == id) return &p;
    return nullptr;
}

inline const char* moduleTitle (int m) { static const char* k[] = { "808", "GRIT", "TALK", "MOVE", "SQUASH", "PRINT" }; return k[m]; }
inline const char* moduleOnId (int m) { static const char* k[] = { "", "grit_on", "talk_on", "move_on", "squash_on", "print_on" }; return k[m]; }

/** The vowel name nearest to a TALK vowel value (0..1). */
inline const char* vowelName (float v) { static const char* k[] = { "A", "E", "I", "O", "U" }; return k[std::clamp ((int) std::lround (v * 4.0f), 0, 4)]; }
} // namespace grwl
