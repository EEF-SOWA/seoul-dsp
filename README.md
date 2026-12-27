# SEOUL DSP

**English** | [한국어](README.ko.md)

SEOUL DSP is a three-oscillator hybrid wavetable synthesizer for macOS, built
with JUCE. The repository and CMake target use the working name
`HybridWavetable`.

This is a prototype. There is no installer or signed release.

![SEOUL DSP editor](docs/wavetable-ui.png)

## Formats and requirements

- VST3, AU, and Standalone
- macOS 12 or later, Universal 2 (`arm64` and `x86_64`)
- Stereo output, with MIDI input
- To build: Xcode command-line tools, CMake 3.22 or later, and Ninja

CI builds VST3 and Standalone on Linux to run the tests. Linux is not a supported
release platform.

## Features

- Three wavetable oscillators that morph through 16 frames of 2048 samples, with
  band-limited mip levels to reduce aliasing
- Up to 8 unison voices per oscillator, and a 128-voice synth pool
- Low-pass, high-pass, and band-pass filter with 6, 12, 18, and 24 dB/oct slopes
  and drive
- Amp and filter ADSR, two LFOs with five shapes, drift, random phase, and legato
  glide
- Delay, reverb, stereo width, and arpeggiator
- Wavetable drawing, harmonic editing, and audio-file import
- MIDI CC learn, 12 factory presets, preset files, and A/B compare
- 90 editor looks that change the presentation only, not the sound

## Controls

| Section | Controls |
| --- | --- |
| Oscillators | Wavetable position and detune for each oscillator, plus unison key track. Drag on the waveform to draw, or Shift-drag to edit harmonics. `Undo` and `Redo` apply to these edits |
| Filter | Type, slope, cutoff (20 Hz to 20 kHz), resonance, drive (-12 to +24 dB), and envelope amount |
| Output | Saturation and its quality, and output level (-60 to +6 dB) |
| Performance | Velocity sense, glide time (0 to 2 s), and analog variation |
| Env tab | Amp ADSR and filter ADSR |
| Osc tab | Level, tune (±24 semitones), unison (1 to 8), and spread for each oscillator |
| Mod tab | Rate, depth, shape, and destination (pitch, cutoff, or wavetable) for LFO 1 and 2, plus drift and random phase |
| FX tab | Delay time, feedback, and mix; reverb size, damping, and mix; stereo width |
| Arp tab | On/off, pattern (up, down, up/down, or random), rate, and gate |
| Presets and tools | Factory preset menu, save and load preset, load audio, A/B, MIDI CC learn, UI type, and editor size |

Tune and unison snap to whole numbers. Hold Shift while dragging for fine
adjustment. Values use the same text in the editor and in host automation. Pitch
bend is fixed at ±2 semitones.

## Build and test

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The first configure downloads JUCE 8.0.14. **The build copies the VST3 and AU
bundles into `~/Library/Audio/Plug-Ins/`** and replaces any earlier build there.

Format checks, after a build has installed the bundles:

```sh
pluginval --strictness-level 10 --validate "$HOME/Library/Audio/Plug-Ins/VST3/SEOUL DSP.vst3"
auval -v aumu Hwbl Eona
```

Regenerate the screenshot from the real editor:

```sh
./build/SeoulDSP_UISnapshot docs/wavetable-ui.png 1120 760
```

The audio-quality runner and its golden-file rules are described in
[docs/quality/README.md](docs/quality/README.md) (Korean).

## Validation

Checked on macOS 15, on the source state of 2026-12-27:

| Check | Result |
| --- | --- |
| Clean Release build (Ninja, Universal 2) | Pass |
| `ctest` | **Fail**, 18 of 19 pass. `InitPatch` fails: the INIT preset measures -45.9 LUFS against a target of -18 ±1 |
| pluginval 1.0.4, strictness 10, VST3 | Pass |
| `auval` | Not run on this revision |
| DAW session and listening | Not tested on this revision |

Older `auval` and host records are in `docs/quality/`. They describe earlier
binaries.

## Known limitations

- Audio import reads the formats that JUCE and macOS can decode. The file picker
  accepts every file, and the decoder decides whether it can be read.
- A preset file stores parameters, edited wavetables, and MIDI CC assignments.
  A/B snapshots are not saved.
- The `High (deprecated)` saturation quality is kept for old sessions and sounds
  the same as `Normal`.
- The filter is not a calibrated model of an analog circuit.
- No listening test or DAW session test has been done on this revision.
- Builds are not signed with an Apple Developer ID and are not notarized.

## Repository map

- `Source/`: plug-in, editor, and DSP
- `Tests/`: CTest suites
- `Tools/`: UI snapshot, CPU benchmark, and design guide generator
- `third_party/eon_dsp/`: vendored DSP headers. See
  [PROVENANCE.md](third_party/eon_dsp/PROVENANCE.md)

## License

This repository has **no `LICENSE` file yet**, so no permission to use, copy, or
redistribute the code is granted. The vendored `third_party/eon_dsp` headers also
have no license file. `PROVENANCE.md` records that one must be added before
distribution.

JUCE 8 is dual-licensed under AGPLv3 and the commercial JUCE license, so a
distributed build must follow one of them. `melatonin_inspector` is downloaded at
configure time and linked in Debug builds only.
