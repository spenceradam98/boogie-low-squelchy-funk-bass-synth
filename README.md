# Boogie Low

A monophonic electrofunk bass synth: squelchy, rubbery bass with slap and pluck character.

- **Accent per step:** a fast filter envelope that hits harder on accented notes. Accents come from velocity (100+), a 16-step pattern locked to the host, or both. Accented notes sweep further, decay faster, play louder and slap harder, and back-to-back accents charge up for the classic squelch.
- **Slap layer:** a thumb pop (a pitched blip that falls onto the note) plus a band-passed fret click on every new note, with its own level and tone. **Pluck** adds a quick pitch twang and transient boost.
- **Glide only on overlapping notes:** play legato and it slides (and doesn't retrigger); play detached and it jumps. Releasing the top note glides back to the one still held.
- **OCT JUMP button:** hold it while you play to jump up (or down) an octave, or latch it. In Alternate mode every other note jumps, for funk octave runs.
- Saw-to-square oscillator with pulse width, a sine or square sub, a ZDF 4-pole ladder filter with drive, ADSR amp, pitch bend and mod wheel (opens the filter), an on-screen keyboard, a scope, 16 factory presets, user presets and four UI themes.

See `docs/DESIGN.md` for how it works.

![Mothership theme](docs/screenshots/theme-mothership.png)

## Build

CI (`.github/workflows/build.yml`) builds universal macOS (11+) VST3 + AU + standalone and Windows x64 VST3 + standalone. It runs the engine tests and makes a `.pkg` and a `Setup.exe`, and on a `v*` tag or a push to main publishes both to a GitHub Release.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release            # fetches JUCE 8.0.4
# or: cmake -B build -DJUCE_DIR=/path/to/JUCE
cmake --build build --config Release
ctest --test-dir build                                # engine tests
```

macOS builds target macOS 11+ universal (Intel + Apple Silicon). No AVX2 or other `-march` flags are used: the DSP is scalar C++. Windows builds use the static runtime.

Layout: `Source/engine` is plain C++ with no JUCE (voice, filter, note handling, accent clock, presets), with tests in `tests/`. `Source/plugin` is the JUCE wrapper, the editor and the themes. `tools/Snapshot.cpp` (`-DBOOGIELOW_BUILD_SNAPSHOT=ON`) renders the screenshots and smoke-tests the processor and the built VST3.

User presets are `.blpreset` files in `~/Library/Application Support/Boogie Low/Presets` (macOS) or `%APPDATA%\Boogie Low\Presets` (Windows). The session saves every parameter, the accent pattern, the theme and the UI size.
