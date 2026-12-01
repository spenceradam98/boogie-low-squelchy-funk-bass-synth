#include "Engine.h"

#include <cstring>

namespace bl
{
int paramIndex (const char* id)
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i)
        if (std::strcmp (d[i].id, id) == 0) return i;
    return -1;
}

Engine::Engine()
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) values[(size_t) i] = d[i].def;
    settingsFromParams();
}

void Engine::prepare (double sampleRate, int)
{
    fs = sampleRate > 0 ? sampleRate : 48000.0;
    voice.prepare (fs);
    smCoef = expCoef (fs, 8.0);
    reset();
}

void Engine::reset()
{
    voice.reset();
    numHeld = 0; alternate = 0;
    settingsFromParams();
    cutoffSm = vs.cutoff; resoSm = vs.reso; outSm = dbToGain (values[Output]);
    bendSm = bendTarget = 0; modSm = modTarget = 0;
    freeSamples = 0;
    lastJumpParam = values[OctJump];
    scope.fill (0.0f);
}

void Engine::settingsFromParams()
{
    vs.wave = values[Wave]; vs.width = values[Width]; vs.sub = values[Sub]; vs.subWave = (int) values[SubWave];
    vs.cutoff = values[Cutoff]; vs.reso = values[Reso]; vs.envAmt = values[EnvAmt]; vs.fDecayMs = values[FDecay];
    vs.keyTrack = values[KeyTrack]; vs.drive = values[Drive]; vs.accent = values[Accent];
    vs.attackMs = values[Attack]; vs.aDecayMs = values[ADecay]; vs.sustain = values[Sustain]; vs.releaseMs = values[Release];
    vs.slap = values[Slap]; vs.slapTone = values[SlapTone]; vs.pluck = values[Pluck]; vs.glideMs = values[Glide];
}

int Engine::stepAt (const Transport& tp, int offset) const
{
    const double bpm = tp.hasInfo && tp.bpm > 1.0 ? tp.bpm : 120.0;
    double ppq;
    if (tp.hasInfo && tp.playing) ppq = tp.ppq + offset / fs * bpm / 60.0;
    else ppq = (freeSamples + offset) / fs * bpm / 60.0;
    // a note played a hair early (up to ~1/12 of a step) still counts as that step
    const long long s = (long long) std::floor (ppq * 4.0 + 0.08);
    return (int) (((s % kSteps) + kSteps) % kSteps);
}

bool Engine::accentAt (const Transport& tp, int offset, float velocity) const
{
    const int src = (int) values[AccentSrc];
    const bool byVel = velocity >= 100.0f / 127.0f - 1.0e-4f;
    const bool byPat = (accentMask.load() >> stepAt (tp, offset)) & 1u;
    switch (src)
    {
        case 1: return byVel;
        case 2: return byPat;
        case 3: return byVel || byPat;
        default: return false;
    }
}

double Engine::targetNote() const
{
    if (numHeld == 0) return voice.currentPitch();
    const int top = numHeld - 1;
    double n = held[(size_t) top] + 12.0 * values[Octave] + values[Fine] / 100.0;
    if (values[OctJump] > 0.5f)
    {
        const int mode = (int) values[OctMode];
        n += mode == 0 ? 12.0 : mode == 1 ? -12.0 : (double) heldJump[(size_t) top];
    }
    return n;
}

void Engine::handle (const MidiEvent& e, const Transport& tp)
{
    switch (e.type)
    {
        case MidiEvent::NoteOn:
        {
            for (int i = 0; i < numHeld; ++i)
                if (held[(size_t) i] == e.note)
                {
                    for (int j = i; j < numHeld - 1; ++j) { held[(size_t) j] = held[(size_t) j + 1]; heldJump[(size_t) j] = heldJump[(size_t) j + 1]; }
                    --numHeld; break;
                }
            const bool overlap = numHeld > 0 && voice.gated();
            if (numHeld == (int) held.size())   // drop the oldest
            {
                for (int j = 0; j < numHeld - 1; ++j) { held[(size_t) j] = held[(size_t) j + 1]; heldJump[(size_t) j] = heldJump[(size_t) j + 1]; }
                --numHeld;
            }
            int jump = 0;
            if (values[OctJump] > 0.5f && (int) values[OctMode] == 2) { alternate ^= 1; jump = alternate ? 12 : 0; }
            held[(size_t) numHeld] = e.note; heldJump[(size_t) numHeld] = jump; ++numHeld;
            const bool acc = ! overlap && accentAt (tp, e.offset, e.value);
            voice.noteOn (targetNote(), e.value, acc, ! overlap, vs);
            uiNote.store (e.note);
            if (! overlap) uiAccent.store (acc);
            break;
        }
        case MidiEvent::NoteOff:
        {
            int idx = -1;
            for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] == e.note) { idx = i; break; }
            if (idx < 0) break;
            const bool wasTop = idx == numHeld - 1;
            for (int j = idx; j < numHeld - 1; ++j) { held[(size_t) j] = held[(size_t) j + 1]; heldJump[(size_t) j] = heldJump[(size_t) j + 1]; }
            --numHeld;
            if (numHeld == 0) voice.noteOff();
            else if (wasTop) voice.retarget (targetNote(), vs);   // still overlapping: glide back
            break;
        }
        case MidiEvent::Bend: bendTarget = e.value * values[BendRange]; break;
        case MidiEvent::ModWheel: modTarget = e.value * 3.0f; break;
        case MidiEvent::AllOff: numHeld = 0; alternate = 0; voice.noteOff(); break;
    }
}

void Engine::process (float* outL, float* outR, int n, const Transport& tp, const MidiEvent* events, int numEvents)
{
    settingsFromParams();
    if (values[OctJump] != lastJumpParam)
    {
        lastJumpParam = values[OctJump];
        if (numHeld > 0) voice.retarget (targetNote(), vs);
    }
    const float cutT = vs.cutoff, resT = vs.reso, outT = dbToGain (values[Output]);

    int ev = 0, w = scopeWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        while (ev < numEvents && events[ev].offset <= i) handle (events[ev++], tp);
        cutoffSm = cutT + (cutoffSm - cutT) * smCoef;
        resoSm = resT + (resoSm - resT) * smCoef;
        outSm = outT + (outSm - outT) * smCoef;
        bendSm = bendTarget + (bendSm - bendTarget) * smCoef;
        modSm = modTarget + (modSm - modTarget) * smCoef;
        vs.cutoff = cutoffSm; vs.reso = resoSm;
        const float y = voice.render (vs, bendSm, modSm) * outSm;
        outL[i] = y;
        if (outR != nullptr && outR != outL) outR[i] = y;
        scope[(size_t) w] = y; w = (w + 1) & (kScopeSize - 1);
    }
    while (ev < numEvents) handle (events[ev++], tp);
    scopeWrite.store (w, std::memory_order_release);

    uiStep.store (stepAt (tp, n - 1));
    uiGate.store (voice.gated());
    if (! (tp.hasInfo && tp.playing)) freeSamples += n;
    else freeSamples = 0;
}

void Engine::copyScope (float* dest, int count) const
{
    count = std::min (count, kScopeSize);
    const int w = scopeWrite.load (std::memory_order_acquire);
    for (int i = 0; i < count; ++i) dest[i] = scope[(size_t) ((w - count + i + kScopeSize) & (kScopeSize - 1))];
}
} // namespace bl
