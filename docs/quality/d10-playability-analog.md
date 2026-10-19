# d10: playability + analog character (tracks A and B, 2026-10-20 KST)

Tracks A and B of `e1-features-analog-cpu-plan.md`. Four parameters are
appended after `arpPattern` so stored sessions keep every earlier index;
`stateSchemaVersion` stays 3 because APVTS fills unknown ids with defaults.

## Appended parameters

| id | range | default | meaning |
|---|---|---|---|
| velocitySense | 0..1 | 1 | level = (1 - s) + s * velocity |
| lfo1Shape | choice | Sine | Sine, Triangle, Saw, Square, S&H |
| lfo2Shape | choice | Sine | same list |
| glideTime | 0..2 s, skew 0.2 | 0 | legato glide time constant |
| analog | 0..1 | 0 | per-voice pitch variance + aperiodic drift |

The plan listed glideTime as 0.001..2 s with a default of 0, which is outside
that range; the floor moved to 0 so "off" is representable and stays the
default. Analog was planned as a Track B parameter and is included here
because both tracks share the same voice path.

## Behaviour

Velocity sense 1 is the historical mapping, so every existing session renders
unchanged. Sense 0 is flat across velocity.

LFO shapes are pure functions of phase. A requested shape change applies on
the next cycle boundary, so modulation never steps mid-cycle. S&H draws one
value per cycle from the voice's seeded RealtimeRandom, which makes a render
reproducible for a fixed fixture seed.

Glide is legato-only: the processor marks a note-on that arrives while another
note is held (only the first such note per block, so a chord struck together
does not smear), shares that pitch through an atomic, and the starting voice
runs a one-pole ratio toward 1. glideTime 0 leaves the ratio at exactly 1.

Analog draws a fixed per-voice pitch offset of +-4 cents from a separate RNG
stream, so the note-shape/random-phase sequence is untouched. Drift becomes a
sum of three incommensurate sines (rate x1, x1.618, x0.5) scaled to the same
depth; analog 0 keeps the single-sine path bit-identical.

## Measured (ProcessorQualityTests)

- velocitySense 0: max difference between velocity 1.0 and 0.3 renders is
  0.000000; with sense 1 the difference is 0.309.
- LFO shapes vs sine: max diff 0.0256 (triangle), 0.0359 (saw), 0.0761
  (square), 0.0499 (S&H); two S&H renders with the same seed are identical.
- Legato glide, 20 ms after a G4 note-on over a held C4: 265.9 Hz with
  glideTime 0.25 s, 392.4 Hz with glideTime 0 (target G4).
- Analog across four fixture seeds: per-voice offsets -1.15..+2.20 cents,
  every voice within 5.5 cents; analog drift renders finite.

## Gates

- CTest 14/14 (all defaults, so the golden comparator still pins the old
  render).
- CpuBench dense16-unison8 2.66x (Track C baseline commit measured 2.68x; the
  wrap checks and glide multiply cost about 1%).
- UI wiring and the visual gate are recorded separately with the editor
  commit.

## Known limits

- Two or more note-ons in the same block never glide: one atomic carries the
  source pitch, so an ambiguous block starts in tune instead of borrowing a
  neighbour's pitch. Pinned by the ProcessorQualityTests case "two note-ons in
  one block do not borrow a glide".
- All-notes-off and all-sound-off clear the held-note count, so a host panic
  cannot leave a glide source behind.
- Shape switching is heard only when the LFO completes a cycle; at 0.05 Hz
  that can take 20 seconds.
- Analog pitch variance is static per voice slot, not per note instance.

