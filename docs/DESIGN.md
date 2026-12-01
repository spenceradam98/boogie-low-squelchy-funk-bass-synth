# Boogie Low: design

Monophonic electrofunk bass synth. JUCE 8 + CMake. VST3 + AU + Standalone (instrument).
macOS 11+ universal (scalar C++, no `-march`) and Windows x64 (static CRT).

## Signal flow

```
MIDI --> note stack (last-note priority) --> pitch (+ octave jump, glide, bend, pluck twang)
                                                  |
        saw <-> pulse (PolyBLEP) + sub (sine / square, -1 oct)
                                                  |
        ZDF 4-pole ladder (tanh input drive) <-- cutoff x 2^(filter env + accent + key track + mod wheel)
                                                  |
        x amp ADSR  +  slap layer (pop + click)  --> soft clip (drive) --> DC blocker --> output
```

## Notes, glide and the octave jump (Source/engine/Engine.cpp)

- Held notes go on a 16-deep stack; the newest one plays.
- A note that arrives while another is held is **legato**: no envelope retrigger, no slap, no accent, and the pitch glides.
  Glide is linear in semitones, so any interval takes the Glide time. Releasing the top note glides back to the newest
  note still held. A note that arrives with nothing held retriggers and jumps straight to pitch: no glide.
- **OCT JUMP** (a host parameter, so it can be automated): *Up* +12, *Down* -12 while it's on; changing it during a held
  note glides there. *Alternate* toggles +12 on every new note. The editor button is momentary unless Latch is on.

## Accents

- **Source:** Off, Velocity (100 or more), Pattern, or Both.
- **Pattern:** 16 steps of a 16th note, from the host's ppq position while it plays, or a free-running clock at the host
  tempo (120 bpm if none) when it's stopped. A note up to 1/12 of a step early counts as that step.
- An accent (scaled by the Accent knob) adds up to 2 octaves to the filter envelope's peak, shortens its decay (to at most
  90 ms + 40% of Decay), raises resonance a little, adds up to +5.6 dB and makes the slap louder. Each accent also charges
  a slow "accent capacitor" (it drains over about 1.8 s) that adds up to 1.6 more octaves, so runs of accents get wetter.

## Voice (Source/engine/Voice.h)

- Oscillators: PolyBLEP saw and pulse (DC-corrected), crossfaded by Wave. Sub one octave down, sine or band-limited square.
- Filter: zero-delay-feedback ladder (four TPT one-poles, feedback solved in closed form), tanh on the input
  with Drive scaling, passband gain compensation for resonance. Cutoff, resonance and output are smoothed per sample.
- Filter envelope: instant attack, exponential decay. Amp: linear attack, exponential decay/release, retriggers from
  the current level (no clicks on fast lines).
- **Slap:** noise through a band-pass at 1.4 to 5.6 kHz (Tone) with a 5 ms decay, plus a sine "pop" that starts at
  3x the note frequency and falls to it over ~28 ms. It sits after the filter so it stays bright at low cutoffs.
- **Pluck:** up to +7 semitones of pitch twang decaying over 30 ms and a 12 ms transient level boost.

## Tests (tests/EngineTests.cpp, 328 checks)

Parameter table; silence/sound/release; A2 measures 110 Hz within 0.3%; detached notes jump, overlapping notes glide in
the Glide time and glide back on release; legato notes get no slap; velocity and pattern accents (brighter, louder,
host-locked steps, early-note tolerance, Both/Off); octave jump Up/Down/Alternate and gliding while held; slap brightens
only the attack; 64 vs 512 sample blocks bit-identical; all 16 presets finite, bounded and audible at 44.1/48/96/192 kHz;
extreme settings bounded; CPU about 160x real time for a busy line on one core.

`tools/Snapshot.cpp` checks presets, state round trip (parameters, accent pattern, theme, scale), user preset save/load,
and loads the built VST3 like a host (instrument, 2 outputs, MIDI in, 16 programs, makes sound, editor opens).
