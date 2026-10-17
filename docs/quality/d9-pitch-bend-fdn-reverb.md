# d9: pitch bend + FDN reverb (2026-10-17, KST)

Two remaining commercial-level gaps closed in the audio path.

## Pitch bend was a stub

pitchWheelMoved was an empty override, so the wheel did nothing. Worse,
JUCE 8's Synthesiser only forwards wheel moves to voices that are already
playing a channel; a wheel held across note-on reaches the new voice only
through startNote's fourth argument (currentPitchWheelPosition).
The bend is stored in semitones (+-2, standard range) on a 5 ms smoother and
added to the existing per-sample pitch sum, so wheel steps do not zipper and
a held wheel starts a note already bent instead of gliding for 5 ms.

Measured (ProcessorQualityTests): wheel full-up on C4 renders 293.71 Hz,
0.3 cents from D4.

## Reverb: juce::dsp::Reverb -> 8-line FDN

The stock JUCE reverb is a Freeverb comb bank at fixed 25-31 ms lengths; the
tail rings metallic and the stereo field is the weakest part of the FX chain.
Replaced by Source/DSP/FdnReverb.h: eight fixed co-prime delay lines
(21-53 ms at 44.1 kHz, scaled with sample rate) feeding back through a
normalised Hadamard matrix, per-line RT60 loop gain and a one-pole damping
filter, with slow per-line LFOs drifting each read tap +-8 samples so the tail
diffuses instead of fluttering.

Parameter semantics are preserved so sessions and automation are unchanged:
roomSize maps to decay time (0.15-6.0 s RT60, the role comb feedback already
played), damping to the in-loop low-pass (18 kHz -> 200 Hz), wetLevel/dryLevel
and freezeMode keep their meaning. Line lengths are fixed, so room-size
automation cannot pitch-shift the tail. getTailLengthSeconds moved to 8.0
to cover the longest reverb plus the 1.5 s delay.

Measured (ProcessorQualityTests): note-off tail with reverbMix 1.0 holds
0.0034 RMS against a dry render's zero; impulse at roomSize 1.0 stays finite
for 3 s, second-half energy 6.7% of first half, max |L-R| 0.183 of a 0.117
peak (decorrelated stereo).

## Evidence

- VST3 SHA-256 (build + installed): 5b19c1fca692cd7fbe1be963f654248debf3e67dfc9d7bedb63eae607a7fd328
- AU SHA-256 (build + installed):   aedc683544c7a76d6828beb56204fd944a108fe4e086ad99f1e4054c6f755f14
- Host: macOS 15.7.9, pluginval 1.0.4, auval 1.10.0
- CTest 14/14 PASS (Build-Release, 53.75 s)
- auval -v aumu Hwbl Eona: PASS
- pluginval VST3 strictness 10: SUCCESS (32 s, 55-param fuzz)
- CpuBench 48 kHz/64: solo-unison8 20.60x RT, dense16-unison8 1.39x RT
  (reverb runs on the master bus; no measurable cost change)
