#pragma once
#include <JuceHeader.h>
#include "WavetableOscillator.h"
#include "RealtimeRandom.h"
#include "SaturationStage.h"
#include "SlopeFilter.h"
#include "UnisonBank.h"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <string_view>

namespace SeoulDSPQuality
{
float filterEnvelopeCutoff (float baseCutoffHz, float envelopeAmount,
                            float envelopeSample, float sampleRate,
                            float lfoCutoffOctaves = 0.0f) noexcept;

// Maps the host's resonance parameter onto the section's Q.
//
// Why the mapping exists: the parameter's 0.1..1.0 range was handed straight to
// the TPT section as Q, so the most resonant setting the plug-in could reach was
// Q = 1 -- a 0 dB corner, no peak, and no ringing. Measured through the renderer
// at a 1 kHz corner (Tests/AudioQuality/FilterResonanceTests.cpp), the whole
// knob travelled Q 0.10 to 1.00, so the control was a damping trim rather than a
// resonance control. Serum, Vital, Massive and Surge XT all put a pronounced peak
// at the top of their resonance controls, so that range is the sound quality gap
// this upgrade closes.
//
// Why a curve instead of a wider parameter range: the parameter keeps its id,
// its 0.1..1.0 range and its stored numbers, so sessions, presets and MIDI CC
// assignments all keep working unchanged. Only the interpretation of the value
// moves. Every preset does get more resonance, which is the intended change and
// is recorded in docs/quality/c5-filter-resonance-range.md rather than hidden.
//
// The endpoints are chosen so both ends of the knob mean something: 0.5 is
// slightly past flat, where the filter is simply closed, and 20 is a resonant
// peak that sustains a pitched tail for tens of cycles without approaching the
// self-oscillation the reference instruments can reach.
float filterResonanceQ (float parameter) noexcept;
}

class SynthSound : public juce::SynthesiserSound
{
public:
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

class SynthVoice : public juce::SynthesiserVoice
{
public:
    explicit SynthVoice (juce::AudioProcessorValueTreeState&, std::uint32_t deterministicSeed = 1u);
    bool canPlaySound (juce::SynthesiserSound* sound) override { return dynamic_cast<SynthSound*> (sound) != nullptr; }
    void startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound*, int) override;
    void stopNote (float, bool allowTailOff) override;
    void pitchWheelMoved (int wheelValue) override;
    void controllerMoved (int controllerNumber, int newControllerValue) override;
    void aftertouchChanged (int newAftertouchValue) override;
    void channelPressureChanged (int newChannelPressureValue) override;
    void prepare (double sampleRate, int blockSize, const std::atomic<const WavetableData*>* wavetable,
                  const std::atomic<float>* glideFromHz = nullptr,
                  const std::array<std::atomic<float>, 16>* modWheelSources = nullptr,
                  const std::array<std::atomic<float>, 16>* channelPressureSources = nullptr);
    void resetModWheel() noexcept { smoothedModWheel.setTargetValue (0.0f); }
    void renderNextBlock (juce::AudioBuffer<float>&, int startSample, int numSamples) override;
    int getSaturationLatencySamples() const noexcept { return saturationStage.getLatencySamples(); }
    // Snaps every smoother to the live parameter value on the next block. Called
    // after prepare() and after a state restore, so a value written before the
    // first audio block (a session loading, an editor opening mid-sweep, a
    // renderer configuring a fixture) is heard at once instead of fading in
    // over the 50 ms smoothing ramp.
    void resyncSmoothedValues() noexcept { smoothersNeedResync = true; }
private:
    juce::AudioProcessorValueTreeState& params;
    bool smoothersNeedResync = false;
    OscillatorUnisonBank osc1Bank, osc2Bank, osc3Bank;
    // Parameter smoothing: eliminates zipper noise (50ms ramp)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedCutoff;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedResonance;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedOsc1Level;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedOsc2Level;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedOsc3Level;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedSaturation;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedFilterDrive;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedWavetable1;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedWavetable2;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedWavetable3;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedFilterEnvAmount;
    // 14-bit wheel position carried in semitones so the per-sample path only
    // adds it to the LFO/drift pitch sum. Smoothed over ~5 ms so a stepped
    // wheel stream does not zipper the pitch.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedPitchBend;
    // Mod wheel (CC1) and aftertouch (channel pressure / poly aftertouch),
    // smoothed over 15 ms so stepped MIDI streams modulate cleanly without clicks.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedModWheel;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedAftertouch;
    const std::array<std::atomic<float>, 16>* modWheelState = nullptr;
    const std::array<std::atomic<float>, 16>* channelPressureState = nullptr;
    float polyAftertouchValue = 0.0f;
    float channelPressureHeld = 0.0f;
    // Four real slopes over the eon TPT primitives. Replaced the JUCE SVF pair,
    // whose two-stage cascade was the only way to change the slope and whose
    // resonance parameter was a Q of at most 1.0 (see SlopeFilter.h).
    SlopeFilter voiceFilterLeft, voiceFilterRight;
    // Slope and type are structural filter changes, not smoothed coefficients,
    // so a step would leave a discontinuity. On a change the previous
    // configuration keeps running for a short fade and the two outputs blend.
    SlopeFilter previousFilterLeft, previousFilterRight;
    int activeSlope = 1;
    int activeType = 0;
    int fadeSlope = 1;
    int fadeType = 0;
    int filterFadeSamplesRemaining = 0;
    int filterFadeLength = 240;
    juce::ADSR ampEnv, filterEnv;
    juce::ADSR::Parameters ampParams, filterParams;
    double sampleRate = 44100.0;
    float level = 0.0f, noteHz = 440.0f;
    int midiNote = 69;
    bool releasing = false;
    const std::atomic<const WavetableData*>* tableSource = nullptr;
    float lfo1Phase = 0.0f, lfo2Phase = 0.0f;
    // LFO shapes (0 Sine, 1 Triangle, 2 Saw, 3 Square, 4 S&H). A requested
    // change waits for the next cycle boundary so the modulation never steps
    // mid-cycle; S&H draws one value per cycle from the voice's seeded RNG.
    int lfo1Shape = 0, lfo2Shape = 0;
    int lfo1ShapePending = -1, lfo2ShapePending = -1;
    float lfo1SampleHold = 0.0f, lfo2SampleHold = 0.0f;
    // Legato glide: the multiplier decays toward 1 so the new note starts at
    // the previously held pitch and slides in over glideTime seconds.
    const std::atomic<float>* glideFromHzSource = nullptr;
    float glideRatio = 1.0f, glideCoefficient = 0.0f;
    // Analog character: a fixed per-voice pitch error drawn once at
    // construction (so a note replays identically) and a three-sine
    // incommensurate drift that replaces the single periodic sine.
    RealtimeRandom analogRandom { 1u };
    float analogCents = 0.0f;
    float analogAmount = 0.0f, analogPitchSemitones = 0.0f;
    float driftPhaseB = 0.0f, driftPhaseC = 0.0f;
    // Parameter pointer cache: getRawParameterValue walks the APVTS map on
    // every call, and renderNextBlock reads ~40 ids per block per voice.
    // Filled in prepare() (non-realtime). RT lookups are pointer-identity
    // finds; a missed id falls back to the real lookup so nothing breaks.
    std::unordered_map<std::string_view, const std::atomic<float>*> paramCache;
    const std::atomic<float>* param (const char* id) const noexcept;
    // Antiderivative anti-aliasing plus half-band FIR oversampling, wrapped
    // tightly around the soft clip only. Kept per-voice (rather than moved to
    // the master bus) so saturation still happens pre-sum, preserving the
    // existing per-voice tone character.
    SaturationStage saturationStage;
    juce::AudioBuffer<float> preSaturationBuffer;
    float driftPhase = 0.0f;
    RealtimeRandom random { 1u };
};
