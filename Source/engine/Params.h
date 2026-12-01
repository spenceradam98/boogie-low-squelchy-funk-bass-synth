// The parameter table: the single source of truth for the engine, the plugin's
// AudioProcessorValueTreeState, the presets and the editor.
#pragma once

namespace bl
{
enum class Kind { Float, Choice, Bool, Int };

struct ParamDef
{
    const char* id;
    const char* name;
    Kind kind;
    float min, max, def;
    float centre;          // value at 12 o'clock for skewed ranges (0 = linear)
    const char* unit;
    const char* choices;   // '|' separated, for Choice
};

// X(enumName, id, display name, kind, min, max, default, centre, unit, choices)
#define BL_PARAMS(X) \
    X (Wave,        "wave",         "Wave",            Float,  0, 1, 0.35f, 0, "wave", "") \
    X (Width,       "pulse_width",  "Pulse Width",     Float,  0.05f, 0.5f, 0.5f, 0, "pw", "") \
    X (Sub,         "sub",          "Sub",             Float,  0, 1, 0.35f, 0, "", "") \
    X (SubWave,     "sub_wave",     "Sub Wave",        Choice, 0, 1, 0, 0, "", "Sine|Square") \
    X (Octave,      "octave",       "Octave",          Int,   -2, 1, 0, 0, "oct", "") \
    X (Fine,        "fine",         "Fine",            Float, -50, 50, 0, 0, "ct", "") \
    X (Cutoff,      "cutoff",       "Cutoff",          Float, 30, 8000, 220, 500, "Hz", "") \
    X (Reso,        "reso",         "Resonance",       Float,  0, 1, 0.55f, 0, "", "") \
    X (EnvAmt,      "env_amt",      "Env Amount",      Float,  0, 1, 0.6f, 0, "", "") \
    X (FDecay,      "f_decay",      "Filter Decay",    Float, 15, 2000, 160, 180, "ms", "") \
    X (KeyTrack,    "key_track",    "Key Track",       Float,  0, 1, 0.5f, 0, "", "") \
    X (Drive,       "drive",        "Drive",           Float,  0, 1, 0.3f, 0, "", "") \
    X (Accent,      "accent",       "Accent",          Float,  0, 1, 0.6f, 0, "", "") \
    X (AccentSrc,   "accent_src",   "Accent Source",   Choice, 0, 3, 2, 0, "", "Off|Velocity|Pattern|Both") \
    X (Attack,      "attack",       "Attack",          Float, 0.5f, 200, 1, 15, "ms", "") \
    X (ADecay,      "a_decay",      "Amp Decay",       Float, 30, 3000, 450, 400, "ms", "") \
    X (Sustain,     "sustain",      "Sustain",         Float,  0, 1, 0.55f, 0, "", "") \
    X (Release,     "release",      "Release",         Float,  5, 2000, 60, 120, "ms", "") \
    X (Slap,        "slap",         "Slap",            Float,  0, 1, 0.4f, 0, "", "") \
    X (SlapTone,    "slap_tone",    "Slap Tone",       Float,  0, 1, 0.5f, 0, "", "") \
    X (Pluck,       "pluck",        "Pluck",           Float,  0, 1, 0.3f, 0, "", "") \
    X (Glide,       "glide",        "Glide",           Float,  5, 500, 70, 80, "ms", "") \
    X (OctJump,     "oct_jump",     "Octave Jump",     Bool,   0, 1, 0, 0, "", "") \
    X (OctMode,     "oct_mode",     "Jump Mode",       Choice, 0, 2, 0, 0, "", "Up|Down|Alternate") \
    X (BendRange,   "bend_range",   "Bend Range",      Int,    0, 12, 2, 0, "st", "") \
    X (Output,      "output",       "Output",          Float, -24, 12, 0, 0, "dB", "")

enum P : int
{
#define BL_ENUM(e, ...) e,
    BL_PARAMS (BL_ENUM)
#undef BL_ENUM
    NumParams
};

inline const ParamDef* paramDefs()
{
#define BL_DEF(e, id, name, kind, mn, mx, df, ct, unit, ch) ParamDef { id, name, Kind::kind, (float) (mn), (float) (mx), (float) (df), (float) (ct), unit, ch },
    static const ParamDef defs[NumParams] = { BL_PARAMS (BL_DEF) };
#undef BL_DEF
    return defs;
}

int paramIndex (const char* id);   // index for an id string, or -1
} // namespace bl
