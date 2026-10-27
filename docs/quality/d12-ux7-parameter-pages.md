# d12: UX-7 parameter pages, unit readouts and dial-angle fix

Date: 2026-10-23 (KST)
Scope: editor and parameter display text. No DSP, parameter id, range, default
or state-schema change; stored sessions and presets load unchanged.

## Problem

The commercial-readiness review found 33 of the 61 parameters had no control in
the editor: per-oscillator level/tune/unison/spread, LFO rate/depth/destination,
delay, reverb, arpeggiator, drift, random phase, width and saturation quality.
LFO depth, delay/reverb mix and the arpeggiator default to off, so those
features could not be switched on from the GUI at all. Knob readouts printed
raw seven-decimal numbers without units (`12000.0000000`, `-6.0000005`).

## Changes

- **Pages.** The lower panel is a tabbed page area: Env (the eight envelope
  knobs, unchanged), Osc (level, tune, unison, spread x 3), Mod (LFO 1/2 rate
  and depth, drift rate/depth, random phase; shape and destination combos in a
  strip), FX (delay time/feedback/mix, reverb size/damping/mix, width) and Arp
  (on/off, pattern, rate, gate). Saturation quality joins the filter combo
  column; the LFO shape combos moved to the Mod page. Pages lay out into the
  area every skeleton already reserved for the envelopes, so all 30 layouts
  get them.
- **Units.** Float parameters carry string conversions (Hz/kHz, dB, ms/s, st,
  ct, %, signed %). The editor readout and the host automation lane use the
  same text. Parsers accept the printed text. Unison prints the voice count
  SynthVoice uses (`juce::roundToInt`).
- **Pitch entry.** Tune and unison drags snap to whole semitones/voices; Shift
  or Alt gives continuous fine adjustment.
- **Layout defects fixed on the way.** Panels are painted from the laid-out
  geometry instead of stack-layout constants; the page header no longer sits on
  the knob value row (stack/twin/stage); the stage skeleton's page area grew
  from about 44 px to at least 150 px; the filter header starts over the cutoff
  knob; the first three knobs are labelled Pos 1-3 (they are wavetable
  positions).
- **Dial drawing (pre-existing bugs).** The ONYX PRISM needle transform rotated
  about the dial centre and then translated again, so the needle only landed on
  the dial at 12 o'clock. Every dial point (pointer, jewel, dot ring, tick skirt,
  arc gradient) used `(cos a, sin a)` while JUCE angles run clockwise from
  12 o'clock, so the value dot sat a quarter turn clockwise of the value arc in
  every skin. Both now use `(sin a, -cos a)`.
- Toggled buttons (page tabs, Values, Arp) show their on state.

## Gates

- CTest 16/16 (Debug), with new ProcessorSmoke assertions:
  - every APVTS parameter has an editor control (component id = parameter id);
  - for all 30 layout types x {1120x760, 1800x1140} x 5 pages, every page
    control is inside the editor, at least 50x60 px for knobs, and overlaps no
    other visible control;
  - every float parameter's text parses back within 4 % of its range (exact
    voice count for unison).
- pluginval 1.0.4 strictness 10 on the Debug VST3: SUCCESS. Log:
  `Build/host-validation-ux7/pluginval-vst3.log`. Its 5 JUCE assertions
  (`juce_AudioProcessor.cpp:451` x1, `juce_audio_plugin_client_VST3.cpp:3747` x4)
  match the Debug-only set recorded in p3-pluginval-auval-notes.md.
- `auval -v aumu Hwbl Eona`: AU VALIDATION SUCCEEDED. Log:
  `Build/host-validation-ux7/auval.log`.
- UiSnapshot renders reviewed: stack pages 0-4, Osc page on types 35/40/45/50/55
  (`SeoulDSP_UISnapshot <png> <w> <h> <type> <page>`).

## Follow-up: page cells on a tall window

The first pass capped page cells at 220 px and centred the grid. At
1800x1140 the label, dial and value still spread across the cell and the row
floated below the page header. Cells now cap at 140 px, the height of the knob
band above the page area, and the grid starts at the page top. Checked with
UiSnapshot pages 0-4 on types 0 and 35 at 1120x760 and 1800x1140, plus the Osc
page on types 30, 60 and 85 at 1800x1140.

Gates re-run on the final Debug binary:

- CTest 16/16 (259 s), including the layout bounds and overlap assertions.
- `auval -v aumu Hwbl EEFL`: PASS. pluginval 1.0.4 strictness 10: SUCCESS
  (`Build/host-validation-ux7/pluginval-vst3-layout.log`).
- Release CpuBench, 48 kHz / 64 samples, Apple M1 Ultra: dense16-unison8
  2.73-2.76x RT, solo-unison8 38.1-38.5x RT (medians of three 2 s renders).
  Only layout code changed; this confirms the audio gate still holds.
- Installed Debug VST3 sha256 `5c706ae3dca8de96d609d01c1dc7856fcdec9bb03842f496d5992cd06e0e8a6a`,
  AU sha256 `796f8f75ee8ae7da9df20dae23e56317d4c9c77cf69312ff60cfcc9f0d3a4c92`.
  macOS 15.7.9.

## Limits

- The active page is not saved with the session; the editor opens on Env.
- No Release rebuild of the plugin, DAW insertion or listening pass was done
  for this change; only the Release CpuBench target was built.
- The installed AU/VST3 in ~/Library are the Debug build of this tree
  (COPY_PLUGIN_AFTER_BUILD); rebuild Release before host or listening tests.
