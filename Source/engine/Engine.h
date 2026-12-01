// Boogie Low engine: plain C++, no JUCE. One monophonic bass voice with last-note priority,
// glide only between overlapping notes, a 16-step accent pattern locked to the host, and
// the octave-jump button.
#pragma once

#include "Voice.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace bl
{
struct Transport
{
    bool hasInfo = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
};

struct MidiEvent
{
    enum Type { NoteOn, NoteOff, Bend, ModWheel, AllOff };
    int offset = 0;        // sample position inside the block
    Type type = NoteOn;
    int note = 0;
    float value = 0;       // velocity 0..1, bend -1..1, mod 0..1
};

constexpr int kSteps = 16;
constexpr int kScopeSize = 2048;

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void setParam (int index, float value) { if (index >= 0 && index < NumParams) values[(size_t) index] = value; }
    float param (int index) const { return values[(size_t) index]; }

    void setAccentMask (uint16_t m) { accentMask.store (m); }
    uint16_t getAccentMask() const { return accentMask.load(); }

    // Renders n samples. Events must be sorted by offset.
    void process (float* outL, float* outR, int n, const Transport&, const MidiEvent* events, int numEvents);

    // ---- read by the UI
    int currentStep() const { return uiStep.load(); }            // -1 when there's no clock
    bool noteSounding() const { return uiGate.load(); }
    bool lastNoteAccented() const { return uiAccent.load(); }
    int lastNote() const { return uiNote.load(); }
    void copyScope (float* dest, int count) const;               // newest `count` samples

    // ---- used by tests
    double voicePitch() const { return voice.currentPitch(); }
    bool accentAt (const Transport&, int sampleOffset, float velocity) const;
    int stepAt (const Transport&, int sampleOffset) const;

private:
    void handle (const MidiEvent&, const Transport&);
    void settingsFromParams();
    int jumpOffset (bool forNewNote);
    double targetNote() const;

    double fs = 48000.0;
    std::array<float, NumParams> values {};
    std::atomic<uint16_t> accentMask { 0x9292 };
    VoiceSettings vs;
    BassVoice voice;

    // smoothed controls
    float cutoffSm = 220, resoSm = 0.55f, outSm = 1, bendSm = 0, modSm = 0;
    float bendTarget = 0, modTarget = 0, smCoef = 0;

    // note stack (last-note priority)
    std::array<int, 16> held {};
    std::array<int, 16> heldJump {};
    int numHeld = 0;
    int alternate = 0;
    float lastJumpParam = 0;

    double freeSamples = 0;   // free-running clock when the host isn't playing

    std::array<float, kScopeSize> scope {};
    std::atomic<int> scopeWrite { 0 };
    std::atomic<int> uiStep { -1 }, uiNote { -1 };
    std::atomic<bool> uiGate { false }, uiAccent { false };
};
} // namespace bl
