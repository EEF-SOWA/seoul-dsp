#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <Dsp/RtGuard.h>
#include <array>
#include <cmath>
#include <cstdint>

namespace
{
    constexpr std::array<const char*, 16> midiLearnIDs {
        "osc1Pos", "osc2Pos", "osc3Pos", "cutoff", "resonance",
        "filterDrive", "saturation", "output", "ampAttack", "ampDecay",
        "ampSustain", "ampRelease", "filterAttack", "filterDecay",
        "filterSustain", "filterRelease" };
    constexpr int wavetableStateVersion = 1;
    constexpr int factoryPresetCount = 12;

    std::uint32_t splitMix32 (std::uint32_t value) noexcept
    {
        value += 0x9e3779b9u;
        value = (value ^ (value >> 16)) * 0x85ebca6bu;
        value = (value ^ (value >> 13)) * 0xc2b2ae35u;
        value ^= value >> 16;
        return value != 0u ? value : 1u;
    }

    struct FactoryPreset
    {
        float osc1Pos = 0.0f, osc2Pos = 0.0f, osc3Pos = 0.0f;
        float osc1Level = 0.75f, osc2Level = 0.75f, osc3Level = 0.75f;
        float osc1Tune = 0.0f, osc2Tune = 7.0f, osc3Tune = -7.0f;
        int filterType = 0, filterSlope = 0;
        float cutoff = 12000.0f, resonance = 0.25f, filterDrive = 0.0f;
        float saturation = 0.15f, output = -6.0f;
        float ampAttack = 0.01f, ampDecay = 0.25f, ampSustain = 0.8f, ampRelease = 0.35f;
        float filterAttack = 0.01f, filterDecay = 0.25f, filterSustain = 0.8f, filterRelease = 0.35f;
    };

    // Output headroom is set per preset, not globally. A resonant filter puts a
    // peak at its corner, so the high-Q entries need more output attenuation than
    // a closed one: the first draft of this bank left NIGHT DRIVE at -0.01 dBFS
    // and CIRCUIT BASS at -0.84 dBFS, both pinned against the output ceiling, so
    // the ceiling was doing the level work instead of the patch. Those three
    // entries now sit 6 to 13 dB lower.
    //
    // Resonance is stored as the host parameter and interpreted by
    // SeoulDSPQuality::filterResonanceQ, which maps 0.1..1.0 onto Q 0.5..20 on
    // an exponential curve. The values below are therefore chosen as Q targets
    // and converted back to knob positions, rather than guessed. See
    // docs/quality/c5-filter-resonance-range.md.
    float knobForQ (float q) noexcept
    {
        // Inverse of Q = 0.5 * 40^travel over the 0.1..1.0 knob range.
        return 0.1f + 0.9f * (std::log (q / 0.5f) / std::log (40.0f));
    }

    const std::array<FactoryPreset, factoryPresetCount>& getFactoryPresets()
    {
        // Curated by hand. These were ten fixed-seed random patches whose names
        // promised a character the numbers did not deliver -- "ACID VECTOR"
        // shipped whatever the generator produced. Each entry below is now a
        // designed patch that matches its name, and the names say what they are.
        //
        // Position notes, from the bank built in
        // docs/quality/d2-spectral-tilt-bank.md: frame 0 is round (harmonic
        // exponent 2.6), frame 7 is sawtooth-like (1.44), frame 15 is bright and
        // even-weighted (0.70, even partials +60%). So a low position is a warm
        // body and a high one is a bright lead, which is how the names below use
        // them.
        static const std::array<FactoryPreset, factoryPresetCount> presets {{
            // 1. INIT - the patch a new instance opens with, and the one the
            // quality gate measures. Deliberately plain: one oscillator, no
            // detune, no sub, filter wide open and only just past critical
            // damping, honest volume. A synth is judged first on what it does
            // with nothing chosen, so this has to be a clean reference rather
            // than a personality.
            //
            // Position 0.6667 is frame 10 of 15 (rolloff exponent 1.066, the
            // closest the bank gets to 1/h while still low). The bank is a
            // deliberate round-to-bright sweep and no frame is a true sawtooth:
            // evenBias reaches 1.0 only at frame 0, where the rolloff is 2.6.
            // Canonical saw/square shapes need their own bank, which is recorded
            // as a Phase 2 item rather than smuggled in by bending this curve -
            // every existing preset is voiced against the current sweep.
            //
            // Cutoff 20 kHz with Q 0.707 means the filter is transparent at
            // this pitch: what the gate measures is the oscillator, not a
            // filter corner. Saturation 0 and drive 0 keep the harmonic series
            // untouched for the same reason. Output +4.0 dB compensates for the
            // remaining single-oscillator voice headroom (-15.6 dB) so one held
            // C4 lands at -18 +/- 1 LUFS with a single-note peak around -7.1 dBFS
            // (OutputSafety's soft knee protects dense chords from clipping).
            { /*osc1Pos*/ 0.6667f, /*osc2Pos*/ 0.0f, /*osc3Pos*/ 0.0f,
              /*osc1Level*/ 1.0f, /*osc2Level*/ 0.0f, /*osc3Level*/ 0.0f,
              /*osc1Tune*/ 0.0f, /*osc2Tune*/ 0.0f, /*osc3Tune*/ 0.0f,
              /*filterType*/ 0, /*filterSlope*/ 3,
              /*cutoff*/ 20000.0f, /*resonance*/ knobForQ (0.707f), /*filterDrive*/ 0.0f,
              /*saturation*/ 0.0f, /*output*/ 4.0f,
              /*ampAttack*/ 0.005f, /*ampDecay*/ 0.0f, /*ampSustain*/ 1.0f, /*ampRelease*/ 0.05f,
              /*filterAttack*/ 0.005f, /*filterDecay*/ 0.0f, /*filterSustain*/ 1.0f, /*filterRelease*/ 0.05f },

            // 2. NEON PULSE - the bright lead that names the instrument. Bright
            // position, 24 dB/oct opening, resonant but controlled, medium drive.
            { /*osc1Pos*/ 0.78f, /*osc2Pos*/ 0.52f, /*osc3Pos*/ 0.31f,
              /*osc1Level*/ 1.0f, /*osc2Level*/ 0.42f, /*osc3Level*/ 0.18f,
              /*osc1Tune*/ 0.0f, /*osc2Tune*/ 7.0f, /*osc3Tune*/ -12.0f,
              /*filterType*/ 0, /*filterSlope*/ 3,
              /*cutoff*/ 3200.0f, /*resonance*/ knobForQ (2.6f), /*filterDrive*/ 4.0f,
              /*saturation*/ 0.30f, /*output*/ -8.0f,
              /*ampAttack*/ 0.006f, /*ampDecay*/ 0.32f, /*ampSustain*/ 0.72f, /*ampRelease*/ 0.28f,
              /*filterAttack*/ 0.004f, /*filterDecay*/ 0.30f, /*filterSustain*/ 0.34f, /*filterRelease*/ 0.30f },

            // 3. CHROME PLUCK - short, metallic, bright. The envelope is the
            // instrument here: fast attack, no sustain, so it reads as struck.
            { 0.88f, 0.64f, 0.40f,
              1.0f, 0.30f, 0.12f,
              0.0f, 12.0f, -5.0f,
              0, 3,
              5200.0f, knobForQ (4.5f), 9.0f,
              0.42f, -10.0f,
              0.002f, 0.14f, 0.10f, 0.22f,
              0.002f, 0.10f, 0.06f, 0.18f },

            // 4. VOID GLASS - the softest entry. Round position, slow everything,
            // almost no drive: a wide soft pad that sits under everything.
            { 0.06f, 0.18f, 0.10f,
              0.85f, 0.55f, 0.40f,
              0.0f, 7.0f, -7.0f,
              0, 2,
              900.0f, knobForQ (0.7f), 0.0f,
              0.10f, -12.0f,
              0.85f, 2.20f, 0.85f, 2.60f,
              0.70f, 1.80f, 0.45f, 2.40f },

            // 5. LASER PAD - bright and glassy but sustained. Saw position, open
            // filter, slow swell: the wide bright counterpart to VOID GLASS.
            { 0.72f, 0.84f, 0.60f,
              0.80f, 0.62f, 0.45f,
              0.0f, 12.0f, 3.0f,
              0, 2,
              2400.0f, knobForQ (1.1f), 2.0f,
              0.18f, -11.0f,
              0.60f, 1.60f, 0.78f, 1.90f,
              0.90f, 1.40f, 0.55f, 1.70f },

            // 6. ACID VECTOR - the one that has to earn its name. Round
            // position for a hollow saw, high resonance, 18 dB/oct, envelope on
            // the filter hard: a resonant bass line that opens as it decays.
            { 0.22f, 0.34f, 0.14f,
              1.0f, 0.55f, 0.20f,
              0.0f, 0.0f, -12.0f,
              0, 2,
              260.0f, knobForQ (9.0f), 14.0f,
              0.55f, -15.0f,
              0.004f, 0.30f, 0.35f, 0.18f,
              0.003f, 0.22f, 0.08f, 0.16f },

            // 7. NIGHT DRIVE - overdriven and dark. Closed low-pass, heavy
            // drive, fast: a distorted lead that stays focused.
            { 0.34f, 0.48f, 0.26f,
              1.0f, 0.48f, 0.22f,
              0.0f, -5.0f, 7.0f,
              0, 3,
              1400.0f, knobForQ (2.0f), 19.0f,
              0.68f, -16.0f,
              0.004f, 0.24f, 0.68f, 0.26f,
              0.006f, 0.26f, 0.30f, 0.24f },

            // 8. STATIC BLOOM - filtered noise-like pad. Bright position, strong
            // low-pass, slow everything, wide: the sound of a system waking up.
            { 0.66f, 0.74f, 0.58f,
              0.75f, 0.58f, 0.42f,
              0.0f, 7.0f, -7.0f,
              0, 1,
              1400.0f, knobForQ (1.6f), 3.0f,
              0.14f, -12.0f,
              1.20f, 3.00f, 0.90f, 3.20f,
              1.60f, 2.60f, 0.40f, 2.80f },

            // 9. GHOST FM - hollow, tonal, low. Round position, detuned stack,
            // band-pass to leave a formant: an electric-piano-adjacent tone.
            { 0.30f, 0.38f, 0.26f,
              0.90f, 0.66f, 0.50f,
              0.0f, 3.0f, -3.0f,
              2, 1,
              1100.0f, knobForQ (2.2f), 1.0f,
              0.16f, -11.0f,
              0.010f, 0.90f, 0.40f, 0.90f,
              0.020f, 0.70f, 0.25f, 0.80f },

            // 10. CIRCUIT BASS - the deep one. Very low cutoff, high resonance so
            // the sub harmonics ring, short decay: a tuned bass, not a boom.
            { 0.16f, 0.24f, 0.12f,
              1.0f, 0.40f, 0.15f,
              0.0f, 0.0f, 0.0f,
              0, 3,
              150.0f, knobForQ (4.0f), 8.0f,
              0.38f, -13.0f,
              0.003f, 0.26f, 0.45f, 0.16f,
              0.002f, 0.18f, 0.10f, 0.14f },

            // 11. QUANTUM AIR - the brightest, most resonant entry. Top of the
            // bank, full resonance travel, no drive: a pure resonant sweep.
            { 1.00f, 0.86f, 0.68f,
              0.70f, 0.50f, 0.35f,
              0.0f, 12.0f, 7.0f,
              0, 3,
              7000.0f, knobForQ (16.0f), 0.0f,
              0.08f, -13.0f,
              0.30f, 1.40f, 0.82f, 1.80f,
              0.50f, 1.20f, 0.50f, 1.60f },


            // 12. FIFTHS - the historical default state, preserved. Root plus
            // fifth up and fifth down, unison pitch, 24 dB/oct.
            { 0.0f, 0.35f, 0.67f,
              0.75f, 0.75f, 0.75f,
              0.0f, 7.0f, -7.0f,
              0, 3,
              12000.0f, knobForQ (0.9f), 0.0f,
              0.15f, -6.0f,
              0.01f, 0.25f, 0.80f, 0.35f,
              0.01f, 0.25f, 0.80f, 0.35f }
        }};
        return presets;
    }
}

// Display text for the float parameters. The editor's knob readouts and the
// host's automation lanes both call getText(), so one formatter per unit gives
// "12.0 kHz", "-6.0 dB" or "250 ms" everywhere instead of the seven-decimal raw
// number JUCE prints for a continuous (interval 0) range. Each parser accepts
// what its formatter prints, so typed values round-trip. Text only: stored
// values, ranges and automation behaviour are unchanged.
namespace
{
namespace parametertext
{
float rounded (float value, int decimals)
{
    const float scale = std::pow (10.0f, (float) decimals);
    const float r = std::round (value * scale) / scale;
    return r == 0.0f ? 0.0f : r; // never print "-0.0"
}

juce::String fixed (float value, int decimals) { return juce::String (rounded (value, decimals), decimals); }

juce::String signedFixed (float value, int decimals)
{
    const float r = rounded (value, decimals);
    return juce::String (r > 0.0f ? "+" : "") + juce::String (r, decimals);
}

float number (const juce::String& text) { return text.trim().getFloatValue(); }

juce::AudioParameterFloatAttributes make (std::function<juce::String (float)> toText,
                                          std::function<float (const juce::String&)> fromText)
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([toText] (float value, int) { return toText (value); })
        .withValueFromStringFunction (std::move (fromText));
}

juce::String timeText (float seconds)
{
    return seconds < 1.0f ? fixed (seconds * 1000.0f, seconds < 0.01f ? 1 : 0) + " ms"
                          : fixed (seconds, 2) + " s";
}

float timeValue (const juce::String& text)
{
    const float n = number (text);
    return text.containsIgnoreCase ("ms") ? n / 1000.0f : n;
}

juce::AudioParameterFloatAttributes glide()
{
    return make ([] (float v) { return v < 0.0005f ? juce::String ("Off") : timeText (v); },
                 [] (const juce::String& t) { return t.trim().equalsIgnoreCase ("off") ? 0.0f : timeValue (t); });
}

juce::AudioParameterFloatAttributes forID (const juce::String& id)
{
    const auto percent = [] (float v) { return fixed (v * 100.0f, 0) + "%"; };
    const auto fromPercent = [] (const juce::String& t) { return number (t) / 100.0f; };
    if (id.endsWith ("Pos") || id.endsWith ("Level") || id.endsWith ("Spread") || id.endsWith ("Depth")
        || id.endsWith ("Mix") || id.endsWith ("Sustain") || id == "resonance" || id == "saturation"
        || id == "delayFeedback" || id == "reverbSize" || id == "reverbDamping" || id == "masterWidth"
        || id == "arpGate" || id == "randomPhase" || id == "velocitySense" || id == "analog")
        return make (percent, fromPercent);
    if (id == "filterEnvAmount" || id == "unisonKeyTrack")
        return make ([] (float v) { return signedFixed (v * 100.0f, 0) + "%"; }, fromPercent);
    if (id.endsWith ("Tune"))
        return make ([] (float v) { return signedFixed (v, 2) + " st"; }, number);
    if (id.endsWith ("Unison"))
        return make ([] (float v) { return juce::String (juce::roundToInt (v)); }, number);
    if (id.endsWith ("Detune"))
        return make ([] (float v) { return fixed (v, 1) + " ct"; }, number);
    if (id == "cutoff")
        return make ([] (float v)
                     {
                         return v < 1000.0f ? fixed (v, v < 100.0f ? 1 : 0) + " Hz"
                                            : fixed (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz";
                     },
                     [] (const juce::String& t)
                     {
                         const float n = number (t);
                         return t.containsIgnoreCase ("k") ? n * 1000.0f : n;
                     });
    if (id == "filterDrive" || id == "output")
        return make ([] (float v) { return fixed (v, 1) + " dB"; }, number);
    if (id.endsWith ("Attack") || id.endsWith ("Decay") || id.endsWith ("Release") || id == "delayTime")
        return make (timeText, timeValue);
    if (id.endsWith ("Rate")) // lfo1Rate, lfo2Rate, driftRate, arpRate (steps per second)
        return make ([] (float v) { return fixed (v, v < 10.0f ? 2 : 1) + " Hz"; }, number);
    return {};
}
} // namespace parametertext
} // namespace

static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    using P = juce::AudioParameterFloat; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    // JUCE's AudioParameterFloat(id, name, min, max, default) constructor
    // forwards to NormalisableRange(min, max, 0.01f), which snaps every
    // parameter to a 0.01 step *of its own unit*. That is wrong for this
    // instrument: it quantises osc1Tune to 1 cent, every envelope time to 10 ms
    // (so the 0.001 s range minimum is unreachable) and the delay time to 10 ms.
    // Ask for a continuous, linear range explicitly. The normalised <-> real
    // mapping is unchanged (linear, skew 1), so only the snap disappears and
    // stored sessions and factory presets keep their exact values.
    const auto continuous = [] (const juce::String& id, const juce::String& name,
                                float minValue, float maxValue, float defaultValue)
    {
        return std::make_unique<P> (id, name,
                                    juce::NormalisableRange<float> (minValue, maxValue, 0.0f),
                                    defaultValue, parametertext::forID (id));
    };
    l.add (continuous ("osc1Pos", "Osc 1 Wavetable", 0.0f, 1.0f, 0.0f));
    l.add (continuous ("osc2Pos", "Osc 2 Wavetable", 0.0f, 1.0f, 0.35f));
    l.add (continuous ("osc3Pos", "Osc 3 Wavetable", 0.0f, 1.0f, 0.67f));
    for (int osc = 1; osc <= 3; ++osc)
    {
        const auto prefix = "osc" + juce::String (osc);
        l.add (continuous (prefix + "Level", prefix + " Level", 0.0f, 1.0f, 0.75f));
        l.add (continuous (prefix + "Tune", prefix + " Tune", -24.0f, 24.0f, 0.0f));
        l.add (continuous (prefix + "Unison", prefix + " Unison", 1.0f, 8.0f, 1.0f));
        l.add (continuous (prefix + "Spread", prefix + " Spread", 0.0f, 1.0f, 0.2f));
        l.add (continuous (prefix + "Detune", prefix + " Detune", 0.0f, 50.0f, 12.0f));
    }
    l.add (continuous ("unisonKeyTrack", "Unison Key Track", -1.0f, 1.0f, 0.0f));
    l.add (std::make_unique<C> ("filterType", "Filter Type", juce::StringArray { "Low-pass", "High-pass", "Band-pass" }, 0));
    // Indices 0..3 are 6/12/18/24 dB/oct over SlopeFilter. The old list said
    // 12/12/24/24 while the editor said 8/12/18/24; both disagreed with the DSP.
    l.add (std::make_unique<C> ("filterSlope", "Filter Slope",
                                juce::StringArray { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct" }, 3));
    l.add (continuous ("cutoff", "Cutoff", 20.0f, 20000.0f, 12000.0f));
    l.add (continuous ("resonance", "Resonance", 0.1f, 1.0f, 0.25f));
    l.add (continuous ("filterDrive", "Filter Drive", -12.0f, 24.0f, 0.0f));
    l.add (continuous ("saturation", "Saturation", 0.0f, 1.0f, 0.15f));
    l.add (std::make_unique<C> ("saturationQuality", "Saturation Quality",
                                // Third choice kept for state compatibility; it
                                // renders as Normal (Plan C SQ-2).
                                juce::StringArray { "Eco", "Normal", "High (deprecated)" }, 1));
    l.add (continuous ("output", "Output", -60.0f, 6.0f, -6.0f));
    l.add (continuous ("filterEnvAmount", "Filter Envelope Amount", -1.0f, 1.0f, 0.5f));
    l.add (continuous ("masterWidth", "Master Width", 0.0f, 2.0f, 1.0f));
    l.add (continuous ("ampAttack", "Amp Attack", 0.001f, 10.0f, 0.01f));
    l.add (continuous ("ampDecay", "Amp Decay", 0.001f, 10.0f, 0.25f));
    l.add (continuous ("ampSustain", "Amp Sustain", 0.0f, 1.0f, 0.8f));
    l.add (continuous ("ampRelease", "Amp Release", 0.001f, 10.0f, 0.35f));
    l.add (continuous ("filterAttack", "Filter Attack", 0.001f, 10.0f, 0.01f));
    l.add (continuous ("filterDecay", "Filter Decay", 0.001f, 10.0f, 0.25f));
    l.add (continuous ("filterSustain", "Filter Sustain", 0.0f, 1.0f, 0.8f));
    l.add (continuous ("filterRelease", "Filter Release", 0.001f, 10.0f, 0.35f));
    l.add (continuous ("lfo1Rate", "LFO 1 Rate", 0.05f, 20.0f, 1.0f));
    l.add (continuous ("lfo1Depth", "LFO 1 Depth", 0.0f, 1.0f, 0.0f));
    l.add (std::make_unique<C> ("lfo1Destination", "LFO 1 Destination", juce::StringArray { "Pitch", "Cutoff", "Wavetable" }, 1));
    l.add (continuous ("lfo2Rate", "LFO 2 Rate", 0.05f, 20.0f, 0.25f));
    l.add (continuous ("lfo2Depth", "LFO 2 Depth", 0.0f, 1.0f, 0.0f));
    l.add (std::make_unique<C> ("lfo2Destination", "LFO 2 Destination", juce::StringArray { "Pitch", "Cutoff", "Wavetable" }, 2));
    l.add (continuous ("delayTime", "Delay Time", 0.03f, 1.5f, 0.32f));
    l.add (continuous ("delayFeedback", "Delay Feedback", 0.0f, 0.9f, 0.35f));
    l.add (continuous ("delayMix", "Delay Mix", 0.0f, 1.0f, 0.0f));
    l.add (continuous ("reverbSize", "Reverb Size", 0.0f, 1.0f, 0.45f));
    l.add (continuous ("reverbDamping", "Reverb Damping", 0.0f, 1.0f, 0.5f));
    l.add (continuous ("reverbMix", "Reverb Mix", 0.0f, 1.0f, 0.0f));
    l.add (std::make_unique<B> ("arpEnabled", "Arpeggiator Enabled", false));
    l.add (continuous ("arpRate", "Arpeggiator Rate", 0.5f, 24.0f, 8.0f));
    l.add (continuous ("arpGate", "Arpeggiator Gate", 0.05f, 1.0f, 0.72f));
    // Stage 2: Character & Expressiveness (작업 4, 1, 3)
    l.add (continuous ("randomPhase", "Random Phase", 0.0f, 1.0f, 0.0f));
    l.add (continuous ("driftRate", "Drift Rate", 0.05f, 2.0f, 0.3f));
    l.add (continuous ("driftDepth", "Drift Depth", 0.0f, 1.0f, 0.0f));
    l.add (std::make_unique<C> ("arpPattern", "Arpeggiator Pattern", juce::StringArray { "Up", "Down", "Up/Down", "Random" }, 0));
    // Track A: playability. Appended after arpPattern so existing session
    // parameters keep their order; every default reproduces the old sound.
    l.add (continuous ("velocitySense", "Velocity Sense", 0.0f, 1.0f, 1.0f));
    l.add (std::make_unique<C> ("lfo1Shape", "LFO 1 Shape",
                                juce::StringArray { "Sine", "Triangle", "Saw", "Square", "S&H" }, 0));
    l.add (std::make_unique<C> ("lfo2Shape", "LFO 2 Shape",
                                juce::StringArray { "Sine", "Triangle", "Saw", "Square", "S&H" }, 0));
    auto glideRange = juce::NormalisableRange<float> (0.0f, 2.0f, 0.0f);
    glideRange.setSkewForCentre (0.2f); // short glides get the knob resolution
    l.add (std::make_unique<P> ("glideTime", "Glide Time", glideRange, 0.0f, parametertext::glide()));
    l.add (continuous ("analog", "Analog", 0.0f, 1.0f, 0.0f));
    return l;
}

HybridWavetableAudioProcessor::HybridWavetableAudioProcessor (std::uint32_t deterministicSeed)
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", makeLayout())
{
    auto seed = deterministicSeed;
    if (seed == 0u)
        seed = (std::uint32_t) juce::Random::getSystemRandom().nextInt();
    if (seed == 0u)
        seed = 1u;
    wavetableBuffers = std::make_unique<std::array<WavetableData, wavetableBufferCount>>();
    for (auto& table : *wavetableBuffers)
        table = wavetable;
    for (auto& reader : wavetableReaders)
        reader.store (0, std::memory_order_relaxed);
    audioWavetable.store (&(*wavetableBuffers)[0], std::memory_order_release);
    for (auto& mapping : midiCCAssignments)
        mapping.store (-1, std::memory_order_relaxed);
    cc1Learned.store (false, std::memory_order_release);
    synth.setCc1LearnedSource (&cc1Learned);
    // A generous pool keeps allocation off the real-time thread while allowing
    // dense chords; JUCE's voice stealing remains CPU-safe under load.
    for (int i = 0; i < 128; ++i)
        synth.addVoice (new SynthVoice (parameters, splitMix32 (seed + (std::uint32_t) i)));
    synth.addSound (new SynthSound());
}

DelayMixGains HybridWavetableAudioProcessor::calculateDelayMixGains (float mix) noexcept
{
    const auto normalized = juce::jlimit (0.0f, 1.0f, mix);
    return { std::cos (0.5f * juce::MathConstants<float>::pi * normalized),
             std::sin (0.5f * juce::MathConstants<float>::pi * normalized) };
}

void HybridWavetableAudioProcessor::prepareToPlay (double sr, int block)
{
    currentSampleRate = sr; synth.setCurrentPlaybackSampleRate (sr);
    synth.setCc1LearnedSource (&cc1Learned);
    synth.resetModulators();
    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* v = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
            v->prepare (sr, block, &audioWavetable, &glideFromHz,
                        synth.modWheelSources(), synth.channelPressureSources());
    if (auto* firstVoice = dynamic_cast<SynthVoice*> (synth.getVoice (0)))
        setLatencySamples (firstVoice->getSaturationLatencySamples());
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, block), 2 };
    delayLine.setMaximumDelayInSamples (juce::jmax (4, (int) std::ceil (sr * 1.5) + 4));
    delayLine.prepare (spec);
    delayLine.reset();
    monoBassLowpass.prepare (spec);
    monoBassLowpass.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    monoBassLowpass.setCutoffFrequency (100.0f);
    monoBassHighpass.prepare (spec);
    monoBassHighpass.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
    monoBassHighpass.setCutoffFrequency (100.0f);
    lowBandScratch.setSize (2, juce::jmax (1, block), false, true, true);
    lowBandScratch.clear();
    reverb.prepare (spec);
    reverb.reset();
    outputSafety.prepare (sr);
    arpeggiatedMidi.ensureSize (2048);
    const float rampSeconds = 0.05f;
    const auto initialiseEffectSmoother = [this, sr, rampSeconds] (auto& smoother, const char* id, float fallback)
    {
        smoother.reset (sr, rampSeconds);
        const auto* parameter = parameters.getRawParameterValue (id);
        smoother.setCurrentAndTargetValue (parameter != nullptr ? parameter->load() : fallback);
    };
    initialiseEffectSmoother (smoothedDelayTime, "delayTime", 0.32f);
    initialiseEffectSmoother (smoothedDelayFeedback, "delayFeedback", 0.35f);
    initialiseEffectSmoother (smoothedDelayMix, "delayMix", 0.0f);
    initialiseEffectSmoother (smoothedReverbMix, "reverbMix", 0.0f);
    initialiseEffectSmoother (smoothedMasterWidth, "masterWidth", 1.0f);
    smoothedOutputGain.reset (sr, rampSeconds);
    const auto* outputParam = parameters.getRawParameterValue ("output");
    smoothedOutputGain.setCurrentAndTargetValue (
        juce::Decibels::decibelsToGain (outputParam != nullptr ? outputParam->load() : -6.0f));
    effectSmoothersNeedInitialisation = true;
    voiceSmoothersNeedResync = true;
}
void HybridWavetableAudioProcessor::releaseResources() {}
void HybridWavetableAudioProcessor::reset()
{
    delayLine.reset();
    monoBassLowpass.reset();
    monoBassHighpass.reset();
    lowBandScratch.clear();
    reverb.reset();
    outputSafety.reset();
    arpRandom = eon::Rng (0x53454f55u);
    heldNotesForGlide = 0;
    glideFromHz.store (0.0f, std::memory_order_relaxed);
    synth.resetModulators();
    effectSmoothersNeedInitialisation = true;
    voiceSmoothersNeedResync = true;
}
bool HybridWavetableAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{ return l.getMainOutputChannelSet() == juce::AudioChannelSet::mono() || l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
void HybridWavetableAudioProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)
{
    eon::ScopedDenormalsOff noDenormals;
    if (effectSmoothersNeedInitialisation)
    {
        const auto initialiseNow = [this] (auto& smoother, const char* id)
        {
            if (const auto* parameter = parameters.getRawParameterValue (id))
                smoother.setCurrentAndTargetValue (parameter->load());
        };
        initialiseNow (smoothedDelayTime, "delayTime");
        initialiseNow (smoothedDelayFeedback, "delayFeedback");
        initialiseNow (smoothedDelayMix, "delayMix");
        initialiseNow (smoothedReverbMix, "reverbMix");
        initialiseNow (smoothedMasterWidth, "masterWidth");
        if (const auto* outputParam = parameters.getRawParameterValue ("output"))
            smoothedOutputGain.setCurrentAndTargetValue (
                juce::Decibels::decibelsToGain (outputParam->load()));
        effectSmoothersNeedInitialisation = false;
    }
    if (voiceSmoothersNeedResync)
    {
        voiceSmoothersNeedResync = false;
        for (int i = 0; i < synth.getNumVoices(); ++i)
            if (auto* voice = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
                voice->resyncSmoothedValues();
    }
    for (const auto metadata : m)
    {
        const auto message = metadata.getMessage();
        if (! message.isController())
            continue;

        const int cc = message.getControllerNumber();
        const int target = midiLearnTarget.exchange (-1, std::memory_order_acq_rel);
        if (target >= 0 && target < (int) midiLearnIDs.size())
        {
            midiCCAssignments[(size_t) cc].store (target, std::memory_order_release);
            if (cc == 1)
            {
                cc1Learned.store (true, std::memory_order_release);
                synth.clearModWheel();
                for (int i = 0; i < synth.getNumVoices(); ++i)
                    if (auto* voice = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
                        voice->resetModWheel();
            }
            continue;
        }

        const int mappedTarget = midiCCAssignments[(size_t) cc].load (std::memory_order_acquire);
        if (mappedTarget >= 0 && mappedTarget < (int) midiLearnIDs.size())
            if (auto* parameter = parameters.getParameter (midiLearnIDs[(size_t) mappedTarget]))
                parameter->setValueNotifyingHost (message.getControllerValue() / 127.0f);
    }

    processArpeggiator (m, b.getNumSamples());
    // Legato glide: a note that lands while another is held glides from the
    // previous pitch. One atomic holds the value for the whole block, so only
    // an unambiguous single note-on glides; a chord (two or more note-ons in
    // the same block) starts in tune instead of borrowing a neighbour's pitch.
    float glideCandidate = 0.0f;
    int noteOnsThisBlock = 0;
    for (const auto metadata : m)
    {
        const auto message = metadata.getMessage();
        if (message.isNoteOn())
        {
            if (heldNotesForGlide > 0)
                glideCandidate = lastNoteHzForGlide;
            ++noteOnsThisBlock;
            lastNoteHzForGlide = juce::MidiMessage::getMidiNoteInHertz (message.getNoteNumber());
            ++heldNotesForGlide;
        }
        else if (message.isNoteOff())
        {
            heldNotesForGlide = juce::jmax (0, heldNotesForGlide - 1);
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            heldNotesForGlide = 0;
        }
    }
    glideFromHz.store (noteOnsThisBlock == 1 ? glideCandidate : 0.0f,
                       std::memory_order_relaxed);
    const int wavetableSlot = acquireWavetableForAudio();
    audioWavetable.store (&(*wavetableBuffers)[(size_t) wavetableSlot], std::memory_order_release);
    b.clear();
    synth.renderNextBlock (b, m, 0, b.getNumSamples());
    releaseWavetableForAudio (wavetableSlot);
    smoothedOutputGain.setTargetValue (
        juce::Decibels::decibelsToGain (parameters.getRawParameterValue ("output")->load()));
    if (smoothedOutputGain.isSmoothing())
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float g = smoothedOutputGain.getNextValue();
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                b.setSample (ch, i, b.getSample (ch, i) * g);
        }
    }
    else
    {
        b.applyGain (smoothedOutputGain.getCurrentValue());
    }
    if (b.getNumChannels() > 1)
    {
        smoothedMasterWidth.setTargetValue (juce::jlimit (0.0f, 2.0f,
                                                          parameters.getRawParameterValue ("masterWidth")->load()));
        // Elliptical Sub-Bass Crossover: Keep low end (<100Hz) pure mono to prevent phase cancellation
        const int totalSamples = b.getNumSamples();
        const int maxScratch = juce::jmax (1, lowBandScratch.getNumSamples());
        for (int offset = 0; offset < totalSamples; offset += maxScratch)
        {
            const int chunk = juce::jmin (maxScratch, totalSamples - offset);
            for (int channel = 0; channel < 2; ++channel)
                lowBandScratch.copyFrom (channel, 0, b, channel, offset, chunk);
            auto lowBlock = juce::dsp::AudioBlock<float> (lowBandScratch).getSubBlock (0, (size_t) chunk);
            auto highBlock = juce::dsp::AudioBlock<float> (b).getSubBlock ((size_t) offset, (size_t) chunk);
            monoBassLowpass.process (juce::dsp::ProcessContextReplacing<float> (lowBlock));
            monoBassHighpass.process (juce::dsp::ProcessContextReplacing<float> (highBlock));

            for (int i = 0; i < chunk; ++i)
            {
                const int sampleIndex = offset + i;
                const auto width = smoothedMasterWidth.getNextValue();
                if (width <= 0.0001f)
                {
                    const auto monoSum = 0.5f * (b.getSample (0, sampleIndex) + b.getSample (1, sampleIndex)
                                                  + lowBandScratch.getSample (0, i) + lowBandScratch.getSample (1, i));
                    b.setSample (0, sampleIndex, monoSum);
                    b.setSample (1, sampleIndex, monoSum);
                }
                else
                {
                    const auto highMid = 0.5f * (b.getSample (0, sampleIndex) + b.getSample (1, sampleIndex));
                    const auto highSide = 0.5f * (b.getSample (0, sampleIndex) - b.getSample (1, sampleIndex)) * width;
                    const auto lowMono = 0.5f * (lowBandScratch.getSample (0, i) + lowBandScratch.getSample (1, i));
                    b.setSample (0, sampleIndex, lowMono + highMid + highSide);
                    b.setSample (1, sampleIndex, lowMono + highMid - highSide);
                }
            }
        }
    }
    processEffects (b);
    outputSafety.process (b);
}

int HybridWavetableAudioProcessor::acquireWavetableForAudio() noexcept
{
    // If publication races this callback, retry after releasing the obsolete
    // slot. This is a bounded lock-free reader-side critical section.
    for (;;)
    {
        const int slot = activeWavetableSlot.load (std::memory_order_acquire);
        wavetableReaders[(size_t) slot].fetch_add (1, std::memory_order_acq_rel);
        if (activeWavetableSlot.load (std::memory_order_acquire) == slot)
            return slot;
        wavetableReaders[(size_t) slot].fetch_sub (1, std::memory_order_release);
    }
}

void HybridWavetableAudioProcessor::releaseWavetableForAudio (int slot) noexcept
{
    wavetableReaders[(size_t) slot].fetch_sub (1, std::memory_order_release);
}


void HybridWavetableAudioProcessor::processEffects (juce::AudioBuffer<float>& buffer) noexcept
{
    const int channels = juce::jmin (2, buffer.getNumChannels());
    smoothedDelayTime.setTargetValue (juce::jlimit (0.03f, 1.5f,
                                                    parameters.getRawParameterValue ("delayTime")->load()));
    smoothedDelayFeedback.setTargetValue (juce::jlimit (0.0f, 0.9f,
                                                        parameters.getRawParameterValue ("delayFeedback")->load()));
    smoothedDelayMix.setTargetValue (juce::jlimit (0.0f, 1.0f,
                                                   parameters.getRawParameterValue ("delayMix")->load()));
    smoothedReverbMix.setTargetValue (juce::jlimit (0.0f, 1.0f,
                                                    parameters.getRawParameterValue ("reverbMix")->load()));
    float reverbMix = 0.0f;
    DelayMixGains cachedDelayGains = calculateDelayMixGains (
        juce::jlimit (0.0f, 1.0f, smoothedDelayMix.getCurrentValue()));
    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        const float delaySamplesExact = (float) (smoothedDelayTime.getNextValue() * currentSampleRate);
        const float feedback = juce::jlimit (0.0f, 0.9f, smoothedDelayFeedback.getNextValue());
        const bool mixSmoothing = smoothedDelayMix.isSmoothing();
        const float mix = juce::jlimit (0.0f, 1.0f, smoothedDelayMix.getNextValue());
        reverbMix = juce::jlimit (0.0f, 1.0f, smoothedReverbMix.getNextValue());
        if (mixSmoothing)
            cachedDelayGains = calculateDelayMixGains (mix);
        const auto gains = cachedDelayGains;
        for (int channel = 0; channel < channels; ++channel)
        {
            const float dry = buffer.getSample (channel, sample);
            const float delayed = delayLine.popSample (channel, delaySamplesExact);
            delayLine.pushSample (channel, dry + delayed * feedback);
            buffer.setSample (channel, sample, dry * gains.dry + delayed * gains.wet);
        }
    }

    if (channels == 2)
    {
        FdnReverb::Parameters settings;
        settings.roomSize = juce::jlimit (0.0f, 1.0f, parameters.getRawParameterValue ("reverbSize")->load());
        settings.damping = juce::jlimit (0.0f, 1.0f, parameters.getRawParameterValue ("reverbDamping")->load());
        settings.wetLevel = reverbMix;
        settings.dryLevel = 1.0f;
        settings.width = 1.0f;
        reverb.setParameters (settings);
        juce::dsp::AudioBlock<float> block (buffer);
        reverb.process (juce::dsp::ProcessContextReplacing<float> (block));
    }
}

double HybridWavetableAudioProcessor::getTailLengthSeconds() const
{
    // FDN reverb reaches a 6 s RT60 at full room size, plus the 1.5 s delay.
    return 8.0;
}


void HybridWavetableAudioProcessor::processArpeggiator (juce::MidiBuffer& midi, int numSamples) noexcept
{
    const bool enabled = parameters.getRawParameterValue ("arpEnabled")->load() >= 0.5f;
    if (! enabled)
    {
        arpeggiatedMidi.clear();
        if (arpActiveNote >= 0)
            arpeggiatedMidi.addEvent (juce::MidiMessage::noteOff (1, arpActiveNote), 0);
        for (const auto metadata : midi)
            arpeggiatedMidi.addEvent (metadata.getMessage(), metadata.samplePosition);
        arpActiveNote = -1;
        arpStep = 0;
        arpSamplesUntilStep = 0;
        arpSamplesUntilGateOff = -1;
        heldNoteVelocity.fill (0.0f);
        midi.swapWith (arpeggiatedMidi);
        return;
    }

    arpeggiatedMidi.clear();
    for (const auto metadata : midi)
    {
        auto message = metadata.getMessage();
        if (message.isNoteOn())
            heldNoteVelocity[(size_t) message.getNoteNumber()] = message.getFloatVelocity();
        else if (message.isNoteOff())
            heldNoteVelocity[(size_t) message.getNoteNumber()] = 0.0f;
        else
        {
            // Arp emits notes on channel 1; remap expression messages to
            // channel 1 so CC1, CC121, and channel pressure reach arp voices.
            if (message.isChannelPressure()
                || (message.isController()
                    && (message.getControllerNumber() == 1 || message.getControllerNumber() == 121)))
                message.setChannel (1);
            arpeggiatedMidi.addEvent (message, metadata.samplePosition);
        }
    }

    std::array<int, 128> notes {};
    int noteCount = 0;
    for (int note = 0; note < 128; ++note)
        if (heldNoteVelocity[(size_t) note] > 0.0f)
            notes[(size_t) noteCount++] = note;
    if (noteCount == 0)
    {
        if (arpActiveNote >= 0)
            arpeggiatedMidi.addEvent (juce::MidiMessage::noteOff (1, arpActiveNote), 0);
        arpActiveNote = -1;
        arpSamplesUntilStep = 0;
        arpSamplesUntilGateOff = -1;
        midi.swapWith (arpeggiatedMidi);
        return;
    }

    const float rate = juce::jlimit (0.5f, 24.0f, parameters.getRawParameterValue ("arpRate")->load());
    const int stepSamples = juce::jmax (1, (int) std::round (currentSampleRate / rate));
    const float gate = juce::jlimit (0.05f, 1.0f, parameters.getRawParameterValue ("arpGate")->load());
    const int gateSamples = juce::jlimit (1, stepSamples, (int) std::round (stepSamples * gate));
    const int pattern = (int) parameters.getRawParameterValue ("arpPattern")->load();
    int offset = 0;
    int samplesUntilStep = juce::jmax (0, arpSamplesUntilStep);
    int samplesUntilGateOff = arpSamplesUntilGateOff;
    while (offset < numSamples)
    {
        const int untilGate = samplesUntilGateOff >= 0 ? samplesUntilGateOff : std::numeric_limits<int>::max();
        const int nextEvent = juce::jmin (samplesUntilStep, untilGate);
        const int remaining = numSamples - offset;
        if (nextEvent >= remaining)
        {
            samplesUntilStep -= remaining;
            if (samplesUntilGateOff >= 0)
                samplesUntilGateOff -= remaining;
            break;
        }

        offset += nextEvent;
        samplesUntilStep -= nextEvent;
        if (samplesUntilGateOff >= 0)
            samplesUntilGateOff -= nextEvent;

        if (samplesUntilGateOff == 0)
        {
            if (arpActiveNote >= 0)
                arpeggiatedMidi.addEvent (juce::MidiMessage::noteOff (1, arpActiveNote), offset);
            arpActiveNote = -1;
            samplesUntilGateOff = -1;
        }

        if (samplesUntilStep == 0)
        {
            if (arpActiveNote >= 0)
                arpeggiatedMidi.addEvent (juce::MidiMessage::noteOff (1, arpActiveNote), offset);

            int index = arpStep++ % noteCount;
            if (pattern == 1)
                index = noteCount - 1 - index;
            else if (pattern == 2 && noteCount > 1)
            {
                const int cycle = (arpStep - 1) % (noteCount * 2 - 2);
                index = cycle < noteCount ? cycle : (noteCount * 2 - 2 - cycle);
            }
            else if (pattern == 3)
            {
                index = juce::jmin (noteCount - 1, (int) (arpRandom.next() * noteCount));
            }
            arpActiveNote = notes[(size_t) index];
            arpeggiatedMidi.addEvent (juce::MidiMessage::noteOn (1, arpActiveNote, heldNoteVelocity[(size_t) arpActiveNote]), offset);
            samplesUntilStep = stepSamples;
            samplesUntilGateOff = gateSamples;
        }
    }
    arpSamplesUntilStep = samplesUntilStep;
    arpSamplesUntilGateOff = samplesUntilGateOff;
    midi.swapWith (arpeggiatedMidi);
}
void HybridWavetableAudioProcessor::getStateInformation (juce::MemoryBlock& d)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    xml->setAttribute ("stateSchemaVersion", 3);
    xml->setAttribute ("uiType", getUiType());

    juce::MemoryOutputStream tableData;
    tableData.writeInt (wavetableStateVersion);
    tableData.writeInt (WavetableData::numTables);
    tableData.writeInt (WavetableData::tableSize);
    for (const auto& frame : wavetable.frames)
        for (const auto sample : frame)
            tableData.writeFloat (sample);

    auto* tableElement = xml->createNewChildElement ("WAVETABLE");
    tableElement->addTextElement (tableData.getMemoryBlock().toBase64Encoding());

    auto* midiElement = xml->createNewChildElement ("MIDILEARN");
    for (size_t cc = 0; cc < midiCCAssignments.size(); ++cc)
        if (const int target = midiCCAssignments[cc].load (std::memory_order_acquire); target >= 0)
            midiElement->setAttribute ("cc" + juce::String ((int) cc), target);

    copyXmlToBinary (*xml, d);
}

void HybridWavetableAudioProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    // The custom payloads are text-bearing XML nodes, which have no direct
    // ValueTree representation. Strip them before handing the parameter tree
    // to JUCE so state restore stays assertion-free in debug builds.
    std::unique_ptr<juce::XmlElement> parameterXml (new juce::XmlElement (*xml));
    if (auto* table = parameterXml->getChildByName ("WAVETABLE"))
        parameterXml->removeChildElement (table, true);
    if (auto* midi = parameterXml->getChildByName ("MIDILEARN"))
        parameterXml->removeChildElement (midi, true);
    auto parameterState = juce::ValueTree::fromXml (*parameterXml);
    if (! parameterState.isValid())
        return;
    const auto stateSchemaVersion = xml->getIntAttribute ("stateSchemaVersion", 1);
    if (stateSchemaVersion < 2)
    {
        // Version-1 sessions predate the unison quality controls.  Keep every
        // existing value and explicitly fill only the newly introduced fields.
        const auto hasParameter = [&parameterState] (const char* id)
        {
            for (int index = 0; index < parameterState.getNumChildren(); ++index)
            {
                const auto parameter = parameterState.getChild (index);
                if (parameter.hasType ("PARAM") && parameter.getProperty ("id").toString() == id)
                    return true;
            }
            return false;
        };
        const auto setDefaultIfMissing = [&parameterState, &hasParameter] (const char* id, float value)
        {
            if (! hasParameter (id))
            {
                juce::ValueTree parameter ("PARAM");
                parameter.setProperty ("id", id, nullptr);
                parameter.setProperty ("value", value, nullptr);
                parameterState.addChild (parameter, -1, nullptr);
            }
        };
        setDefaultIfMissing ("osc1Detune", 12.0f);
        setDefaultIfMissing ("osc2Detune", 12.0f);
        setDefaultIfMissing ("osc3Detune", 12.0f);
        setDefaultIfMissing ("unisonKeyTrack", 0.0f);
    }
    if (stateSchemaVersion < 3)
    {
        bool hasSaturationQuality = false;
        for (int index = 0; index < parameterState.getNumChildren(); ++index)
        {
            const auto parameter = parameterState.getChild (index);
            hasSaturationQuality |= parameter.hasType ("PARAM")
                                 && parameter.getProperty ("id").toString() == "saturationQuality";
        }
        if (! hasSaturationQuality)
        {
            juce::ValueTree parameter ("PARAM");
            parameter.setProperty ("id", "saturationQuality", nullptr);
            parameter.setProperty ("value", 1.0f, nullptr);
            parameterState.addChild (parameter, -1, nullptr);
        }
    }
    parameters.replaceState (parameterState);
    // A restored session must render exactly as it was saved. Without this the
    // first block fades every smoother in from whatever it held before the
    // restore, which is audible on levels and cutoff.
    voiceSmoothersNeedResync = true;

    // The editor type is presentation-only state carried on the root element.
    // Clamping keeps hand-edited or hostile sessions inside the 90-type range.
    setUiType (xml->getIntAttribute ("uiType", 0));

    if (const auto* tableElement = xml->getChildByName ("WAVETABLE"))
    {
        juce::MemoryBlock tableData;
        if (tableData.fromBase64Encoding (tableElement->getAllSubText()))
        {
            juce::MemoryInputStream input (tableData, false);
            const int version = input.readInt();
            const int numTables = input.readInt();
            const int tableSize = input.readInt();
            if (version == wavetableStateVersion && numTables == WavetableData::numTables && tableSize == WavetableData::tableSize)
            {
                auto restored = std::make_unique<WavetableData>();
                for (auto& frame : restored->frames)
                    for (auto& sample : frame)
                        sample = input.readFloat();
                // The frames above were overwritten after WavetableData's
                // constructor already built mips for the default sine
                // table, so the restored table needs its own mip rebuild
                // before it is published to the audio thread.
                restored->regenerateMips();
                wavetable = *restored;
                publishWavetable();
            }
        }
    }

    for (auto& mapping : midiCCAssignments)
        mapping.store (-1, std::memory_order_release);
    if (const auto* midiElement = xml->getChildByName ("MIDILEARN"))
        for (int cc = 0; cc < (int) midiCCAssignments.size(); ++cc)
            midiCCAssignments[(size_t) cc].store (midiElement->getIntAttribute ("cc" + juce::String (cc), -1), std::memory_order_release);
    const bool isCc1Mapped = midiCCAssignments[1].load (std::memory_order_acquire) >= 0;
    cc1Learned.store (isCc1Mapped, std::memory_order_release);
    if (isCc1Mapped)
        synth.clearModWheel();
}
void HybridWavetableAudioProcessor::loadAudioFile (const juce::File& file)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
    if (r == nullptr || r->lengthInSamples <= 0 || r->numChannels == 0)
        return;

    // Read one bounded, contiguous source region per frame. Long files use a
    // centred region from each sixteenth so the bank retains movement across
    // the file without allocating for the complete recording.
    constexpr int importCapacity = WavetableData::tableSize * WavetableData::numTables;
    constexpr int maximumSourceSamplesPerFrame = WavetableData::tableSize * 32;
    const bool hasMultipleFrames = r->lengthInSamples >= importCapacity;
    const auto sourceSegmentLength = hasMultipleFrames
                                         ? r->lengthInSamples / WavetableData::numTables
                                         : r->lengthInSamples;
    const auto sourceSamplesPerFrame = (int) juce::jmin ((juce::int64) maximumSourceSamplesPerFrame,
                                                         sourceSegmentLength);
    const int importSamples = sourceSamplesPerFrame
                              * (hasMultipleFrames ? WavetableData::numTables : 1);
    juce::AudioBuffer<float> data (1, importSamples);
    data.clear();
    // Read the right channel too when the file has one: the table is mono, so
    // the two channels are averaged below. Reading only the left channel (the
    // previous reader flags) dropped everything panned right.
    const bool hasRightChannel = r->numChannels >= 2;
    juce::AudioBuffer<float> rightChannel;
    if (hasRightChannel)
    {
        rightChannel.setSize (1, importSamples);
        rightChannel.clear();
    }
    const int framesToRead = hasMultipleFrames ? WavetableData::numTables : 1;
    for (int frame = 0; frame < framesToRead; ++frame)
    {
        const auto segmentStart = hasMultipleFrames ? (juce::int64) frame * sourceSegmentLength : 0;
        const auto centredOffset = juce::jmax ((juce::int64) 0,
                                               (sourceSegmentLength - sourceSamplesPerFrame) / 2);
        r->read (&data, frame * sourceSamplesPerFrame, sourceSamplesPerFrame,
                 segmentStart + centredOffset, true, false);
        if (hasRightChannel)
            r->read (&rightChannel, frame * sourceSamplesPerFrame, sourceSamplesPerFrame,
                     segmentStart + centredOffset, false, true);
    }
    if (hasRightChannel)
    {
        data.addFrom (0, 0, rightChannel, 0, 0, importSamples, 1.0f);
        data.applyGain (0.5f);
    }
    wavetable.loadFromAudio (data);
    publishWavetable();
}
void HybridWavetableAudioProcessor::publishWavetable()
{
    const int active = activeWavetableSlot.load (std::memory_order_acquire);
    for (int offset = 1; offset < wavetableBufferCount; ++offset)
    {
        const int candidate = (active + offset) % wavetableBufferCount;
        if (wavetableReaders[(size_t) candidate].load (std::memory_order_acquire) == 0)
        {
            (*wavetableBuffers)[(size_t) candidate] = wavetable;
            activeWavetableSlot.store (candidate, std::memory_order_release);
            return;
        }
    }
    // Under pathological GUI publication pressure all spare tables can be in
    // flight. Dropping this update is safer than touching audio-owned memory;
    // the next editor move republishes the current editable table.
}
const juce::StringArray& HybridWavetableAudioProcessor::getMidiLearnTargets()
{
    static const juce::StringArray names { "Osc 1 Position", "Osc 2 Position", "Osc 3 Position", "Cutoff", "Resonance",
                                           "Filter Drive", "Saturation", "Output", "Amp Attack", "Amp Decay",
                                           "Amp Sustain", "Amp Release", "Filter Attack", "Filter Decay",
                                           "Filter Sustain", "Filter Release" };
    return names;
}
const juce::StringArray& HybridWavetableAudioProcessor::getFactoryPresetNames()
{
    // Names match what the patches now are. The old list prefixed ten of them
    // "RND", which was honest about how they were made and equally honest about
    // the problem: the name promised a character the generator never aimed for.
    static const juce::StringArray names {
        "01 // INIT", "02 // NEON PULSE", "03 // CHROME PLUCK",
        "04 // VOID GLASS", "05 // LASER PAD", "06 // ACID VECTOR",
        "07 // NIGHT DRIVE", "08 // STATIC BLOOM", "09 // GHOST FM",
        "10 // CIRCUIT BASS", "11 // QUANTUM AIR", "12 // FIFTHS" };
    return names;
}
void HybridWavetableAudioProcessor::applyFactoryPreset (int index)
{
    if (index < 0 || index >= factoryPresetCount)
        return;

    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            ranged->setValueNotifyingHost (ranged->getDefaultValue());

    const auto& preset = getFactoryPresets()[(size_t) index];
    const auto setParameter = [this] (const char* id, float value)
    {
        if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (parameters.getParameter (id)))
            parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (value));
    };
    setParameter ("osc1Pos", preset.osc1Pos);
    setParameter ("osc2Pos", preset.osc2Pos);
    setParameter ("osc3Pos", preset.osc3Pos);
    setParameter ("osc1Level", preset.osc1Level);
    setParameter ("osc2Level", preset.osc2Level);
    setParameter ("osc3Level", preset.osc3Level);
    setParameter ("osc1Tune", preset.osc1Tune);
    setParameter ("osc2Tune", preset.osc2Tune);
    setParameter ("osc3Tune", preset.osc3Tune);
    setParameter ("filterType", (float) preset.filterType);
    setParameter ("filterSlope", (float) preset.filterSlope);
    setParameter ("cutoff", preset.cutoff);
    setParameter ("resonance", preset.resonance);
    setParameter ("filterDrive", preset.filterDrive);
    setParameter ("saturation", preset.saturation);
    setParameter ("output", preset.output);
    setParameter ("ampAttack", preset.ampAttack);
    setParameter ("ampDecay", preset.ampDecay);
    setParameter ("ampSustain", preset.ampSustain);
    setParameter ("ampRelease", preset.ampRelease);
    setParameter ("filterAttack", preset.filterAttack);
    setParameter ("filterDecay", preset.filterDecay);
    setParameter ("filterSustain", preset.filterSustain);
    setParameter ("filterRelease", preset.filterRelease);
}
void HybridWavetableAudioProcessor::beginMidiLearn (int targetIndex) noexcept
{
    midiLearnTarget.store (juce::jlimit (0, (int) midiLearnIDs.size() - 1, targetIndex), std::memory_order_release);
}
void HybridWavetableAudioProcessor::setUiType (int type) noexcept
{
    uiType.store (seoului::clampType (type), std::memory_order_release);
}
juce::AudioProcessorEditor* HybridWavetableAudioProcessor::createEditor() { return new HybridWavetableAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HybridWavetableAudioProcessor(); }
