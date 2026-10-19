# c1: CPU headroom for tracks A/B/D (2026-10-20, KST)

Track C of `e1-features-analog-cpu-plan.md`. The gate was
CpuBench dense16-unison8 >= 2.5x RT at 48 kHz / 64 samples / Release on the
worst case patch (3 oscillators at level 1.0, unison 8/8/8, saturation 1.0,
drive +12 dB, both LFOs and drift on).

## Measured progression

| Step | dense16-unison8 |
|---|---|
| plan baseline | 1.39x |
| parameter pointer cache, 16-sample filter coefficient cadence, silent bank skip | 1.94x |
| oversampler float FIR + saturation hoists | 2.00x |
| `-ffast-math` on the three per-sample DSP sources | 2.13x |
| mip-selection interval cache | 2.41-2.48x |
| polynomial log2 in the mip crossfade | **2.68x** |

solo-unison8 went 30.9x -> 38.0x, so the gate's "not worse" side holds too.
Numbers are medians of three 2 s renders, reproduced across repeated runs
(2.681 / 2.688 / 2.679).

## What changed

- `SynthVoice`: parameter atomics resolved once in `prepare()`; filter
  coefficients stepped every 16 samples (inputs are 50 ms smoothers, and TPT
  stays stable under stepped g); oscillator banks skipped while their smoothed
  level is silent; `sin` from `FastMathApproximations` for LFO and drift.
- `WavetableOscillator`: mip selection and the four table rows cached over the
  increment interval where they stay valid, so drift no longer reruns the
  11-level scan each sample; frame-blend Hermite weights hoisted; reciprocal
  sample rate cached; the 0.35-octave crossfade uses a 4th-order log2 series
  (max mix error < 0.002) instead of libm log2.
  The cache key includes the published table pointer, so a live wavetable edit
  reaches notes that are already held (pinned by the ProcessorQualityTests
  case "a held note follows a live wavetable edit").
- `UnisonBank`: frame blend and cosine computed once per sample for all lanes.
- `SaturationStage`: bias offset is constexpr (was `std::tanh` per sample),
  ring-buffer wrap is a conditional instead of `%`.
- `Oversampling.h` (local divergence from the vendored copy, noted in the
  header): power-of-two cap with mask wrap, two-span contiguous dot product,
  float state instead of double in the FIR. Golden tests pin the output.

## Rejected by measurement

- Lane-parallel SIMD over four unison lanes (`juce::dsp::SIMDRegister`):
  gathers through scalar stores cost more than the vector math saved,
  2.13x -> 1.79x. Reverted; the scalar contiguous read stays.
- Blending the four taps across frames/mips before the Hermite pass: the old
  path already runs two Hermites when the mip mix is zero, so the rewrite was
  slower (1.99x).

## Gates on the final binary

- CTest 14/14 (golden comparator, alias, THD, resonance, factory preset).
- auval: PASS.
- pluginval strictness 10: SUCCESS.
- VST3 `859e51f1dc93393058e825e5fca09012f5e093be7e8462934470e861fd01f283`,
  AU `7afcf511819c280cd82eb824ee03c6babc68a256522a5f58fcd2d82c88286d3f`.
- macOS 15.7.9, Apple M1 Ultra. DAW load and listening remain a separate gate.

## Note for later tracks

`tanhF1`'s `log1p` is now the largest single libm cost (about 6.5% of the
audio path). It was left alone because the vendored ADAA precision contract
backs the harmonic floors measured in c2.

