#include "Presets.h"

#include <utility>

namespace bl
{
std::array<float, NumParams> defaultValues()
{
    std::array<float, NumParams> v {};
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) v[(size_t) i] = d[i].def;
    return v;
}

uint16_t maskFromString (const char* s)
{
    uint16_t m = 0;
    for (int i = 0; i < 16 && s[i] != 0; ++i)
        if (s[i] == 'x' || s[i] == 'X') m = (uint16_t) (m | (1u << i));
    return m;
}

namespace
{
Preset make (const char* name, const char* accents, std::initializer_list<std::pair<P, float>> overrides)
{
    Preset p { name, defaultValues(), maskFromString (accents) };
    for (const auto& o : overrides) p.values[(size_t) o.first] = o.second;
    return p;
}
} // namespace

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> list = {
        make ("Boogie Low",     "x..x..x...x..x..", {}),
        make ("Rubber Slap",    "x...x...x...x.x.", { { Wave, 0.1f }, { Cutoff, 180 }, { Reso, 0.45f }, { EnvAmt, 0.5f }, { FDecay, 120 },
                                                      { Slap, 0.85f }, { SlapTone, 0.7f }, { Pluck, 0.55f }, { Sustain, 0.4f }, { ADecay, 350 } }),
        make ("Squelch Box",    "x.x..x.x..x.x..x", { { Wave, 0.0f }, { Cutoff, 120 }, { Reso, 0.82f }, { EnvAmt, 0.8f }, { FDecay, 140 },
                                                      { Accent, 0.9f }, { Slap, 0.1f }, { Pluck, 0.1f }, { Drive, 0.45f }, { Sub, 0.2f } }),
        make ("Mothership",     "x.......x.......", { { Wave, 0.75f }, { Width, 0.32f }, { Cutoff, 400 }, { Reso, 0.4f }, { EnvAmt, 0.45f },
                                                      { FDecay, 420 }, { Sub, 0.55f }, { Glide, 120 }, { Sustain, 0.75f }, { Slap, 0.15f } }),
        make ("Thumb Pop",      "x..x..x..x..x..x", { { Wave, 0.25f }, { Cutoff, 260 }, { Reso, 0.3f }, { EnvAmt, 0.35f }, { FDecay, 90 },
                                                      { Slap, 1.0f }, { SlapTone, 0.35f }, { Pluck, 0.7f }, { ADecay, 260 }, { Sustain, 0.2f } }),
        make ("Rink Roller",    "x...x.x.x...x.x.", { { Wave, 0.5f }, { Width, 0.2f }, { Cutoff, 320 }, { Reso, 0.6f }, { EnvAmt, 0.6f },
                                                      { FDecay, 200 }, { OctMode, 2 }, { Slap, 0.3f }, { Glide, 40 } }),
        make ("Talkbox Floor",  "x.....x.....x...", { { Wave, 0.9f }, { Width, 0.45f }, { Cutoff, 520 }, { Reso, 0.7f }, { EnvAmt, 0.3f },
                                                      { FDecay, 600 }, { Sustain, 0.8f }, { Glide, 160 }, { Slap, 0.0f }, { Pluck, 0.0f } }),
        make ("Wobble Funk",    "xx..xx..xx..xx..", { { Wave, 0.2f }, { Cutoff, 90 }, { Reso, 0.88f }, { EnvAmt, 0.9f }, { FDecay, 260 },
                                                      { Accent, 0.75f }, { Drive, 0.55f }, { Slap, 0.05f } }),
        make ("Fretless Glide", "x...............", { { Wave, 0.05f }, { Cutoff, 600 }, { Reso, 0.2f }, { EnvAmt, 0.25f }, { FDecay, 700 },
                                                      { Glide, 220 }, { Sustain, 0.85f }, { Attack, 6 }, { Slap, 0.0f }, { Pluck, 0.15f }, { Sub, 0.5f } }),
        make ("Electro Pluck",  "x..x..x.x..x..x.", { { Wave, 0.65f }, { Width, 0.25f }, { Cutoff, 150 }, { Reso, 0.65f }, { EnvAmt, 0.75f },
                                                      { FDecay, 70 }, { ADecay, 200 }, { Sustain, 0.0f }, { Pluck, 0.6f }, { Slap, 0.25f } }),
        make ("Sub Strut",      "x.......x...x...", { { Wave, 0.3f }, { Cutoff, 140 }, { Reso, 0.25f }, { EnvAmt, 0.3f }, { Sub, 0.9f },
                                                      { SubWave, 0 }, { Slap, 0.2f }, { Drive, 0.15f } }),
        make ("Popper Lock",    "x.x.x.x.x.x.x.x.", { { Wave, 0.4f }, { Cutoff, 230 }, { Reso, 0.5f }, { EnvAmt, 0.55f }, { FDecay, 100 },
                                                      { Slap, 0.7f }, { SlapTone, 0.9f }, { Pluck, 0.4f }, { ADecay, 220 }, { Sustain, 0.15f } }),
        make ("Synth Pop Low",  "x...x...x...x...", { { Wave, 1.0f }, { Width, 0.5f }, { Cutoff, 700 }, { Reso, 0.15f }, { EnvAmt, 0.35f },
                                                      { FDecay, 300 }, { SubWave, 1 }, { Sub, 0.4f }, { Slap, 0.1f } }),
        make ("Acid Boogie",    "x.xx..x.x.x..xx.", { { Wave, 0.0f }, { Cutoff, 80 }, { Reso, 0.93f }, { EnvAmt, 0.7f }, { FDecay, 180 },
                                                      { Accent, 1.0f }, { Glide, 55 }, { Slap, 0.0f }, { Pluck, 0.0f }, { Sub, 0.1f }, { Drive, 0.5f } }),
        make ("Octave Runner",  "x..x..x..x..x..x", { { Wave, 0.45f }, { Cutoff, 250 }, { Reso, 0.55f }, { EnvAmt, 0.55f }, { FDecay, 130 },
                                                      { OctJump, 1 }, { OctMode, 2 }, { Slap, 0.45f }, { Pluck, 0.35f } }),
        make ("Dirty Bottom",   "x...x..x..x.x...", { { Wave, 0.6f }, { Cutoff, 200 }, { Reso, 0.6f }, { EnvAmt, 0.5f }, { FDecay, 220 },
                                                      { Drive, 0.9f }, { Sub, 0.5f }, { SubWave, 1 }, { Slap, 0.35f }, { Output, -3 } }),
    };
    return list;
}
} // namespace bl
