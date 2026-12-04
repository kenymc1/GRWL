#pragma once
// TOXN - factory presets. Each one lists only what differs from the defaults.
#include "ParamDefs.h"

namespace toxn
{
/** One knob on a macro: which macro (1 to 4), the knob, and how far the macro at 100% moves it (-1..1). */
struct MacroAssign { int macro; std::string id; float depth; };

struct FactoryPreset
{
    const char* name;
    const char* category;   // 808 or TEAROUT
    const char* tag;        // short line next to the name
    std::vector<std::pair<std::string, float>> values;
    std::vector<MacroAssign> macros {};   // empty: the standard macros
};

using PresetValues = std::vector<std::pair<std::string, float>>;

/** Adds a MOVE shape to a preset. */
inline PresetValues withPoints (PresetValues v, std::initializer_list<float> pts)
{
    int i = 0;
    for (float x : pts) if (i < kMovePoints) v.emplace_back (pointId (i++), x);
    return v;
}

inline const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> list = []
    {
        std::vector<FactoryPreset> v;
        v.push_back ({ "Init", "808", "CLEAN SINE", {} });

        // ---------------------------------------------------------------- the 808 bank
        v.push_back ({ "Classic Boom", "808", "CLASSIC 808", {
            { "amp_decay", 2200 }, { "drop_amt", 12 }, { "drop_time", 60 }, { "click", 20 } } });
        v.push_back ({ "Short Punchy", "808", "TIGHT + PUNCHY", { { "body", 25 },
            { "amp_decay", 380 }, { "amp_release", 60 }, { "drop_amt", 24 }, { "drop_time", 35 }, { "click", 45 }, { "osc_shape", 25 } } });
        v.push_back ({ "Long Glide", "808", "SLIDE BETWEEN NOTES", { { "body", 30 },
            { "amp_mode", 1 }, { "amp_release", 260 }, { "glide", 160 }, { "drop_amt", 7 }, { "drop_time", 80 }, { "osc_shape", 12 },
            { "click", 15 } } });
        v.push_back ({ "Distorted Trap", "808", "DIRTY 808", { { "body", 40 },
            { "amp_decay", 1800 }, { "osc_shape", 55 }, { "click", 30 },
            { "grit_on", 1 }, { "grit_clean", 70 },
            { "grit1_type", 1 }, { "grit1_drive", 55 }, { "grit2_type", 2 }, { "grit2_drive", 30 }, { "grit3_type", 0 },
            { "squash_on", 1 }, { "squash_amt", 30 }, { "squash_up", 20 } } });
        v.push_back ({ "Knock", "808", "HARD KNOCK", { { "body", 30 },
            { "amp_decay", 650 }, { "drop_amt", 18 }, { "drop_time", 40 }, { "click", 60 }, { "osc_shape", 35 },
            { "grit_on", 1 }, { "grit_clean", 0 }, { "grit1_type", 1 }, { "grit1_drive", 40 }, { "grit2_type", 0 }, { "grit3_type", 0 },
            { "clip", 2 } } });
        v.push_back ({ "Deep Sub", "808", "PURE SUB", {
            { "amp_decay", 3200 }, { "drop_amt", 4 }, { "drop_time", 90 }, { "click", 0 }, { "mono_below", 300 } } });
        v.push_back ({ "FM Growl 808", "808", "FM BITE", {
            { "osc_wave", 4 }, { "osc_shape", 40 }, { "amp_decay", 1600 }, { "click", 25 },
            { "grit_on", 1 }, { "grit1_type", 1 }, { "grit1_drive", 30 }, { "grit2_type", 0 }, { "grit3_type", 0 } } });
        v.push_back ({ "Square Bounce", "808", "BOUNCY + BRIGHT", {
            { "osc_wave", 2 }, { "osc_shape", 30 }, { "amp_decay", 900 }, { "sub_level", 70 }, { "drop_amt", 10 }, { "drop_time", 50 },
            { "click", 30 } } });

        // ---------------------------------------------------------------- the tearout bank
        v.push_back ({ "Gutter Talk", "TEAROUT", "TALKING GROWL", withPoints ({ { "body", 45 },
            { "mid_on", 1 }, { "mid_level", 70 }, { "mid_ratio", 0 }, { "mid_fm", 25 }, { "mid_fb", 10 }, { "move_to_growl", 50 }, { "post_drive", 30 },
            { "osc_wave", 3 }, { "osc_shape", 40 }, { "amp_mode", 1 }, { "drop_amt", 5 }, { "sub_level", 60 },
            { "grit_on", 1 }, { "grit_clean", 110 },
            { "grit1_type", 3 }, { "grit1_drive", 55 }, { "grit2_type", 7 }, { "grit2_drive", 40 }, { "grit3_type", 1 }, { "grit3_drive", 30 },
            { "talk_on", 1 }, { "talk_mode", 2 }, { "talk_vowel", 30 }, { "talk_reso", 70 }, { "comb_tune", 12 }, { "comb_fb", 60 },
            { "move_on", 1 }, { "move_rate", 2 }, { "move_to_vowel", 80 }, { "move_to_grit", 30 },
            { "squash_on", 1 }, { "squash_amt", 70 }, { "squash_up", 60 }, { "mangle", 40 }, { "width", 40 } },
            { 0, 100, 0, 100, 0, 60, 100, 60, 0, 100, 0, 100, 100, 70, 35, 0 }) });
        v.push_back ({ "Screech Pit", "TEAROUT", "METAL SCREECH", withPoints ({ { "body", 40 },
            { "mid_on", 1 }, { "mid_level", 70 }, { "mid_ratio", 1 }, { "mid_fm", 45 }, { "mid_fb", 20 }, { "post_drive", 20 },
            { "osc_wave", 2 }, { "osc_shape", 30 }, { "amp_mode", 1 }, { "drop_amt", 3 }, { "sub_level", 50 },
            { "grit_on", 1 }, { "grit_clean", 120 },
            { "grit1_type", 3 }, { "grit1_drive", 75 }, { "grit2_type", 2 }, { "grit2_drive", 50 }, { "grit3_type", 0 },
            { "talk_on", 1 }, { "talk_mode", 1 }, { "comb_tune", 12 }, { "comb_fb", 85 },
            { "move_on", 1 }, { "move_rate", 3 }, { "move_to_vowel", 0 }, { "move_to_grit", 40 }, { "move_to_comb", 12 },
            { "squash_on", 1 }, { "squash_amt", 80 }, { "squash_up", 60 }, { "squash_high", -3 }, { "mangle", 40 } },
            { 0, 30, 60, 100, 60, 30, 0, 30, 100, 0, 100, 0, 60, 30, 0, 0 }) });
        v.push_back ({ "Wobble Mouth", "TEAROUT", "CLASSIC WOBBLE", withPoints ({ { "body", 45 },
            { "mid_on", 1 }, { "mid_level", 85 }, { "mid_fm", 25 }, { "mid_fb", 30 }, { "move_to_growl", 75 }, { "post_drive", 40 }, { "squash_up", 70 }, { "mangle", 45 },
            { "osc_wave", 3 }, { "osc_shape", 25 }, { "amp_mode", 1 }, { "drop_amt", 0 }, { "sub_level", 70 },
            { "grit_on", 1 }, { "grit1_type", 1 }, { "grit1_drive", 40 }, { "grit2_type", 0 }, { "grit3_type", 0 },
            { "talk_on", 1 }, { "talk_mode", 0 }, { "talk_vowel", 0 }, { "talk_reso", 65 },
            { "move_on", 1 }, { "move_rate", 2 }, { "move_to_vowel", 40 }, { "move_to_grit", 20 },
            { "squash_on", 1 }, { "squash_amt", 75 } },
            { 0, 40, 100, 40, 0, 40, 100, 40, 0, 40, 100, 40, 0, 40, 100, 40 }) });
        v.push_back ({ "Riddim Chop", "TEAROUT", "RIDDIM GAPS", withPoints ({ { "body", 40 },
            { "mid_on", 1 }, { "mid_level", 75 }, { "mid_ratio", 0 }, { "mid_fm", 20 }, { "mid_fb", 10 }, { "post_drive", 30 },
            { "osc_wave", 2 }, { "osc_shape", 50 }, { "amp_mode", 1 }, { "drop_amt", 2 }, { "sub_level", 55 },
            { "grit_on", 1 }, { "grit1_type", 7 }, { "grit1_drive", 50 }, { "grit2_type", 6 }, { "grit2_drive", 40 }, { "grit3_type", 0 },
            { "talk_on", 1 }, { "talk_mode", 0 }, { "talk_vowel", 60 }, { "talk_reso", 50 },
            { "move_on", 1 }, { "move_rate", 0 }, { "move_shape", 2 }, { "move_to_vol", 90 }, { "move_to_vowel", 40 }, { "move_to_grit", 20 },
            { "squash_on", 1 }, { "squash_amt", 70 }, { "mangle", 40 } },
            { 100, 100, 0, 100, 100, 0, 100, 0, 100, 100, 0, 100, 0, 100, 100, 0 }) });
        v.push_back ({ "Laser Zap", "TEAROUT", "LASER SWEEP", withPoints ({
            { "mid_on", 1 }, { "mid_level", 70 }, { "mid_ratio", 2 }, { "mid_fm", 50 }, { "mid_fb", 20 }, { "post_drive", 20 }, { "mangle", 50 },
            { "osc_wave", 4 }, { "osc_shape", 60 }, { "amp_mode", 1 }, { "drop_amt", 0 }, { "sub_level", 60 },
            { "grit_on", 1 }, { "grit1_type", 2 }, { "grit1_drive", 45 }, { "grit2_type", 0 }, { "grit3_type", 0 },
            { "talk_on", 1 }, { "talk_mode", 1 }, { "comb_tune", 0 }, { "comb_fb", 80 },
            { "move_on", 1 }, { "move_rate", 3 }, { "move_shape", 1 }, { "move_to_vowel", 0 }, { "move_to_grit", 0 }, { "move_to_comb", 24 },
            { "squash_on", 1 }, { "squash_amt", 60 } },
            { 100, 94, 88, 81, 75, 69, 63, 56, 50, 44, 38, 31, 25, 19, 13, 6 }) });
        v.push_back ({ "Metal Growl", "TEAROUT", "HEAVY METAL", withPoints ({ { "body", 40 },
            { "mid_on", 1 }, { "mid_level", 80 }, { "mid_ratio", 1 }, { "mid_fm", 40 }, { "mid_fb", 30 }, { "post_drive", 30 },
            { "osc_wave", 3 }, { "osc_shape", 70 }, { "amp_mode", 1 }, { "drop_amt", 4 }, { "sub_level", 60 },
            { "grit_on", 1 }, { "grit_clean", 130 },
            { "grit1_type", 4 }, { "grit1_drive", 40 }, { "grit2_type", 3 }, { "grit2_drive", 60 }, { "grit3_type", 1 }, { "grit3_drive", 40 },
            { "talk_on", 1 }, { "talk_mode", 2 }, { "talk_vowel", 50 }, { "talk_reso", 80 }, { "comb_tune", 7 }, { "comb_fb", 70 },
            { "move_on", 1 }, { "move_rate", 6 }, { "move_to_vowel", 50 }, { "move_to_grit", 40 },
            { "squash_on", 1 }, { "squash_amt", 90 }, { "squash_up", 80 }, { "mangle", 45 } },
            { 0, 100, 30, 80, 0, 100, 50, 100, 0, 70, 100, 40, 0, 100, 60, 20 }) });
        v.push_back ({ "Yoi Growl", "TEAROUT", "YOI VOWEL", withPoints ({ { "body", 35 },
            { "mid_on", 1 }, { "mid_level", 80 }, { "mid_ratio", 1 }, { "mid_fm", 30 }, { "mid_fb", 25 }, { "move_to_growl", -60 }, { "post_drive", 40 }, { "mangle", 55 },
            { "osc_wave", 3 }, { "osc_shape", 35 }, { "amp_mode", 1 }, { "drop_amt", 0 }, { "sub_level", 65 },
            { "grit_on", 1 }, { "grit1_type", 3 }, { "grit1_drive", 45 }, { "grit2_type", 1 }, { "grit2_drive", 40 }, { "grit3_type", 0 },
            { "talk_on", 1 }, { "talk_mode", 0 }, { "talk_vowel", 75 }, { "talk_size", -3 }, { "talk_reso", 75 },
            { "move_on", 1 }, { "move_rate", 1 }, { "move_shape", 1 }, { "move_retrig", 1 }, { "move_to_vowel", -55 }, { "move_to_grit", 25 },
            { "squash_on", 1 }, { "squash_amt", 65 } },
            { 0, 30, 60, 85, 100, 100, 90, 80, 70, 60, 50, 40, 30, 20, 10, 0 }) });
        v.push_back ({ "Rectified Rage", "TEAROUT", "BROKEN + LOUD", withPoints ({ { "body", 40 },
            { "mid_on", 1 }, { "mid_level", 75 }, { "mid_ratio", 0 }, { "mid_fm", 35 }, { "mid_fb", 25 }, { "post_drive", 25 },
            { "osc_wave", 0 }, { "osc_shape", 40 }, { "amp_mode", 1 }, { "drop_amt", 8 }, { "drop_time", 120 }, { "sub_level", 50 },
            { "grit_on", 1 }, { "grit_order", 1 },
            { "grit1_type", 5 }, { "grit1_drive", 60 }, { "grit2_type", 7 }, { "grit2_drive", 45 }, { "grit3_type", 3 }, { "grit3_drive", 50 },
            { "move_on", 1 }, { "move_rate", 3 }, { "move_to_vowel", 0 }, { "move_to_grit", 60 },
            { "squash_on", 1 }, { "squash_amt", 75 }, { "squash_up", 70 }, { "mangle", 55 } },
            { 100, 20, 60, 0, 100, 40, 80, 0, 100, 20, 60, 0, 100, 60, 30, 0 }) });
        v.push_back ({ "Tearout Stack", "TEAROUT", "808 MEETS TEAROUT", { { "body", 60 },
            { "mid_on", 1 }, { "mid_level", 90 }, { "mid_ratio", 0 }, { "mid_fm", 45 }, { "mid_fb", 35 }, { "post_drive", 40 },
            { "amp_decay", 2400 }, { "osc_shape", 45 }, { "click", 35 }, { "sub_level", 50 },
            { "grit_on", 1 }, { "grit_clean", 90 },
            { "grit1_type", 3 }, { "grit1_drive", 50 }, { "grit2_type", 2 }, { "grit2_drive", 40 }, { "grit3_type", 1 }, { "grit3_drive", 35 },
            { "talk_on", 1 }, { "talk_mode", 0 }, { "talk_vowel", 20 }, { "talk_reso", 55 },
            { "squash_on", 1 }, { "squash_amt", 65 }, { "mangle", 60 } } });

        // ---------------------------------------------------------------- BANDS, FILTER, GROWL and the mod matrix
        v.push_back ({ "Band Shred", "TEAROUT", "ONE GRIT PER BAND", {
            { "mid_on", 1 }, { "mid_level", 75 }, { "mid_ratio", 0 }, { "mid_fm", 30 }, { "mid_fb", 25 }, { "post_drive", 20 },
            { "osc_wave", 3 }, { "osc_shape", 35 }, { "amp_mode", 1 }, { "drop_amt", 6 }, { "sub_level", 55 },
            { "grit_on", 1 }, { "grit_order", 2 }, { "grit_xlo", 220 }, { "grit_xhi", 2200 },
            { "grit1_type", 1 }, { "grit1_drive", 50 }, { "grit2_type", 3 }, { "grit2_drive", 70 }, { "grit3_type", 2 }, { "grit3_drive", 45 },
            { "move_on", 1 }, { "move_rate", 3 }, { "move_to_vowel", 0 }, { "move_to_grit", 45 },
            { "squash_on", 1 }, { "squash_amt", 70 }, { "squash_up", 60 }, { "mangle", 50 } } });
        v.push_back ({ "Wah Ride", "TEAROUT", "MOVE RIDES GROWL", { { "body", 25 },
            { "mid_on", 1 }, { "mid_level", 85 }, { "mid_fm", 25 }, { "mid_fb", 25 }, { "post_drive", 35 },
            { "osc_wave", 3 }, { "osc_shape", 30 }, { "amp_mode", 1 }, { "drop_amt", 4 }, { "sub_level", 60 },
            { "grit_on", 1 }, { "grit1_type", 3 }, { "grit1_drive", 40 }, { "grit2_type", 1 }, { "grit2_drive", 35 }, { "grit3_type", 0 },
            { "growl", 15 },
            { "move_on", 1 }, { "move_rate", 2 }, { "move_to_vowel", 0 }, { "move_to_grit", 20 }, { "move_to_growl", 50 },
            { "squash_on", 1 }, { "squash_amt", 60 }, { "mangle", 40 } } });
        v.push_back ({ "Filter Yoi", "TEAROUT", "BAND-PASS SWEEP", withPoints ({ { "body", 45 },
            { "mid_on", 1 }, { "mid_level", 80 }, { "mid_ratio", 1 }, { "mid_fm", 25 }, { "mid_fb", 20 }, { "post_drive", 30 },
            { "osc_wave", 3 }, { "osc_shape", 40 }, { "amp_mode", 1 }, { "drop_amt", 0 }, { "sub_level", 65 },
            { "grit_on", 1 }, { "grit1_type", 2 }, { "grit1_drive", 50 }, { "grit2_type", 0 }, { "grit3_type", 1 }, { "grit3_drive", 30 },
            { "filt_on", 1 }, { "filt_type", 1 }, { "filt_cutoff", 500 }, { "filt_reso", 70 }, { "filt_drive", 40 }, { "filt_key", 60 },
            { "move_on", 1 }, { "move_rate", 1 }, { "move_shape", 1 }, { "move_retrig", 1 },
            { "move_to_vowel", 0 }, { "move_to_grit", 20 }, { "move_to_filter", 36 },
            { "squash_on", 1 }, { "squash_amt", 70 } },
            { 0, 40, 70, 90, 100, 95, 85, 75, 65, 55, 45, 35, 25, 15, 8, 0 }) });
        v.push_back ({ "FM Snarl", "TEAROUT", "FM HIT THAT SETTLES", { { "body", 35 },
            { "mid_on", 1 }, { "mid_level", 60 }, { "mid_ratio", 3 }, { "mid_fm", 55 }, { "mid_fb", 30 },
            { "osc_wave", 4 }, { "osc_shape", 15 }, { "amp_decay", 1800 }, { "click", 25 },
            { "grit_on", 1 }, { "grit1_type", 1 }, { "grit1_drive", 40 }, { "grit2_type", 0 }, { "grit3_type", 0 },
            { "filt_on", 1 }, { "filt_type", 0 }, { "filt_cutoff", 400 }, { "filt_reso", 45 }, { "filt_key", 50 },
            { "move_on", 1 }, { "move_to_vowel", 0 }, { "move_to_grit", 0 },
            { "env_to_shape", 80 }, { "env_to_filter", 36 }, { "menv_decay", 350 }, { "vel_to_grit", 40 } } });
        // ---------------------------------------------------------------- UNISON, NOISE, MOVE 2 and the new filters
        v.push_back ({ "Wide Snarl", "TEAROUT", "WIDE UNISON GROWL", withPoints ({ { "body", 45 },
            { "mid_on", 1 }, { "mid_level", 75 }, { "mid_ratio", 0 }, { "mid_fm", 30 }, { "mid_fb", 15 }, { "move_to_growl", 40 }, { "post_drive", 30 },
            { "uni_voices", 5 }, { "uni_detune", 35 }, { "uni_spread", 70 },
            { "osc_wave", 3 }, { "osc_shape", 35 }, { "amp_mode", 1 }, { "drop_amt", 4 }, { "sub_level", 60 },
            { "grit_on", 1 }, { "grit_clean", 110 },
            { "grit1_type", 3 }, { "grit1_drive", 50 }, { "grit2_type", 7 }, { "grit2_drive", 35 }, { "grit3_type", 1 }, { "grit3_drive", 25 },
            { "talk_on", 1 }, { "talk_mode", 0 }, { "talk_vowel", 20 }, { "talk_reso", 75 },
            { "move_on", 1 }, { "move_rate", 1 }, { "move_to_vowel", 90 }, { "move_to_grit", 25 },
            { "squash_on", 1 }, { "squash_amt", 70 }, { "squash_up", 55 }, { "mangle", 40 }, { "width", 20 } },
            { 0, 30, 70, 100, 100, 70, 30, 0, 0, 30, 70, 100, 100, 70, 30, 0 }) });
        v.push_back ({ "Double Wob", "TEAROUT", "TWO WOBBLES", withPoints ({ { "body", 40 },
            { "mid_on", 1 }, { "mid_level", 80 }, { "mid_ratio", 1 }, { "mid_fm", 25 }, { "mid_fb", 20 }, { "post_drive", 25 },
            { "osc_wave", 3 }, { "osc_shape", 30 }, { "amp_mode", 1 }, { "drop_amt", 0 }, { "sub_level", 60 },
            { "grit_on", 1 }, { "grit1_type", 1 }, { "grit1_drive", 45 }, { "grit2_type", 3 }, { "grit2_drive", 35 }, { "grit3_type", 0 },
            { "filt_on", 1 }, { "filt_type", 0 }, { "filt_cutoff", 700 }, { "filt_reso", 55 }, { "filt_drive", 30 }, { "filt_key", 50 },
            { "talk_on", 1 }, { "talk_mode", 0 }, { "talk_vowel", 10 }, { "talk_reso", 60 },
            { "move_on", 1 }, { "move_rate", 2 }, { "move_to_vowel", 75 }, { "move_to_grit", 15 },
            { "move2_rate", 7 }, { "move2_wave", 1 }, { "move2_to_filter", 30 },
            { "squash_on", 1 }, { "squash_amt", 65 }, { "mangle", 40 } },
            { 0, 30, 70, 100, 100, 70, 30, 0, 0, 30, 70, 100, 100, 70, 30, 0 }) });
        v.push_back ({ "Hiss Rip", "TEAROUT", "NOISE + HIGH-PASS", { { "body", 40 },
            { "mid_on", 1 }, { "mid_level", 80 }, { "mid_ratio", 2 }, { "mid_fm", 35 }, { "mid_fb", 30 },
            { "noise_level", 50 }, { "noise_color", 70 },
            { "osc_wave", 2 }, { "osc_shape", 35 }, { "amp_mode", 1 }, { "drop_amt", 3 }, { "sub_level", 50 },
            { "grit_on", 1 }, { "grit_clean", 120 },
            { "grit1_type", 4 }, { "grit1_drive", 45 }, { "grit2_type", 7 }, { "grit2_drive", 50 }, { "grit3_type", 0 },
            { "filt_on", 1 }, { "filt_type", 2 }, { "filt_cutoff", 300 }, { "filt_reso", 45 }, { "filt_drive", 50 }, { "filt_key", 40 },
            { "move_on", 1 }, { "move_rate", 3 }, { "move_to_vowel", 0 }, { "move_to_grit", 30 },
            { "move2_rate", 3 }, { "move2_wave", 2 }, { "move2_to_filter", 30 },
            { "squash_on", 1 }, { "squash_amt", 70 }, { "squash_up", 50 }, { "mangle", 40 } } });
        v.push_back ({ "Notch Yoi", "TEAROUT", "NOTCH SWEEP", withPoints ({ { "body", 30 },
            { "mid_on", 1 }, { "mid_level", 80 }, { "mid_ratio", 0 }, { "mid_fm", 30 }, { "mid_fb", 20 }, { "post_drive", 20 },
            { "uni_voices", 3 }, { "uni_detune", 25 }, { "uni_spread", 50 },
            { "osc_wave", 3 }, { "osc_shape", 40 }, { "amp_mode", 1 }, { "drop_amt", 0 }, { "sub_level", 65 },
            { "grit_on", 1 }, { "grit1_type", 3 }, { "grit1_drive", 45 }, { "grit2_type", 1 }, { "grit2_drive", 30 }, { "grit3_type", 0 },
            { "filt_on", 1 }, { "filt_type", 3 }, { "filt_cutoff", 300 }, { "filt_reso", 8 }, { "filt_drive", 20 }, { "filt_key", 50 },
            { "move_on", 1 }, { "move_rate", 1 }, { "move_shape", 1 }, { "move_retrig", 1 },
            { "move_to_vowel", 0 }, { "move_to_grit", 20 }, { "move_to_filter", 48 },
            { "move2_rate", 4 }, { "move2_wave", 5 }, { "move2_to_growl", 25 },
            { "squash_on", 1 }, { "squash_amt", 65 }, { "mangle", 40 } },
            { 0, 40, 70, 90, 100, 95, 85, 75, 65, 55, 45, 35, 25, 15, 8, 0 }) });
        // the mod wheel does something on every factory sound (nothing changes until you push it up):
        // on an 808 it adds edge and opens the layer, on a tearout sound it pushes the GROWL
        for (auto& fp : v)
        {
            if (std::string (fp.name) == "Init") continue;
            bool hasWheel = false;
            for (const auto& kv : fp.values) hasWheel = hasWheel || kv.first.rfind ("wheel_", 0) == 0;
            if (hasWheel) continue;
            if (std::string (fp.category) == "TEAROUT") { fp.values.emplace_back ("wheel_to_growl", 60.0f); fp.values.emplace_back ("wheel_to_vowel", 30.0f); }
            else                                        { fp.values.emplace_back ("wheel_to_shape", 45.0f); fp.values.emplace_back ("wheel_to_grit", 25.0f); }
        }
        return v;
    }();
    return list;
}
} // namespace toxn
