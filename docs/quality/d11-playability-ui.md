# d11: performance controls in the editor (Track D, 2026-10-20 KST)

Track D of `e1-features-analog-cpu-plan.md` wires the Track A/B parameters
into the editor. The repo convention of separating UI from DSP commits is
kept: the DSP behaviour landed in 034ce5c.

## Layout

The knob row grew from 13 to 16 cells in the stack, twin, stage and grid
skeletons, adding Velocity, Glide and Analog after Output. The two side rails
(sidecar and rail) use two rows of eight instead, because their knob rail is
narrower than the window.

The filter/LFO combo column now stacks four rows: filter type, slope, LFO 1
shape, LFO 2 shape. Item text is prefixed "L1"/"L2" so the two shape combos
are distinguishable without extra labels; tooltips keep the full names.

Knob names were shortened to fit the 56 px cells at the 1120 px minimum width
("Osc 1", "Detune 1" instead of "Osc 1 Wavetable"). Every knob keeps a label;
values stay hidden at rest like the rest of the panel.

## Visual evidence

SeoulDSP_UISnapshot at 1120x760 for one type per skeleton:

- `/tmp/ui_t0c.png` stack (type 0)
- `/tmp/ui_t40.png` twin (type 40)
- `/tmp/ui_t35.png` rail (type 35)
- `/tmp/ui_t45.png` stage (type 45)
- `/tmp/ui_t50.png` sidecar (type 50)
- `/tmp/ui_t55.png` grid (type 55)

All sixteen knobs and four combos are inside the window and non-overlapping
in the stack, twin and both side layouts. Two pre-existing layout issues remain
and are unchanged by this commit: the stage skeleton draws its knob value row
against the envelope title, and the grid skeleton's right column now runs past
the wave panel (it was already the densest column). Both are candidates for a
dedicated layout pass.

## Gates on the final binary

- CTest 14/14.
- auval PASS; pluginval strictness 10 SUCCESS.
- VST3 `646c54ca8e7834ad114806fe5a79a44236cc4260991a7c8673ba2372c903b0c7`,
  AU `6a0ca1c686ab70ae86eca87fe4fabc6a61efe3e1bcc71a8c323d14e6dfa11907`.
- DAW insertion and a listening pass remain separate gates.

