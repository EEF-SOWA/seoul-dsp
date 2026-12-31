# SEOUL DSP

[한국어](README.md) | **English**

SEOUL DSP (`seoul-dsp`) is a three-oscillator hybrid wavetable synthesizer for
macOS, built with JUCE. The CMake target uses the internal name
`HybridWavetable`.

![SEOUL DSP editor](docs/seoul-dsp-ui.png)

## Download

**[Download the latest release](https://github.com/EEF-SOWA/seoul-dsp/releases/latest)**

| Platform | File | Formats |
| --- | --- | --- |
| macOS (Universal 2, macOS 15 or later) | `SEOUL-DSP-macOS.zip` | VST3, AU |
| Windows x64 | `SEOUL-DSP-Windows-x64.zip` | VST3, Standalone |

See `INSTALL.txt` in the ZIP for install steps. The macOS build is ad-hoc signed and not notarized, so macOS may block it the first time. The Windows build comes from GitHub Actions and has not been tested in a DAW.

## Formats and requirements

- VST3, AU, and Standalone
- macOS 12 or later (source builds), Universal 2 (`arm64` and `x86_64`)
- Stereo output, with MIDI input
- To build: Xcode command-line tools, CMake 3.22 or later, and Ninja

CI builds VST3 and Standalone on Linux to run the tests. Linux is not a supported
release platform.

## Features

- Three wavetable oscillators that morph through 16 frames of 2048 samples, with
  band-limited mip levels to reduce aliasing
- Up to 8 unison voices per oscillator, and a 128-voice synth pool
- Low-pass, high-pass, and band-pass filter with 6, 12, 18, and 24 dB/oct slopes
  and nonlinear drive
- Amp and filter ADSR, two LFOs with five shapes, drift, random phase, legato
  glide, and analog per-voice variation
- Expressive MIDI control: pitch bend (±2 semitones), Mod Wheel (CC1: smooth
  filter cutoff expression and LFO1 vibrato), and Aftertouch (Channel Pressure
  and Polyphonic Aftertouch: smooth filter cutoff and wavetable expression)
- Delay, FDN reverb, elliptical mono-bass stereo width, and arpeggiator
- Wavetable drawing, harmonic editing, and audio-file import
- MIDI CC learn, 12 curated factory presets (`01 // INIT` calibrated to
  -18 ±1 LUFS), preset files, and A/B compare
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
bend is fixed at ±2 semitones; Mod Wheel (CC1) and Aftertouch (Channel Pressure
and Polyphonic Aftertouch) are smoothed continuously with zero modulation at 0.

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
pluginval --strictness-level 10 --validate "$HOME/Library/Audio/Plug-Ins/Components/SEOUL DSP.component"
auval -v aumu Hwbl EONA
```

Regenerate the screenshot from the real editor:

```sh
./build/SeoulDSP_UISnapshot docs/seoul-dsp-ui.png 1120 760
```

The audio-quality runner and its golden-file rules are described in
[docs/quality/README.md](docs/quality/README.md) (Korean).

## Validation

Checked on macOS 15.8.3, on the source state of 2026-12-27:

| Check | Result |
| --- | --- |
| Clean Release build (Ninja, Universal 2 `arm64` + `x86_64`) | Pass |
| `ctest` | **Pass**, 19 of 19 pass (`InitPatch`: -17.9 LUFS, peak -7.1 dBFS; `FactoryPreset`: all 12 presets pass; `ProcessorQuality`: includes CC1 Mod Wheel, Channel Pressure, and Polyphonic Aftertouch) |
| pluginval 1.0.4, strictness 10, VST3 | Pass (exit 0) |
| pluginval 1.0.4, strictness 10, AU | Pass (exit 0) |
| `auval -v aumu Hwbl EONA` | Pass (`AU VALIDATION SUCCEEDED`, exit 0) |
| `CpuBench` (Release, Normal, 24 dB/oct) | `solo-unison8`: 53.07 ms (37.7x realtime); `dense16-unison8`: 700.76 ms (2.85x realtime) |
| DAW session and listening | Not tested on this revision |

Older host records are in `docs/quality/`. They describe earlier binaries.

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
- `third_party/eon_dsp/`: vendored DSP headers (MIT License). See
  [PROVENANCE.md](third_party/eon_dsp/PROVENANCE.md) and
  [LICENSE](third_party/eon_dsp/LICENSE)

## License

SEOUL DSP is licensed under the **GNU Affero General Public License v3.0
(AGPL-3.0)**; see [LICENSE](LICENSE).

The vendored `third_party/eon_dsp` headers are licensed under the **MIT
License** (`Copyright (c) 2026 EON Audio`); see
[third_party/eon_dsp/LICENSE](third_party/eon_dsp/LICENSE).

JUCE 8 is dual-licensed under AGPLv3 and the commercial JUCE license, so
distribution under AGPL-3.0 satisfies JUCE 8's open-source terms.
`melatonin_inspector` is downloaded at configure time and linked in Debug builds
only.
