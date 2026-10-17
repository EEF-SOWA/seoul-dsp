# e1: playability features, analog character, CPU headroom plan

Drafted 2026-10-17 (KST). Three tracks ordered by risk: CPU first (frees the
headroom the other tracks spend), then params/features, then analog colour.
Every track keeps the same gates: CTest, CpuBench, auval, pluginval, and a
docs/quality evidence note. No work starts until the current uncommitted
tree (d9 + gates) lands as its own commit so each diff stays reviewable.

## Invariants

- New parameters are APPENDED at the end of makeLayout() only. Inserting
  anywhere else shifts parameter indices and breaks host automation in saved
  sessions. Old sessions restore new params at their defaults.
- Defaults must render the current sound: velocitySense=1.0, glideTime=0,
  lfoShape=Sine, analog=0.0. That keeps golden fixtures and the default
  patch bit-identical, so a regression shows up in the diff not in a
  re-voiced default.
- stateSchemaVersion stays 3; APVTS fills unknown params with defaults.
- Param IDs, ranges, and stored values never move once shipped.

## Track C - CPU headroom (do first)

Measured today (48 kHz, 64 samples, Release): dense16-unison8 = 1.39x RT.
That is the only number that gates every other track; target >= 2.5x.

1. Cache parameter pointers per voice. renderNextBlock calls
   getRawParameterValue ~30x per block per active voice; each call walks the
   APVTS map. Capture std::atomic<float>* once in prepare(). Small but free.
   Files: SynthVoice.h/cpp.
2. Filter coefficient cadence. SlopeFilter::setParams runs tan()+pow()+tanh()
   per sample per voice, and filterEnvelopeCutoff adds exp2(). The inputs are
   50 ms smoothers; recompute every 16 samples (0.33 ms) and keep g stepped -
   TPT stays stable under stepped g and the step rate is ~3 kHz. Files:
   SynthVoice.cpp inner loop.
3. Skip silent oscillator banks. When both current and target osc level are
   < 1e-5, skip processStereo. Phase freezes while silent and restarts stale
   under a 50 ms gain ramp - inaudible. Files: SynthVoice.cpp.
4. Decide the voice pool by measurement, not by feel: keep 128 if CpuBench
   still clears 2.5x after 1-3, else 64. The pool is pre-allocated, so this
   only caps the worst case.
5. Deferred: SIMD-gathered table reads. The Hermite reads are the remaining
   hot loop but a gather rewrite is not the next cheapest win.

Gate: CpuBench dense16-unison8 >= 2.5x RT, solo-unison8 not worse than today.

## Track A - playability params

Appended in this order (IDs fixed once landed):

1. velocitySense (0..1, default 1.0): level = (1 - s) + s * velocity.
   Current behaviour is s = 1, so existing sessions render identically.
   ~5 lines in startNote; test: sense 0 renders identical output for
   velocity 0.3 and 1.0.
2. lfo1Shape / lfo2Shape (choice: Sine, Triangle, Saw, Square, S&H;
   default Sine). Shape is a pure function of phase; S&H quantizes per
   cycle using the existing per-voice RealtimeRandom so a note replays
   identically. Shape switches take effect on the next cycle boundary to
   avoid a mid-block step. ~40 lines; test: each shape produces a
   measurably different wavetable-position or pitch trajectory, and S&H
   repeats deterministically for a fixed seed.
3. glideTime (0.001..2 s, skewed, default 0). Legato semantics, not
   always-on: the processor tracks held-note count and last-note Hz in its
   existing per-block midi scan and shares them with voices via a small
   struct of atomics. A note-on while another note is held glides from
   lastHz in semitone space through a one-pole whose time constant is
   glideTime; otherwise the note starts in tune. ~60 lines across
   PluginProcessor.h/cpp + SynthVoice.h/cpp.
   Test: two overlapping notes at a fifth apart show a continuous
   fundamental ramp into the new note (no jump > N cents between adjacent
   windows); glideTime 0 renders identical to today.

## Track B - analog character

One knob, appended after Track A: analog (0..1, default 0.0).

1. Per-voice static variance: a fixed per-voice pitch offset of +-4 cents *
   analog, drawn from the voice's seeded RealtimeRandom at construction, so
   every voice sits slightly off the others - the source of the "width" in
   analog polys. Per-voice detune and wavetable-position micro-offsets can
   ride the same draw if the pitch offset alone measures too subtle.
2. Aperiodic drift: replace the single sine drift LFO with a sum of three
   incommensurate sines (rate x 0.5, x 1.0, x 1.618) so the wander stops
   sounding like a slow vibrato. No RNG on the audio thread; two extra
   sin() calls per sample.
3. Deliberately skipped: VCA soft-clip (the saturation stage already owns
   that), envelope re-curving (JUCE ADSR is already exponential), per-lane
   unison drift (measure the cheap version first).

Gate: analog = 0 renders bit-identical to the track-A binary (pins every
existing golden fixture); analog = 1 shows measurable per-voice pitch spread
and non-periodic drift in the recorded metrics.

## Track D - UI wiring (separate gate, per repo convention)

New controls land on the existing modulation/expressiveness section:
velocitySense + glideTime knobs, two LFO shape combos, analog knob. Standard
APVTS attachments (SliderAttachment/ComboBoxAttachment), matching the
CyberpunkLookAndFeel skin. UiSnapshot tool captures before/after for the
visual gate; UI changes never ride along with DSP commits.

## Order and effort

    commit d9 tree
    -> Track C (day 1, ~120 lines + bench)
    -> Track A (day 2, ~110 lines + tests)
    -> Track B (day 3, ~80 lines + tests)
    -> Track D UI + host/UI/listening gates

Gates to re-run at each track boundary: ctest -j4, CpuBench, and after the
final binary lands: auval, pluginval s10, REAPER/Ableton insertion, then the
SQ-6 listening matrix with the new default patch.
