# The Workshop

One program with a chain of nine effects, each with its own controls and window. Standalone app and VST3 (stereo out;
mono in is copied to both sides). The effects run inside the program, so there is no plugin hosting overhead.

This is an independent design. It is not affiliated with or endorsed by any hardware or software maker.

## The effects
| Effect | What it does |
|---|---|
| The King | Dual-channel op-amp overdrive |
| Octave Fuzz | Octave-up fuzz with a full-wave rectifier |
| The Horseman | Clean-blend transparent overdrive |
| uF76 | Optical compressor with a fast-attack panel |
| The Steward | VU meter with automatic gain staging and a limiter |
| The Sculptor | IR loader with attack/decay shaping and a passive-style EQ |
| Trem~Gem | Two overlapping, panned tremolos |
| MagVibe | Optical LED/LDR vibrato and tremolo |
| Spark Exciter | Harmonic exciter |

## Using it
* **+ Add effect** adds the effect to the end of the chain (up to 16 slots; you can use the same effect more than once).
* Click a row to show that effect's own window. Each row has On/off, Up, Dn and X (remove).
* **Master** sets the final level; the meters show the output peak. **Bypass all** skips the whole chain.
* **Save rig / Load rig** store the whole chain, with every effect's settings, as a `.wrig` file. A DAW project or the
  standalone app also remembers the chain.
* Effects that sync to tempo (Trem~Gem) follow the host tempo when used as a plugin.
* The chain reports the combined latency (the oversampled effects and the Steward's limiter) to the host.

## Build
Push to GitHub. The Actions workflow builds the VST3 and standalone app for Windows, macOS and Linux with JUCE 8 and runs
a test that checks all nine effects' DSP code compiles together. The Windows run also produces
`TheWorkshop-installer` (unsigned; SmartScreen will warn).

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release

## Layout
`Source/PluginProcessor.*` and `PluginEditor.*` are the chain host. `Source/EffectFactory.*` lists the nine effects.
`Source/effects/<name>/` holds each effect exactly as it ships as a separate plugin (processor, editor, DSP).
To add a tenth effect: put its files in a new folder, add it to `EffectType`, `kInfo` and `createEffect`, and list its
two .cpp files in CMakeLists.txt. Remove the effect's own `createPluginFilter()` from its PluginProcessor.cpp.
