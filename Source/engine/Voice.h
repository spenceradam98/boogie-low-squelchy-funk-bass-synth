// The bass voice: two band-limited oscillators + sub, a ZDF ladder with a fast accent-aware
// filter envelope, a slap transient layer and a pluck "twang". Boogie Low is monophonic,
// so there is exactly one of these; legato notes glide instead of retriggering.
#pragma once

#include "Dsp.h"
#include "Params.h"

namespace bl
{
struct VoiceSettings
{
    float wave = 0.35f, width = 0.5f, sub = 0.35f; int subWave = 0;
    float cutoff = 220, reso = 0.55f, envAmt = 0.6f, fDecayMs = 160, keyTrack = 0.5f, drive = 0.3f;
    float accent = 0.6f;
    float attackMs = 1, aDecayMs = 450, sustain = 0.55f, releaseMs = 60;
    float slap = 0.4f, slapTone = 0.5f, pluck = 0.3f;
    float glideMs = 70;
};

class BassVoice
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        dc.setHz (fs, 18.0);
        updateRates();
        reset();
    }

    void reset()
    {
        osc = {}; subPhase = 0; popPhase = 0;
        ladder.reset(); click.reset(); dc.z = 0;
        amp = 0; fenv = 0; accCharge = 0; twang = 0; clickEnv = 0; popEnv = 0; transient = 0;
        gate = false; stage = Idle;
        pitch = target = 36; glideRate = 0;
    }

    // retrigger = false means a legato (overlapping) note: glide, keep the envelopes running.
    void noteOn (double note, float velocity, bool accented, bool retrigger, const VoiceSettings& s)
    {
        target = note;
        if (! retrigger && stage != Idle)
        {
            const double samples = std::max (1.0, s.glideMs * 0.001 * fs);
            glideRate = std::abs (target - pitch) / samples;   // linear in pitch: constant time
            gate = true;
            if (stage == Release) stage = Decay;
            return;
        }
        pitch = note; glideRate = 0;
        gate = true; stage = Attack;
        vel = velocity;
        acc = accented ? 1.0f : 0.0f;
        fenv = 1.0f;
        if (accented) accCharge = std::min (1.0f, accCharge + 0.45f);   // repeated accents build up (squelch)
        else accCharge *= 0.5f;
        twang = 1.0f; transient = 1.0f;
        clickEnv = 1.0f; popEnv = 1.0f; popPhase = 0;
        click.set (fs, 1400.0 + 4200.0 * s.slapTone, 1.6);
        click.reset();
    }

    void retarget (double note, const VoiceSettings& s)   // pitch change without a new note (octave jump, legato release)
    {
        if (stage == Idle) { pitch = target = note; return; }
        target = note;
        glideRate = std::abs (target - pitch) / std::max (1.0, s.glideMs * 0.001 * fs);
    }

    void noteOff() { gate = false; if (stage != Idle) stage = Release; }
    bool active() const { return stage != Idle; }
    bool gated() const { return gate; }
    double currentPitch() const { return pitch; }
    float accentLevel() const { return acc; }

    // Renders one sample. bendSemis and modCutoffOct come from the MIDI controllers.
    float render (const VoiceSettings& s, float bendSemis, float modCutoffOct)
    {
        if (stage == Idle) return 0.0f;

        // ---- pitch (glide is linear in semitones so a jump of any size takes Glide ms)
        if (pitch != target)
        {
            if (std::abs (target - pitch) <= glideRate || glideRate <= 0) pitch = target;
            else pitch += target > pitch ? glideRate : -glideRate;
        }
        twang *= twangCoef;
        const double p = pitch + bendSemis + s.pluck * 7.0 * twang;
        const double hz = noteHz (p);
        const double dt = std::min (0.45, hz / fs);

        // ---- oscillators: saw -> pulse crossfade, plus a sub an octave down
        const float sw = osc.saw (dt), pu = osc.pulse (dt, s.width);
        float x = sw * (1.0f - s.wave) + pu * s.wave;
        osc.advance (dt);
        float sub;
        if (s.subWave == 0) sub = (float) std::sin (kTwoPi * subPhase);
        else
        {
            const double sdt = dt * 0.5;
            sub = (subPhase < 0.5 ? 1.0f : -1.0f) + polyBlep (subPhase, sdt);
            double p2 = subPhase + 0.5; if (p2 >= 1.0) p2 -= 1.0;
            sub -= polyBlep (p2, sdt);
            sub *= 0.7f;
        }
        subPhase += dt * 0.5; if (subPhase >= 1.0) subPhase -= 1.0;
        x = x * 0.55f + sub * s.sub * 0.8f;

        // ---- envelopes
        const float a = s.accent * acc;
        const float fDecay = a > 0 ? std::min (s.fDecayMs, 90.0f + s.fDecayMs * (1.0f - 0.6f * a)) : s.fDecayMs;
        fenv *= coefFor (fDecay, cacheFDecay, cFDecay);
        accCharge *= accDrain;
        switch (stage)
        {
            case Attack:
                amp += attackStep (s.attackMs);
                if (amp >= 1.0f) { amp = 1.0f; stage = Decay; }
                break;
            case Decay:
            {
                const float sus = gate ? s.sustain : 0.0f;
                amp = sus + (amp - sus) * coefFor (s.aDecayMs, cacheADecay, cADecay);
                break;
            }
            case Release:
                amp *= coefFor (s.releaseMs, cacheRel, cRel);
                if (amp < 1.0e-4f) { stage = Idle; amp = 0; return 0.0f; }
                break;
            case Idle: break;
        }
        transient *= transCoef;

        // ---- filter: cutoff in octaves around the knob
        const float envOct = fenv * (s.envAmt * 5.5f + a * 2.0f) + accCharge * a * 1.6f;
        const float keyOct = s.keyTrack * (float) ((p - 48.0) / 12.0);
        const double fc = std::clamp ((double) s.cutoff * std::exp2 ((double) (envOct + keyOct + modCutoffOct)), 20.0, fs * 0.42);
        const float g = (float) std::tan (kPi * fc / fs);
        const float k = s.reso * (3.6f + 0.35f * a);
        const float drive = 1.0f + s.drive * 5.0f;
        float y = ladder.process (x, g, k, drive);

        // ---- slap layer: band-passed noise click + a pitched pop that falls to the fundamental
        float slap = 0;
        if (s.slap > 0 && (clickEnv > 1.0e-4f || popEnv > 1.0e-4f))
        {
            const float c = click.process (noise.bi()) * clickEnv * 3.0f;
            const double popHz = hz * (1.0 + 2.0 * popEnv * popEnv);
            popPhase += popHz / fs; if (popPhase >= 1.0) popPhase -= 1.0;
            const float pop = (float) std::sin (kTwoPi * popPhase) * popEnv;
            slap = (c * (0.4f + 0.6f * s.slapTone) + pop * 0.8f) * s.slap * (1.0f + 0.8f * a);
            clickEnv *= clickCoef; popEnv *= popCoef;
        }

        const float level = (0.55f + 0.45f * vel) * (1.0f + 0.9f * a) * (1.0f + s.pluck * 1.2f * transient);
        float out = (y * amp + slap * std::min (1.0f, amp * 4.0f + 0.25f)) * level;
        out = fastTanh (out * (1.0f + s.drive)) / (1.0f + 0.4f * s.drive);
        return dc.hp (out);
    }

    void updateRates()
    {
        twangCoef = expCoef (fs, 30.0);
        transCoef = expCoef (fs, 12.0);
        clickCoef = expCoef (fs, 5.0);
        popCoef = expCoef (fs, 28.0);
        accDrain = expCoef (fs, 1800.0);
    }

private:
    enum Stage { Idle, Attack, Decay, Release };

    float coefFor (float ms, float& cachedMs, float& coef)
    {
        if (ms != cachedMs) { cachedMs = ms; coef = expCoef (fs, ms); }
        return coef;
    }
    float attackStep (float ms) const { return (float) (1.0 / std::max (1.0, ms * 0.001 * fs)); }

    double fs = 48000;
    BlepOsc osc;
    double subPhase = 0, popPhase = 0;
    Ladder ladder;
    BandPass click;
    OnePole dc;
    Rng noise;
    Stage stage = Idle;
    bool gate = false;
    double pitch = 36, target = 36, glideRate = 0;
    float vel = 1, acc = 0, amp = 0, fenv = 0, accCharge = 0, twang = 0, transient = 0, clickEnv = 0, popEnv = 0;
    float cacheFDecay = -1, cFDecay = 0, cacheADecay = -1, cADecay = 0, cacheRel = -1, cRel = 0;
    float twangCoef = 0, transCoef = 0, clickCoef = 0, popCoef = 0, accDrain = 0;
};
} // namespace bl
