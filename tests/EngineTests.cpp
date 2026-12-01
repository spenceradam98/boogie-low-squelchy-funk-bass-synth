// Engine tests: parameter table, pitch accuracy, glide only between overlapping notes, legato
// notes not retriggering, accents (velocity and the host-locked pattern) making notes brighter
// and louder, the octave-jump modes, the slap layer, block-size independence, every preset
// stable at every common sample rate, and CPU headroom.
#include "Engine.h"
#include "Presets.h"

#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace bl;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL %s:%d: ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Ev { double t; MidiEvent::Type type; int note; float value; };

// Renders `seconds` with the given timed events. Transport plays from startPpq at bpm if playing.
static std::vector<float> render (Engine& e, double fs, double seconds, const std::vector<Ev>& evs, int block = 256,
                                  bool playing = true, double bpm = 120.0, double startPpq = 0.0,
                                  std::vector<double>* pitchTrace = nullptr)
{
    const int total = (int) (seconds * fs);
    std::vector<float> out ((size_t) total, 0.0f);
    std::vector<MidiEvent> blockEv;
    size_t next = 0;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        blockEv.clear();
        while (next < evs.size() && (int) (evs[next].t * fs) < pos + n)
        {
            MidiEvent m; m.offset = std::max (0, (int) (evs[next].t * fs) - pos); m.type = evs[next].type; m.note = evs[next].note; m.value = evs[next].value;
            blockEv.push_back (m); ++next;
        }
        Transport tp; tp.hasInfo = true; tp.playing = playing; tp.bpm = bpm; tp.ppq = startPpq + pos / fs * bpm / 60.0;
        e.process (out.data() + pos, nullptr, n, tp, blockEv.data(), (int) blockEv.size());
        if (pitchTrace) pitchTrace->push_back (e.voicePitch());
    }
    return out;
}

static double rms (const std::vector<float>& x, double fs, double t0, double t1)
{
    double s = 0; size_t a = (size_t) (t0 * fs), b = std::min (x.size(), (size_t) (t1 * fs));
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / std::max<size_t> (1, b - a));
}
// brightness: RMS of the first difference (a crude high-pass) over RMS
static double hfRms (const std::vector<float>& x, double fs, double t0, double t1)
{
    double s = 0; size_t a = (size_t) (t0 * fs) + 1, b = std::min (x.size(), (size_t) (t1 * fs));
    for (size_t i = a; i < b; ++i) { const double d = x[i] - x[i - 1]; s += d * d; }
    return std::sqrt (s / std::max<size_t> (1, b - a));
}
static bool finite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
static float peak (const std::vector<float>& x) { float p = 0; for (float v : x) p = std::max (p, std::abs (v)); return p; }

static void setup (Engine& e, double fs, std::initializer_list<std::pair<P, float>> set = {})
{
    for (const auto& s : set) e.setParam (s.first, s.second);
    e.prepare (fs, 512);
}

int main()
{
    const double fs = 48000.0;
    using T = MidiEvent::Type;

    // ---- parameter table
    {
        std::set<std::string> ids;
        const auto* d = paramDefs();
        for (int i = 0; i < NumParams; ++i)
        {
            CHECK (ids.insert (d[i].id).second, "duplicate id %s", d[i].id);
            CHECK (d[i].def >= d[i].min && d[i].def <= d[i].max, "default out of range for %s", d[i].id);
            CHECK (paramIndex (d[i].id) == i, "paramIndex(%s)", d[i].id);
            if (d[i].centre != 0) CHECK (d[i].centre > d[i].min && d[i].centre < d[i].max, "centre out of range for %s", d[i].id);
        }
        CHECK (paramIndex ("nope") == -1, "unknown id");
    }

    // ---- silence without notes, sound with one, silence after release
    {
        Engine e; setup (e, fs);
        auto x = render (e, fs, 0.2, {});
        CHECK (peak (x) == 0.0f, "silent without notes (peak %g)", peak (x));
        auto y = render (e, fs, 1.5, { { 0.0, T::NoteOn, 36, 0.8f }, { 0.5, T::NoteOff, 36, 0 } });
        CHECK (finite (y), "finite");
        CHECK (rms (y, fs, 0.0, 0.4) > 0.05, "note sounds (rms %g)", rms (y, fs, 0.0, 0.4));
        CHECK (rms (y, fs, 1.2, 1.5) < 1e-4, "release dies away (rms %g)", rms (y, fs, 1.2, 1.5));
    }

    // ---- pitch accuracy: A2 = 110 Hz with the filter wide open, no sub, no slap, no pluck
    {
        Engine e; setup (e, fs, { { Cutoff, 8000 }, { EnvAmt, 0 }, { Sub, 0 }, { Slap, 0 }, { Pluck, 0 }, { Sustain, 1 }, { Wave, 0 } });
        auto x = render (e, fs, 1.2, { { 0.0, T::NoteOn, 45, 0.7f } });
        int up = 0; double first = -1, last = -1;
        for (size_t i = (size_t) (0.2 * fs); i < (size_t) (1.2 * fs); ++i)
            if (x[i - 1] < 0 && x[i] >= 0)
            {
                const double t = (double) i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]);
                if (first < 0) first = t;
                last = t; ++up;
            }
        const double hz = (up - 1) / ((last - first) / fs);
        CHECK (std::abs (hz / 110.0 - 1.0) < 0.003, "A2 measures %.3f Hz", hz);
    }

    // ---- glide only when notes overlap
    {
        Engine e; setup (e, fs, { { Glide, 100 } });
        std::vector<double> tr;
        // detached: C2 0..0.2, gap, G2 at 0.3 -> jumps straight there
        render (e, fs, 0.6, { { 0.0, T::NoteOn, 36, 0.7f }, { 0.2, T::NoteOff, 36, 0 }, { 0.3, T::NoteOn, 43, 0.7f } }, 64, true, 120, 0, &tr);
        const size_t after = (size_t) (0.302 * fs / 64);
        CHECK (std::abs (tr[after] - 43) < 1e-9, "detached note jumps (pitch %.3f)", tr[after]);
    }
    {
        Engine e; setup (e, fs, { { Glide, 100 } });
        std::vector<double> tr;
        // overlapping: C2 held, G2 pressed at 0.3 -> glides over 100 ms; releasing G2 at 0.6 glides back to C2
        render (e, fs, 1.0, { { 0.0, T::NoteOn, 36, 0.7f }, { 0.3, T::NoteOn, 43, 0.7f }, { 0.6, T::NoteOff, 43, 0 } }, 64, true, 120, 0, &tr);
        auto at = [&] (double t) { return tr[(size_t) (t * fs / 64)]; };
        CHECK (at (0.35) > 36.5 && at (0.35) < 42.5, "overlapping note is gliding at 50 ms (pitch %.3f)", at (0.35));
        CHECK (std::abs (at (0.42) - 43) < 1e-9, "glide reaches the note after Glide ms (pitch %.3f)", at (0.42));
        CHECK (at (0.65) < 42.5 && at (0.65) > 36.5, "releasing the top note glides back (pitch %.3f)", at (0.65));
        CHECK (std::abs (at (0.75) - 36) < 1e-9, "back on the held note (pitch %.3f)", at (0.75));
    }

    // ---- legato notes don't retrigger: no fresh slap transient on the overlapping note
    {
        Engine e1; setup (e1, fs, { { Slap, 1 }, { AccentSrc, 0 } });
        auto legato = render (e1, fs, 0.6, { { 0.0, T::NoteOn, 36, 0.8f }, { 0.3, T::NoteOn, 38, 0.8f } });
        Engine e2; setup (e2, fs, { { Slap, 1 }, { AccentSrc, 0 } });
        auto retrig = render (e2, fs, 0.6, { { 0.0, T::NoteOn, 36, 0.8f }, { 0.28, T::NoteOff, 36, 0 }, { 0.3, T::NoteOn, 38, 0.8f } });
        const double l = hfRms (legato, fs, 0.3, 0.31), r = hfRms (retrig, fs, 0.3, 0.31);
        CHECK (r > 2.0 * l, "retriggered note has the slap, legato doesn't (hf %.4f vs %.4f)", r, l);
    }

    // ---- accents: brighter and louder
    {
        Engine e1; setup (e1, fs, { { AccentSrc, 1 } });
        auto soft = render (e1, fs, 0.3, { { 0.0, T::NoteOn, 36, 90.0f / 127 } });
        Engine e2; setup (e2, fs, { { AccentSrc, 1 } });
        auto hard = render (e2, fs, 0.3, { { 0.0, T::NoteOn, 36, 110.0f / 127 } });
        Engine e3; setup (e3, fs, { { AccentSrc, 1 }, { Accent, 0 } });
        auto hardNoAcc = render (e3, fs, 0.3, { { 0.0, T::NoteOn, 36, 110.0f / 127 } });
        const double bs = hfRms (soft, fs, 0.01, 0.12) / rms (soft, fs, 0.01, 0.12);
        const double bh = hfRms (hard, fs, 0.01, 0.12) / rms (hard, fs, 0.01, 0.12);
        const double bn = hfRms (hardNoAcc, fs, 0.01, 0.12) / rms (hardNoAcc, fs, 0.01, 0.12);
        CHECK (bh > bn * 1.15, "accented note is brighter (%.4f vs %.4f)", bh, bn);
        CHECK (rms (hard, fs, 0, 0.1) > 1.3 * rms (hardNoAcc, fs, 0, 0.1), "accented note is louder");
        CHECK (std::abs (bs - bn) < 0.25 * bn, "velocity below 100 isn't an accent (%.4f vs %.4f)", bs, bn);
    }
    {
        // pattern accents follow the host: step 1 accented, step 2 not
        Engine e; setup (e, fs, { { AccentSrc, 2 } });
        e.setAccentMask (maskFromString ("x..............."));
        Transport tp; tp.hasInfo = true; tp.playing = true; tp.bpm = 120;
        tp.ppq = 0.0;   CHECK (e.accentAt (tp, 0, 0.5f), "step 1 accented");
        tp.ppq = 0.25;  CHECK (! e.accentAt (tp, 0, 0.5f), "step 2 not accented");
        tp.ppq = 4.0;   CHECK (e.accentAt (tp, 0, 0.5f), "next bar's step 1 accented");
        tp.ppq = 3.99;  CHECK (e.accentAt (tp, 0, 0.5f), "a slightly early note counts as the step");
        tp.ppq = 0.2;   CHECK (e.stepAt (tp, 0) == 0, "step from ppq");
        tp.ppq = 1.0;   CHECK (e.stepAt (tp, 0) == 4, "beat 2 is step 5");
        tp.ppq = 0.0;   CHECK (e.stepAt (tp, (int) (0.125 * fs)) == 1, "step from sample offset inside the block");
        e.setParam (AccentSrc, 3);
        tp.ppq = 0.25;  CHECK (e.accentAt (tp, 0, 1.0f), "Both: velocity accent off-pattern");
        e.setParam (AccentSrc, 0);
        tp.ppq = 0.0;   CHECK (! e.accentAt (tp, 0, 1.0f), "Off: no accents");
    }

    // ---- octave jump
    {
        Engine e; setup (e, fs, { { OctJump, 1 }, { OctMode, 0 } });
        render (e, fs, 0.05, { { 0.0, T::NoteOn, 36, 0.7f } });
        CHECK (std::abs (e.voicePitch() - 48) < 1e-9, "Up adds an octave (%.2f)", e.voicePitch());
        Engine d; setup (d, fs, { { OctJump, 1 }, { OctMode, 1 } });
        render (d, fs, 0.05, { { 0.0, T::NoteOn, 48, 0.7f } });
        CHECK (std::abs (d.voicePitch() - 36) < 1e-9, "Down drops an octave (%.2f)", d.voicePitch());

        Engine a; setup (a, fs, { { OctJump, 1 }, { OctMode, 2 } });
        std::vector<double> got;
        for (int k = 0; k < 4; ++k)
        {
            render (a, fs, 0.1, { { 0.0, T::NoteOn, 36, 0.7f }, { 0.05, T::NoteOff, 36, 0 } });
            got.push_back (a.voicePitch());
        }
        CHECK (got[0] == 48 && got[1] == 36 && got[2] == 48 && got[3] == 36, "Alternate: %.0f %.0f %.0f %.0f", got[0], got[1], got[2], got[3]);

        // pressing the button while a note is held glides up to the octave
        Engine h; setup (h, fs, { { Glide, 50 } });
        render (h, fs, 0.1, { { 0.0, T::NoteOn, 36, 0.7f } });
        h.setParam (OctJump, 1);
        render (h, fs, 0.02, {});
        CHECK (h.voicePitch() > 36.5 && h.voicePitch() < 47.5, "button glides while held (%.2f)", h.voicePitch());
        render (h, fs, 0.1, {});
        CHECK (std::abs (h.voicePitch() - 48) < 1e-9, "lands on the octave (%.2f)", h.voicePitch());
        h.setParam (OctJump, 0);
        render (h, fs, 0.2, {});
        CHECK (std::abs (h.voicePitch() - 36) < 1e-9, "release the button, back down (%.2f)", h.voicePitch());
    }

    // ---- slap layer adds a bright transient at the attack only
    {
        Engine e0; setup (e0, fs, { { Slap, 0 }, { Pluck, 0 }, { AccentSrc, 0 } });
        auto x0 = render (e0, fs, 0.3, { { 0.0, T::NoteOn, 36, 0.8f } });
        Engine e1; setup (e1, fs, { { Slap, 1 }, { Pluck, 0 }, { AccentSrc, 0 } });
        auto x1 = render (e1, fs, 0.3, { { 0.0, T::NoteOn, 36, 0.8f } });
        const double a0 = hfRms (x0, fs, 0, 0.008), a1 = hfRms (x1, fs, 0, 0.008);
        const double t0 = hfRms (x0, fs, 0.15, 0.25), t1 = hfRms (x1, fs, 0.15, 0.25);
        CHECK (a1 > 2.0 * a0, "slap brightens the attack (%.4f vs %.4f)", a1, a0);
        CHECK (std::abs (t1 - t0) < 0.15 * t0 + 1e-5, "slap is gone by the body (%.4f vs %.4f)", t1, t0);
    }

    // ---- block-size independence (bit exact)
    {
        std::vector<Ev> evs = { { 0.0, T::NoteOn, 36, 0.9f }, { 0.1, T::NoteOn, 39, 0.6f }, { 0.2, T::NoteOff, 39, 0 }, { 0.21, T::Bend, 0, 0.5f },
                                { 0.3, T::NoteOff, 36, 0 }, { 0.35, T::NoteOn, 31, 1.0f }, { 0.4, T::ModWheel, 0, 0.7f } };
        Engine a; setup (a, fs); auto xa = render (a, fs, 0.6, evs, 64);
        Engine b; setup (b, fs); auto xb = render (b, fs, 0.6, evs, 512);
        double maxd = 0;
        for (size_t i = 0; i < xa.size(); ++i) maxd = std::max (maxd, (double) std::abs (xa[i] - xb[i]));
        // the only block-dependent thing is when a block starts the event, so allow tiny jitter from offsets rounding
        CHECK (maxd < 1e-6, "64 vs 512 sample blocks agree (max diff %g)", maxd);
    }

    // ---- every preset stable at every sample rate, with a busy funk line
    {
        std::vector<Ev> line;
        const int notes[] = { 28, 40, 31, 43, 33, 45, 35, 28, 36, 48, 29, 41 };
        for (int k = 0; k < 24; ++k)
        {
            const double t = k * 0.125;
            line.push_back ({ t, T::NoteOn, notes[k % 12], (k % 3 == 0) ? 1.0f : 0.6f });
            line.push_back ({ t + ((k % 4 == 1) ? 0.16 : 0.09), T::NoteOff, notes[k % 12], 0 });   // some overlap (glides)
        }
        line.push_back ({ 1.5, T::Bend, 0, -1.0f }); line.push_back ({ 2.0, T::ModWheel, 0, 1.0f });
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (const auto& p : factoryPresets())
            {
                Engine e;
                for (int i = 0; i < NumParams; ++i) e.setParam (i, p.values[(size_t) i]);
                e.setAccentMask (p.accentMask);
                e.prepare (rate, 512);
                auto x = render (e, rate, 3.5, line, 512);
                CHECK (finite (x), "%s @%g finite", p.name.c_str(), rate);
                CHECK (peak (x) < 2.5f, "%s @%g peak %.2f", p.name.c_str(), rate, peak (x));
                CHECK (rms (x, rate, 0, 3) > 0.03, "%s @%g audible (rms %.3f)", p.name.c_str(), rate, rms (x, rate, 0, 3));
            }
        CHECK (factoryPresets().size() >= 16, "16 factory presets");
        std::set<std::string> names;
        for (const auto& p : factoryPresets()) CHECK (names.insert (p.name).second, "duplicate preset %s", p.name.c_str());
    }

    // ---- extreme settings: max resonance + drive self-oscillates but stays bounded
    {
        Engine e; setup (e, fs, { { Reso, 1 }, { Drive, 1 }, { EnvAmt, 1 }, { Accent, 1 }, { AccentSrc, 3 }, { Cutoff, 30 }, { Slap, 1 }, { Pluck, 1 } });
        auto x = render (e, fs, 2.0, { { 0.0, T::NoteOn, 24, 1.0f }, { 0.5, T::NoteOn, 60, 1.0f }, { 1.0, T::NoteOff, 60, 0 } });
        CHECK (finite (x) && peak (x) < 3.0f, "extreme settings bounded (peak %.2f)", peak (x));
    }

    // ---- CPU: 20 s of a busy line must render far faster than real time
    {
        Engine e; setup (e, fs);
        std::vector<Ev> evs;
        for (int k = 0; k < 160; ++k) { evs.push_back ({ k * 0.125, T::NoteOn, 30 + (k * 7) % 19, 0.8f }); evs.push_back ({ k * 0.125 + 0.1, T::NoteOff, 30 + (k * 7) % 19, 0 }); }
        const auto t0 = std::chrono::steady_clock::now();
        auto x = render (e, fs, 20.0, evs, 512);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("cpu: 20 s rendered in %.3f s (%.0fx real time)\n", secs, 20.0 / secs);
        CHECK (20.0 / secs > 20.0, "at least 20x real time (%.1fx)", 20.0 / secs);
    }

    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
