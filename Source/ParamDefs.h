#pragma once
// TOXN - every parameter, its range, default and the plain-language tooltip shown when you hover it.
// One table drives the plugin, the screen, presets and ROLL.
#include <array>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace toxn
{
constexpr int kNumStages = 3;     // GRIT stages
constexpr int kMovePoints = 16;   // points on the MOVE shape

// SAMPLE was added last (so saved sessions keep their module numbers), but sits after LAYER on screen: see displaySlot().
enum Module { kCore = 0, kLayer, kGrit, kFilter, kTalk, kMove, kSquash, kPrint, kSample, kNumModules };
/** Where each module's tile sits in the chain on screen, left to right. */
inline int displaySlot (int m) { static const int s[] = { 0, 1, 3, 4, 5, 6, 7, 8, 2 }; return s[std::clamp (m, 0, (int) kNumModules - 1)]; }
inline int moduleAtSlot (int slot) { static const int m[] = { 0, 1, 8, 2, 3, 4, 5, 6, 7 }; return m[std::clamp (slot, 0, (int) kNumModules - 1)]; }

/** The mod matrix: sources (rows) and what they can push (columns). */
constexpr int kModSources = 5;   // MOVE, ENV, VELOCITY, MOVE 2, WHEEL (0.4: the mod wheel, added last)
constexpr int kSrcWheel = 4;     // the mod wheel's row: it works with MOVE switched off, and MANGLE doesn't scale it
constexpr int kModDests = 8;     // PITCH, SHAPE, FILTER, GROWL, GRIT, VOWEL, COMB, CHOP
enum ModDest { kDestPitch = 0, kDestShape, kDestFilter, kDestGrowl, kDestGrit, kDestVowel, kDestComb, kDestChop };
inline const char* modSourceName (int s) { static const char* k[] = { "MOVE", "ENV", "VELOCITY", "MOVE 2", "WHEEL" }; return k[s]; }
inline const char* modDestName (int d) { static const char* k[] = { "PITCH", "SHAPE / FM", "FILTER", "GROWL", "GRIT", "VOWEL", "COMB", "CHOP" }; return k[d]; }
/** The parameter id for one cell of the matrix, or "" where the cell is empty (only MOVE can CHOP). */
inline std::string modId (int s, int d)
{
    static const char* src[] = { "move", "env", "vel", "move2", "wheel" };
    static const char* dst[] = { "pitch", "shape", "filter", "growl", "grit", "vowel", "comb", "vol" };
    if (d == 7 && s != 0) return {};
    return std::string (src[s]) + "_to_" + dst[d];
}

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
        C ("grit_order", "Grit Order", { "1 > 2 > 3", "Parallel", "Bands" }, 0,
           "1 > 2 > 3: each stage feeds the next, for the heaviest sound. PARALLEL: the three stages are blended side by side. "
           "BANDS: stage 1 grits the lows, stage 2 the mids and stage 3 the highs, each with its own type.");
        F ("grit_xlo", "Grit Low Split", 80, 1000, 250, "Hz", "In BANDS, where the lows (stage 1) end and the mids (stage 2) start.", 300);
        F ("grit_xhi", "Grit High Split", 800, 8000, 2500, "Hz", "In BANDS, where the mids (stage 2) end and the highs (stage 3) start.", 2500);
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

        // ---- FILTER
        B ("filt_on", "Filter On", false, "FILTER: a resonant drive filter after GRIT. Sweep it with the mod matrix for wah and yoi sounds.");
        C ("filt_type", "Filter Type", { "Low-pass", "Band-pass", "High-pass", "Notch" }, 0,
           "LOW-PASS: keeps the lows and darkens the top. BAND-PASS: keeps a band around the cutoff, for a nasal, talking sound. "
           "HIGH-PASS: thins the growl from below for screech (the 808's clean sub is not touched). NOTCH: cuts a hole at the cutoff, for hollow, phasey sweeps.");
        F ("filt_cutoff", "Cutoff", 30, 18000, 1200, "Hz", "Where the filter cuts. Sweep it with MOVE, ENV or VELOCITY in the MOVE matrix.", 1000);
        F ("filt_reso", "Resonance", 0, 100, 35, "%", "How much the filter rings at the cutoff. High settings whistle and scream.");
        F ("filt_drive", "Filter Drive", 0, 100, 20, "%", "Pushes the sound into the filter for a thicker, dirtier sweep.");
        F ("filt_key", "Key Follow", 0, 100, 50, "%", "Moves the cutoff with the note you play, so the filter sounds the same up and down the keys.");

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
        B ("move_on", "Move On", false, "MOVE: a wobble you draw, in time with your track, and the mod matrix that sends MOVE, ENV and VELOCITY around TOXN. Switch it off and all of that rests.");
        C ("move_rate", "Move Rate", moveRates(), 2, "How long the drawn shape takes to play through once, in time with your track.");
        C ("move_shape", "Move Lines", { "Smooth", "Straight", "Steps" }, 0, "How the points are joined: smooth curves, straight lines, or hard steps.");
        C ("move_retrig", "Move Start", { "Song", "Each Note" }, 0,
           "SONG: the wobble locks to your track's bars. EACH NOTE: it starts over on every new note.");
        for (int i = 0; i < kMovePoints; ++i)
            F (pointId (i), "Move Point " + std::to_string (i + 1), 0, 100, defaultPoint (i), "%", "A point of the MOVE shape. Drag it up and down in the lane.");
        C ("move2_rate", "Move 2 Rate", moveRates(), 3, "MOVE 2: a second wobble with its own speed, in time with your track. Route it in the MOVE 2 row of the matrix.");
        C ("move2_wave", "Move 2 Wave", { "Sine", "Triangle", "Saw Down", "Saw Up", "Square", "Random" }, 0,
           "The shape of MOVE 2. RANDOM jumps to a new value every step, for stuttering, glitchy movement.");
        F ("menv_attack", "Env Attack", 0, 2000, 0, "ms", "MOD ENV: how long the envelope takes to rise at the start of each note.", 200);
        F ("menv_decay", "Env Decay", 10, 5000, 400, "ms", "MOD ENV: how long the envelope takes to fall back to zero.", 600);
        // the mod matrix: MOVE, ENV, VELOCITY and MOVE 2 rows (the WHEEL row comes at the end, with the 0.4 additions)
        const char* who[] = { "MOVE", "the MOD ENV", "how hard you hit the key", "MOVE 2", "your mod wheel" };
        const char* shortName[] = { "Move", "Env", "Vel", "Move 2", "Wheel" };
        auto modCell = [&] (int s, int dd)
        {
            static const float dflt[kModDests] = { 0, 0, 0, 0, 30, 70, 0, 0 };
            const std::string id = modId (s, dd);
            if (id.empty()) return;
            const std::string nm = std::string (shortName[s]) + " > ";
            const std::string by = who[s];
            const float df = s == 0 ? dflt[dd] : 0.0f;
            switch (dd)
            {
                case 0: F (id, nm + "Pitch", -24, 24, df, "st", "How far " + by + " bends the pitch, in semitones."); break;
                case 1: F (id, nm + "Shape", -100, 100, df, "%", "How far " + by + " moves the 808's SHAPE and the LAYER (its FM, or its WAVETABLE position)."); break;
                case 2: F (id, nm + "Filter", -60, 60, df, "st", "How far " + by + " sweeps the FILTER cutoff, in semitones (12 is an octave)."); break;
                case 3: F (id, nm + "Growl", -100, 100, df, "%", "How far " + by + " moves the GROWL fader."); break;
                case 4: F (id, nm + "Grit", -100, 100, df, "%", "How far " + by + " pushes the GRIT drive."); break;
                case 5: F (id, nm + "Vowel", -100, 100, df, "%", "How far " + by + " sweeps the TALK vowel. MOVE > VOWEL is the classic talking wobble."); break;
                case 6: F (id, nm + "Comb", -24, 24, df, "st", "How far " + by + " sweeps the comb's pitch, for a laser sound."); break;
                default: F (id, nm + "Volume", 0, 100, df, "%", "How much MOVE chops the volume, for riddim-style gaps."); break;
            }
        };
        for (int s = 0; s < kSrcWheel; ++s)
            for (int dd = 0; dd < kModDests; ++dd) modCell (s, dd);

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
        F ("growl", "Growl", 0, 100, 0, "%",
           "One fader for the whole growl: it opens a mouth from U through O to A, pushes the LAYER's FM harder and drives it all thicker. "
           "Ride it, or move it with the mod matrix.");
        // ---- TEAROUT LAYER: an FM growl on top of the 808 that only feeds the mangler (the 808 stays the clean low end)
        B ("mid_on", "Layer On", false, "LAYER: an FM or wavetable growl that plays with the 808. Only the mangler hears it, so the 808 stays your clean sub.");
        F ("mid_level", "Layer Level", 0, 100, 80, "%", "How loud the LAYER goes into the mangler. The 808's sub is not touched.");
        C ("mid_ratio", "Layer Ratio", { "1:1", "2:1", "3:2", "1:2" }, 0, "The FM ratio of the LAYER. 1:1 is a classic growl, 2:1 hollow, 3:2 metallic, 1:2 dark and huge.");
        F ("mid_fm", "Layer FM", 0, 100, 40, "%", "How hard the LAYER growls. MOVE (through SHAPE in the matrix) and GROWL push it further.");
        F ("mid_fb", "Layer Feedback", 0, 100, 30, "%", "Feeds the FM back on itself, from smooth to buzzing saw to noisy tear.");
        I ("uni_voices", "Unison", 1, 7, 1, "", "LAYER: how many detuned copies of the 808's wave and the FM layer play at once. 1 is off. The copies sit above the low end, so the sub stays clean.");
        F ("uni_detune", "Detune", 0, 100, 25, "%", "How far apart the unison copies are tuned. Low is a thick chorus, high is a wide, sour tear.");
        F ("uni_spread", "Spread", 0, 100, 50, "%", "How far the unison copies spread across the speakers. Everything below SUB MONO stays in the middle.");
        F ("noise_level", "Noise", 0, 100, 0, "%", "LAYER: noise that plays with each note and goes into the mangler, for hiss, grit and air.");
        F ("noise_color", "Noise Color", 0, 100, 50, "%", "Dark rumble to bright hiss.");
        F ("post_drive", "Talk Drive", 0, 100, 0, "%", "With TALK on, drives the sound again after the mouths, so the vowels come out thick instead of thin.");
        F ("mangle", "Mangle", 0, 100, 50, "%",
           "Pushes every module at once. 50% plays them as you set them, 0% is the clean 808, 100% is twice as hard.");
        F ("mono_below", "Sub Mono", 0, 400, 120, "Hz", "Keeps everything below this frequency in mono, so the low end is solid on any system.", 150);
        F ("width", "Width", 0, 100, 30, "%", "Spreads the grit and talk above SUB MONO across the speakers.");
        C ("clip", "Clip", { "Off", "Soft", "Hard" }, 1, "A last clipper so TOXN never goes over 0 dB. SOFT is smooth, HARD is louder and rougher.");
        F ("out_gain", "Output", -24, 12, 0, "dB", "Level coming out of TOXN.");

        // ---- SAMPLE: your own sound, played with each note. Added in 0.3.0 and off by default, so older sets sound the same.
        B ("smp_on", "Sample On", false, "SAMPLE: load your own sound and TOXN plays it with each note, as a layer beside the 808.");
        F ("smp_level", "Sample Level", -36, 6, -6, "dB", "How loud your sample plays.");
        C ("smp_route", "Sample Route", { "Clean", "Mangle" }, 0,
           "CLEAN: your sample plays beside the 808, untouched by the chain. MANGLE: it goes through GRIT, FILTER, TALK and the rest with the 808 "
           "(its lows below CLEAN LOW END stay clean).");
        C ("smp_keys", "Sample Keys", { "Follow", "Fixed" }, 0,
           "FOLLOW: the sample plays at the note you play, tuned from ROOT. FIXED: it always plays at its own pitch, like a drum hit.");
        I ("smp_root", "Sample Root", 24, 84, 36, "note", "The note your sample sounds at its own pitch. C1 (Ableton's naming) is where TOXN's 808 sits.");
        F ("smp_tune", "Sample Tune", -24, 24, 0, "st", "Tunes your sample up or down, in semitones.");
        C ("smp_mode", "Sample Length", { "One-Shot", "Hold" }, 0,
           "ONE-SHOT: the sample plays to its end on every hit. HOLD: it stops when you let go of the note (with the 808's RELEASE).");
        F ("smp_start", "Sample Start", 0, 90, 0, "%", "Where in the file the sample starts, to skip a silent or soft beginning.");
        F ("smp_lowcut", "Sample Low Cut", 0, 400, 0, "Hz", "Cuts your sample's lows below this, so it doesn't fight the 808's sub. All the way down is off.", 120);

        // ---- 0.4: added at the end and off by default, so older sets and presets sound the same
        F ("body", "Body", 0, 100, 0, "%",
           "Fills the low mids (about 100 to 300 Hz) with warm harmonics from the 808 itself and keeps them through FILTER, TALK and GROWL, "
           "so a growl sounds full instead of hollow. The sub stays clean.");
        // MOD WHEEL: a row of the matrix that works whether MOVE is on or off, at the depths you set (MANGLE doesn't scale it)
        for (int dd = 0; dd < kModDests; ++dd) modCell (kSrcWheel, dd);
        F ("wheel_to_env", "Wheel > Env", -100, 100, 0, "%",
           "How far your mod wheel turns the whole ENV row of the matrix up or down. At +100% the wheel all the way up plays the ENV row "
           "twice as hard; at -100% it fades the ENV row out.");
        // GLIDE: when it happens and how it moves
        C ("glide_mode", "Glide Mode", { "Overlap", "Always" }, 0,
           "OVERLAP: the 808 only slides when notes overlap (MONO). ALWAYS: every new note slides from the last one, even with a gap "
           "between them, and in POLY too.");
        C ("glide_curve", "Glide Curve", { "Smooth", "Linear", "Swoop" }, 0,
           "How the slide moves. SMOOTH rushes away and eases into the note. LINEAR moves at an even speed. "
           "SWOOP hangs on the old note, then dives into the new one, for big dubstep slides.");
        // LAYER: FM, or a WAVETABLE
        C ("mid_type", "Layer Type", { "FM", "Wavetable" }, 0,
           "FM: the classic two-operator growl. WAVETABLE: plays through a table of waves, from smooth to snarling. "
           "MOVE, ENV, the WHEEL and GROWL sweep its POSITION.");
        C ("wt_table", "Wavetable", { "Grind", "Vocal", "Fold", "Pulse", "Metal", "Reso Saw", "Yours" }, 0,
           "Which table the LAYER plays. GRIND sweeps from a sine to a ripping sync. VOCAL says A E I O U. FOLD folds a sine over on itself. "
           "PULSE narrows a square to a buzz. METAL rings. RESO SAW sweeps a resonant peak up a saw. YOURS plays a WAV you load.");
        F ("wt_pos", "Position", 0, 100, 0, "%", "Where in the wavetable the LAYER plays, from its first wave to its last.");
        F ("wt_warp", "Warp", 0, 100, 0, "%", "Bends each wave of the table out of shape, for a harder, nasal edge. GROWL pushes it further.");
        // MACROS: four knobs, each moving any knobs you assign to it (right-click a knob)
        for (int k = 1; k <= 4; ++k)
            F ("macro" + std::to_string (k), "Macro " + std::to_string (k), 0, 100, 0, "%",
               "MACRO " + std::to_string (k) + ": turns every knob you assigned to it at once. Right-click any knob and pick Assign to Macro.");

        // The eight that matter most come first, so a controller that maps the first eight parameters by itself
        // (like the Komplete Kontrol S49 in Ableton Live) puts them on its eight knobs. The order is only for hosts:
        // sessions, presets and snapshots find every parameter by its name, so moving them breaks nothing.
        static const char* const firstEight[] = { "growl", "mangle", "talk_vowel", "filt_cutoff", "mid_fm", "grit1_drive", "squash_amt", "drop_amt" };
        auto rank = [] (const P& p)
        {
            for (int i = 0; i < 8; ++i) if (p.id == firstEight[i]) return i;
            return 8;
        };
        std::stable_sort (d.begin(), d.end(), [&] (const P& a, const P& b) { return rank (a) < rank (b); });
        return d;
    }();
    return defs;
}

inline int paramIndex (const std::string& id)
{
    const auto& d = paramDefs();
    for (size_t i = 0; i < d.size(); ++i) if (d[i].id == id) return (int) i;
    return -1;
}

/** paramIndex without the search: a lookup table built the first time it's used (call it once off the audio thread). */
inline int paramIndexFast (const std::string& id)
{
    static const std::unordered_map<std::string, int> m = []
    {
        std::unordered_map<std::string, int> r;
        const auto& d = paramDefs();
        for (size_t i = 0; i < d.size(); ++i) r[d[i].id] = (int) i;
        return r;
    }();
    const auto it = m.find (id);
    return it == m.end() ? -1 : it->second;
}

constexpr int kNumMacros = 4, kMacroSlots = 8;
inline bool isMacroId (const std::string& id) { return id.rfind ("macro", 0) == 0; }

inline const ParamDef* findDef (const std::string& id)
{
    for (auto& p : paramDefs()) if (p.id == id) return &p;
    return nullptr;
}

inline const char* moduleTitle (int m) { static const char* k[] = { "808", "LAYER", "GRIT", "FILTER", "TALK", "MOVE", "SQUASH", "PRINT", "SAMPLE" }; return k[m]; }
inline const char* moduleOnId (int m) { static const char* k[] = { "", "mid_on", "grit_on", "filt_on", "talk_on", "move_on", "squash_on", "print_on", "smp_on" }; return k[m]; }

/** A MIDI note as Ableton names it: 36 is C1. */
inline std::string noteName (int n)
{
    static const char* k[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return std::string (k[((n % 12) + 12) % 12]) + std::to_string (n / 12 - 2);
}

/** The vowel name nearest to a TALK vowel value (0..1). */
inline const char* vowelName (float v) { static const char* k[] = { "A", "E", "I", "O", "U" }; return k[std::clamp ((int) std::lround (v * 4.0f), 0, 4)]; }
} // namespace toxn
