#include "SynthVoice.h"
#include <Dsp/RtGuard.h>

#include <cstring>

namespace
{
// Phase-addressed modulation shapes, all zero-start and bounded to [-1, 1].
// S&H (4) ignores the phase; its held value is passed by the caller.
float lfoShapeValue (int shape, float phase, float sampleHold) noexcept
{
    switch (shape)
    {
        case 1: // Triangle: 0 -> 1 -> 0 -> -1
            return phase < 0.25f ? 4.0f * phase
                 : phase < 0.75f ? 2.0f - 4.0f * phase
                                 : 4.0f * phase - 4.0f;
        case 2: // Saw, rising from 0 after the half-cycle wrap
        {
            const float p = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
            return 2.0f * p - 1.0f;
        }
        case 3: // Square
            return phase < 0.5f ? 1.0f : -1.0f;
        case 4: // Sample & hold
            return sampleHold;
        default:
            return juce::dsp::FastMathApproximations::sin (juce::MathConstants<float>::twoPi * phase);
    }
}
}

namespace SeoulDSPQuality
{
float filterEnvelopeCutoff (float baseCutoffHz, float envelopeAmount,
                            float envelopeSample, float sampleRate,
                            float lfoCutoffOctaves) noexcept
{
    const auto modulationOctaves = envelopeAmount * 4.0f * juce::jlimit (0.0f, 1.0f, envelopeSample)
                                 + juce::jlimit (-4.0f, 4.0f, lfoCutoffOctaves);
    const auto nyquistLimit = 0.45f * sampleRate;
    const auto effectiveBase = (sampleRate > 50000.0f && baseCutoffHz >= 19990.0f)
                                   ? nyquistLimit
                                   : baseCutoffHz;
    return juce::jlimit (20.0f, nyquistLimit,
                         effectiveBase * std::exp2 (modulationOctaves));
}

float filterResonanceQ (float parameter) noexcept
{
    constexpr float minimumQ = 0.5f;
    constexpr float maximumQ = 20.0f;
    const auto travel = juce::jlimit (0.0f, 1.0f,
                                      (parameter - 0.1f) / 0.9f);
    // Exponential rather than linear: Q is a ratio, so equal steps of Q sound
    // like equal steps of pitch in the ring, and a linear knob would spend most
    // of its travel in the inaudible bottom octave.
    return minimumQ * std::pow (maximumQ / minimumQ, travel);
}
}

SynthVoice::SynthVoice (juce::AudioProcessorValueTreeState& p, std::uint32_t deterministicSeed)
    : params (p), random (deterministicSeed),
      analogRandom (deterministicSeed ^ 0x9e3779b9u)
{
    // +-4 cents is the range analog polys sit in; drawn from a separate stream
    // so the note-shape/random-phase sequence is unchanged by this knob.
    analogCents = (analogRandom.nextUnitFloat() * 2.0f - 1.0f) * 4.0f;
}

void SynthVoice::prepare (double sr, int blockSize, const std::atomic<const WavetableData*>* wt,
                          const std::atomic<float>* glideFromHz,
                          const std::array<std::atomic<float>, 16>* modWheelSources,
                          const std::array<std::atomic<float>, 16>* channelPressureSources)
{
    sampleRate = sr;
    tableSource = wt;
    glideFromHzSource = glideFromHz;
    modWheelState = modWheelSources;
    channelPressureState = channelPressureSources;
    osc1Bank.prepare (sr); osc2Bank.prepare (sr); osc3Bank.prepare (sr);
    voiceFilterLeft.reset();
    voiceFilterRight.reset();
    previousFilterLeft.reset();
    previousFilterRight.reset();
    filterFadeLength = juce::jmax (1, (int) (0.005 * sr));
    filterFadeSamplesRemaining = 0;
    activeSlope = (int) (param ("filterSlope") != nullptr
                             ? param ("filterSlope")->load() : 1.0f);
    activeType = (int) (param ("filterType") != nullptr
                            ? param ("filterType")->load() : 0.0f);
    fadeSlope = activeSlope;
    fadeType = activeType;
    ampEnv.setSampleRate (sr); filterEnv.setSampleRate (sr);
    saturationStage.prepare (blockSize);
    preSaturationBuffer.setSize (2, juce::jmax (1, blockSize), false, true, true);
    // Initialize smoothed parameters with 50ms ramp time.  Starting both the
    // current and target values from the host state avoids a startup ramp from
    // the default zero value.
    const float rampTimeMs = 50.0f;
    const auto initialiseSmoother = [this, sr, rampTimeMs] (auto& smoother, const char* id, float fallback)
    {
        smoother.reset (sr, rampTimeMs / 1000.0f);
        const auto* parameter = param (id);
        auto value = parameter != nullptr ? parameter->load() : fallback;
        // Resonance is smoothed in Q rather than in raw parameter units, which
        // moves the exponential mapping off the per-sample path and out of the
        // audio callback's cost. It also makes a 50 ms glide a linear ramp in Q,
        // which is what a resonant sweep sweeping through a note wants.
        if (std::strcmp (id, "resonance") == 0)
            value = SeoulDSPQuality::filterResonanceQ (value);
        smoother.setCurrentAndTargetValue (value);
    };
    initialiseSmoother (smoothedCutoff, "cutoff", 12000.0f);
    initialiseSmoother (smoothedResonance, "resonance", 0.25f);
    initialiseSmoother (smoothedOsc1Level, "osc1Level", 0.75f);
    initialiseSmoother (smoothedOsc2Level, "osc2Level", 0.75f);
    initialiseSmoother (smoothedOsc3Level, "osc3Level", 0.75f);
    initialiseSmoother (smoothedSaturation, "saturation", 0.15f);
    initialiseSmoother (smoothedFilterDrive, "filterDrive", 0.0f);
    initialiseSmoother (smoothedWavetable1, "osc1Pos", 0.0f);
    initialiseSmoother (smoothedWavetable2, "osc2Pos", 0.35f);
    initialiseSmoother (smoothedWavetable3, "osc3Pos", 0.67f);
    initialiseSmoother (smoothedFilterEnvAmount, "filterEnvAmount", 0.5f);
    smoothedPitchBend.reset (sr, 0.005);
    smoothedPitchBend.setCurrentAndTargetValue (0.0f);
    smoothedModWheel.reset (sr, 0.015);
    smoothedModWheel.setCurrentAndTargetValue (0.0f);
    smoothedAftertouch.reset (sr, 0.015);
    smoothedAftertouch.setCurrentAndTargetValue (0.0f);
    polyAftertouchValue = 0.0f;
    channelPressureHeld = 0.0f;
    // The parameters read above are whatever the host held at prepare() time.
    // Anything written between prepare() and the first block must not fade in,
    // so the first block re-reads them and snaps instead of ramping.
    smoothersNeedResync = true;

    paramCache.clear();
    for (const char* id : {
             "osc1Pos", "osc2Pos", "osc3Pos", "osc1Level", "osc2Level", "osc3Level",
             "osc1Tune", "osc2Tune", "osc3Tune", "osc1Unison", "osc2Unison", "osc3Unison",
             "osc1Detune", "osc2Detune", "osc3Detune", "osc1Spread", "osc2Spread", "osc3Spread",
             "unisonKeyTrack", "filterType", "filterSlope", "cutoff", "resonance",
             "filterDrive", "saturation", "saturationQuality", "filterEnvAmount",
             "lfo1Rate", "lfo1Depth", "lfo1Destination", "lfo2Rate", "lfo2Depth", "lfo2Destination",
             "driftRate", "driftDepth", "randomPhase",
             "velocitySense", "lfo1Shape", "lfo2Shape", "glideTime",
             "ampAttack", "ampDecay", "ampSustain", "ampRelease",
             "filterAttack", "filterDecay", "filterSustain", "filterRelease" })
        paramCache.emplace (id, params.getRawParameterValue (id));
}

const std::atomic<float>* SynthVoice::param (const char* id) const noexcept
{
    if (const auto it = paramCache.find (id); it != paramCache.end())
        return it->second;
    return params.getRawParameterValue (id);
}

void SynthVoice::startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound*,
                            int currentPitchWheelPosition)
{
    const bool wasIdle = ! ampEnv.isActive();
    midiNote = midiNoteNumber;
    noteHz = juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber);
    releasing = false;
    auto value = [this] (const char* id, float fallback) { if (auto* p = param (id)) return p->load(); return fallback; };
    // Sense 1 is the historical mapping; 0 makes level velocity-independent.
    const float sense = juce::jlimit (0.0f, 1.0f, value ("velocitySense", 1.0f));
    level = (1.0f - sense) + sense * velocity;
    // Legato glide starts from the previously held pitch. glideTime 0 (the
    // default) leaves glideRatio at exactly 1, so the render is unchanged.
    glideRatio = 1.0f;
    glideCoefficient = 0.0f;
    const float glideSeconds = juce::jlimit (0.0f, 2.0f, value ("glideTime", 0.0f));
    const float fromHz = glideFromHzSource != nullptr
                             ? glideFromHzSource->load (std::memory_order_relaxed)
                             : 0.0f;
    if (glideSeconds > 0.0f && fromHz > 0.0f && fromHz != noteHz)
    {
        glideRatio = fromHz / noteHz;
        glideCoefficient = 1.0f - std::exp (-1.0f / (glideSeconds * (float) sampleRate));
    }
    // A new note adopts the requested shapes immediately; a change while the
    // note is held waits for the next cycle boundary in renderNextBlock.
    lfo1Shape = juce::jlimit (0, 4, (int) value ("lfo1Shape", 0.0f));
    lfo2Shape = juce::jlimit (0, 4, (int) value ("lfo2Shape", 0.0f));
    lfo1ShapePending = lfo2ShapePending = -1;
    lfo1SampleHold = lfo1Shape == 4 ? random.nextUnitFloat() * 2.0f - 1.0f : 0.0f;
    lfo2SampleHold = lfo2Shape == 4 ? random.nextUnitFloat() * 2.0f - 1.0f : 0.0f;
    analogAmount = juce::jlimit (0.0f, 1.0f, value ("analog", 0.0f));
    analogPitchSemitones = analogAmount * analogCents * 0.01f;
    if (wasIdle)
    {
        voiceFilterLeft.reset();
        voiceFilterRight.reset();
        previousFilterLeft.reset();
        previousFilterRight.reset();
        saturationStage.reset();
    }
    // 작업 4: Start phase randomization
    float randomPhaseAmount = value ("randomPhase", 0.0f);
    if (randomPhaseAmount > 0.0f) {
        const auto maxPhase = juce::jlimit (0.0f, 1.0f, randomPhaseAmount);
        osc1Bank.setRandomPhases (random, maxPhase);
        osc2Bank.setRandomPhases (random, maxPhase);
        osc3Bank.setRandomPhases (random, maxPhase);
    } else {
        osc1Bank.resetPhases(); osc2Bank.resetPhases(); osc3Bank.resetPhases();
    }
    ampParams.attack = value ("ampAttack", 0.01f); ampParams.decay = value ("ampDecay", 0.25f); ampParams.sustain = value ("ampSustain", 0.8f); ampParams.release = value ("ampRelease", 0.35f);
    filterParams.attack = value ("filterAttack", 0.01f); filterParams.decay = value ("filterDecay", 0.25f); filterParams.sustain = value ("filterSustain", 0.8f); filterParams.release = value ("filterRelease", 0.35f);
    ampEnv.setParameters (ampParams); filterEnv.setParameters (filterParams);
    ampEnv.noteOn(); filterEnv.noteOn();
    // A stale fade from the previous note must not bleed into this one.
    filterFadeSamplesRemaining = 0;
    activeSlope = (int) value ("filterSlope", 1.0f);
    activeType = (int) value ("filterType", 0.0f);
    fadeSlope = activeSlope;
    fadeType = activeType;
    // A held wheel starts the note already bent, so snap rather than glide.
    pitchWheelMoved (currentPitchWheelPosition);
    smoothedPitchBend.setCurrentAndTargetValue (smoothedPitchBend.getTargetValue());
    int channelIndex = 0;
    for (int ch = 1; ch <= 16; ++ch)
    {
        if (isPlayingChannel (ch))
        {
            channelIndex = ch - 1;
            break;
        }
    }
    const float heldModWheel = modWheelState != nullptr
                                   ? juce::jlimit (0.0f, 1.0f,
                                                   (*modWheelState)[(size_t) channelIndex].load (std::memory_order_relaxed))
                                   : 0.0f;
    smoothedModWheel.setCurrentAndTargetValue (heldModWheel);
    polyAftertouchValue = 0.0f;
    channelPressureHeld = channelPressureState != nullptr
                              ? juce::jlimit (0.0f, 1.0f,
                                              (*channelPressureState)[(size_t) channelIndex].load (std::memory_order_relaxed))
                              : 0.0f;
    smoothedAftertouch.setCurrentAndTargetValue (channelPressureHeld);
}

void SynthVoice::pitchWheelMoved (int wheelValue)
{
    constexpr float bendRangeSemitones = 2.0f;
    smoothedPitchBend.setTargetValue (
        ((float) juce::jlimit (0, 16383, wheelValue) - 8192.0f) / 8192.0f
        * bendRangeSemitones);
}

void SynthVoice::controllerMoved (int controllerNumber, int newControllerValue)
{
    if (controllerNumber == 1)
    {
        smoothedModWheel.setTargetValue (juce::jlimit (0, 127, newControllerValue) / 127.0f);
    }
    else if (controllerNumber == 121) // Reset All Controllers
    {
        smoothedModWheel.setTargetValue (0.0f);
        polyAftertouchValue = 0.0f;
        channelPressureHeld = 0.0f;
        smoothedAftertouch.setTargetValue (0.0f);
    }
}

void SynthVoice::aftertouchChanged (int newAftertouchValue)
{
    polyAftertouchValue = juce::jlimit (0, 127, newAftertouchValue) / 127.0f;
    smoothedAftertouch.setTargetValue (juce::jmax (polyAftertouchValue, channelPressureHeld));
}

void SynthVoice::channelPressureChanged (int newChannelPressureValue)
{
    channelPressureHeld = juce::jlimit (0, 127, newChannelPressureValue) / 127.0f;
    smoothedAftertouch.setTargetValue (juce::jmax (polyAftertouchValue, channelPressureHeld));
}

void SynthVoice::stopNote (float, bool allowTailOff)
{
    if (allowTailOff) { ampEnv.noteOff(); filterEnv.noteOff(); releasing = true; }
    else { ampEnv.reset(); filterEnv.reset(); clearCurrentNote(); }
}

void SynthVoice::renderNextBlock (juce::AudioBuffer<float>& output, int start, int count)
{
    eon::ScopedDenormalsOff noDenormals;
    if (! isVoiceActive() || count <= 0) return;
    const int maxChunk = juce::jmin (512, juce::jmax (1, preSaturationBuffer.getNumSamples()));
    if (count > maxChunk)
    {
        for (int offset = 0; offset < count; offset += maxChunk)
        {
            const int chunk = juce::jmin (maxChunk, count - offset);
            renderNextBlock (output, start + offset, chunk);
            if (! isVoiceActive())
                break;
        }
        return;
    }
    auto* out = output.getWritePointer (0, start);
    auto* outRight = output.getNumChannels() > 1 ? output.getWritePointer (1, start) : nullptr;
    const auto* wt1 = param ("osc1Pos");
    const auto* wt2 = param ("osc2Pos");
    const auto* wt3 = param ("osc3Pos");
    const auto* cutoff = param ("cutoff");
    const auto* resonance = param ("resonance");
    const auto* drive = param ("filterDrive");
    const auto* sat = param ("saturation");
    const auto* envAmount = param ("filterEnvAmount");
    const auto* lfo1Rate = param ("lfo1Rate");
    const auto* lfo1Depth = param ("lfo1Depth");
    const auto* lfo1Destination = param ("lfo1Destination");
    const auto* lfo2Rate = param ("lfo2Rate");
    const auto* lfo2Depth = param ("lfo2Depth");
    const auto* lfo2Destination = param ("lfo2Destination");
    const auto* osc1Spread = param ("osc1Spread");
    const auto* osc2Spread = param ("osc2Spread");
    const auto* osc3Spread = param ("osc3Spread");
    const auto type = (int) param ("filterType")->load();
    const auto slope = (int) param ("filterSlope")->load();

    // A slope or type change swaps the filter structure. Snapshot the running
    // filter and blend from it for a few milliseconds so the swap is not a step.
    if (slope != activeSlope || type != activeType)
    {
        previousFilterLeft = voiceFilterLeft;
        previousFilterRight = voiceFilterRight;
        fadeSlope = activeSlope;
        fadeType = activeType;
        activeSlope = slope;
        activeType = type;
        filterFadeSamplesRemaining = filterFadeLength;
    }
    
    // A value written before this block (state restore, first block after
    // prepare, an offline fixture configuring itself) must be heard at once.
    // Snapping the current value to the target on that one block is what makes
    // a loaded session render exactly as it was saved; without it every smoother
    // fades in from the value it happened to hold at prepare() time.
    if (smoothersNeedResync)
    {
        smoothersNeedResync = false;
        smoothedCutoff.setCurrentAndTargetValue (cutoff->load());
        smoothedResonance.setCurrentAndTargetValue (SeoulDSPQuality::filterResonanceQ (resonance->load()));
        smoothedOsc1Level.setCurrentAndTargetValue (param ("osc1Level")->load());
        smoothedOsc2Level.setCurrentAndTargetValue (param ("osc2Level")->load());
        smoothedOsc3Level.setCurrentAndTargetValue (param ("osc3Level")->load());
        smoothedSaturation.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, sat->load()));
        smoothedFilterDrive.setCurrentAndTargetValue (drive->load());
        smoothedWavetable1.setCurrentAndTargetValue (wt1->load());
        smoothedWavetable2.setCurrentAndTargetValue (wt2->load());
        smoothedWavetable3.setCurrentAndTargetValue (wt3->load());
        smoothedFilterEnvAmount.setCurrentAndTargetValue (envAmount != nullptr ? envAmount->load() : 0.5f);
    }

    // Update smoothed parameter targets
    smoothedCutoff.setTargetValue (cutoff->load());
    smoothedResonance.setTargetValue (SeoulDSPQuality::filterResonanceQ (resonance->load()));
    smoothedOsc1Level.setTargetValue (param ("osc1Level")->load());
    smoothedOsc2Level.setTargetValue (param ("osc2Level")->load());
    smoothedOsc3Level.setTargetValue (param ("osc3Level")->load());
    smoothedSaturation.setTargetValue (juce::jlimit (0.0f, 1.0f, sat->load()));
    smoothedFilterDrive.setTargetValue (drive->load());
    smoothedWavetable1.setTargetValue (wt1->load());
    smoothedWavetable2.setTargetValue (wt2->load());
    smoothedWavetable3.setTargetValue (wt3->load());
    smoothedFilterEnvAmount.setTargetValue (envAmount != nullptr ? envAmount->load() : 0.5f);
    
    const auto ratioForSemitones = [] (float semitones) { return std::exp2 (semitones / 12.0f); };
    const float osc1Ratio = ratioForSemitones (param ("osc1Tune")->load());
    const float osc2Ratio = ratioForSemitones (param ("osc2Tune")->load());
    const float osc3Ratio = ratioForSemitones (param ("osc3Tune")->load());
    const auto countFor = [this] (const char* id)
    {
        const auto* parameter = param (id);
        return juce::jlimit (1, 8, parameter != nullptr ? juce::roundToInt (parameter->load()) : 1);
    };
    const int osc1Count = countFor ("osc1Unison");
    const int osc2Count = countFor ("osc2Unison");
    const int osc3Count = countFor ("osc3Unison");
    const float osc1Detune = param ("osc1Detune") != nullptr ? param ("osc1Detune")->load() : 12.0f;
    const float osc2Detune = param ("osc2Detune") != nullptr ? param ("osc2Detune")->load() : 12.0f;
    const float osc3Detune = param ("osc3Detune") != nullptr ? param ("osc3Detune")->load() : 12.0f;
    const float keyTrack = param ("unisonKeyTrack") != nullptr ? param ("unisonKeyTrack")->load() : 0.0f;
    const float keyTrackScale = juce::jlimit (0.5f, 2.0f, std::exp2 (keyTrack * (float) (midiNote - 60) / 48.0f));
    
    // Note: filter cutoff & resonance are updated per-sample from the smoothed values.
    const auto* table = tableSource != nullptr
                          ? tableSource->load (std::memory_order_acquire)
                          : nullptr;
    if (table == nullptr) return;
    const float lfo1DepthValue = lfo1Depth->load();
    const float lfo2DepthValue = lfo2Depth->load();
    // 작업 3: Analog drift LFO (저속 진동수 변조)
    const float driftRateHz = param ("driftRate")->load();
    const float driftDepthValue = param ("driftDepth")->load();
    const int lfo1Target = (int) lfo1Destination->load();
    const int lfo2Target = (int) lfo2Destination->load();
    const bool lfo1Active = lfo1DepthValue > 0.0001f;
    const bool lfo2Active = lfo2DepthValue > 0.0001f;
    const float lfo1Increment = lfo1Rate->load() / (float) sampleRate;
    const float lfo2Increment = lfo2Rate->load() / (float) sampleRate;
    // Shape changes land on the next cycle boundary (or pending < 0 when the
    // request returns to the running shape before that boundary).
    const int requestedShape1 = (int) param ("lfo1Shape")->load();
    const int requestedShape2 = (int) param ("lfo2Shape")->load();
    lfo1ShapePending = requestedShape1 != lfo1Shape ? requestedShape1 : -1;
    lfo2ShapePending = requestedShape2 != lfo2Shape ? requestedShape2 : -1;
    const float driftIncrement = driftRateHz / (float) sampleRate;
    // Spread is a magnitude, not a signed pan. makeUnisonLayout clamps it to
    // [0, 1], so negating it here silenced the stereo image entirely: osc 1
    // (and osc 3 on even notes) rendered mono no matter what the user dialled
    // in. Only osc 2, which was not negated, could pan. Osc 3 keeps its
    // alternating character by flipping the bank's phase rather than the
    // spread, which is done inside the bank.
    const float osc1SpreadValue = osc1Spread->load();
    const float osc2SpreadValue = osc2Spread->load();
    const float osc3SpreadValue = osc3Spread->load();
    const float osc3PhaseFlip = (midiNote & 1) == 0 ? -1.0f : 1.0f;
    const float osc1DetuneScaled = osc1Detune * keyTrackScale;
    const float osc2DetuneScaled = osc2Detune * keyTrackScale;
    const float osc3DetuneScaled = osc3Detune * keyTrackScale;
    // Bank skip: a layer parked at zero level costs nothing. The target check
    // keeps the bank running for the whole ramp in, and the per-sample l>eps
    // check keeps it running until the ramp out actually reaches silence.
    const bool osc1Active = smoothedOsc1Level.getTargetValue() > 1.0e-5f;
    const bool osc2Active = smoothedOsc2Level.getTargetValue() > 1.0e-5f;
    const bool osc3Active = smoothedOsc3Level.getTargetValue() > 1.0e-5f;
    auto* preSatLeft = preSaturationBuffer.getWritePointer (0);
    auto* preSatRight = preSaturationBuffer.getWritePointer (1);
    float blockStartSat = smoothedSaturation.getCurrentValue();
    float blockEndSat = blockStartSat;
    // Filter coefficients are recomputed every 16 samples, not every sample:
    // setParams costs tan/pow/tanh and the inputs are 50 ms smoothers, so a
    // 0.33 ms step cadence is inaudible while cutting the transcendental load
    // 16x. TPT sections are unconditionally stable under stepped g.
    int filterCoefficientCountdown = 0;
    float heldResonance = 0.5f, heldDriveDb = 0.0f, heldModulatedCutoff = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        // 작업 3: Drift LFO advance
        driftPhase += driftIncrement;
        driftPhase -= std::floor (driftPhase);
        float driftMod = driftDepthValue > 0.0f
                             ? juce::dsp::FastMathApproximations::sin (juce::MathConstants<float>::twoPi * driftPhase) * driftDepthValue * 0.02f
                             : 0.0f;  // ±2%
        if (analogAmount > 0.0f)
        {
            // Three incommensurate rates (x1.618 and x0.5) so the wander never
            // settles into an audible vibrato cycle.
            driftPhaseB += driftIncrement * 1.618034f;
            driftPhaseC += driftIncrement * 0.5f;
            driftPhaseB -= std::floor (driftPhaseB);
            driftPhaseC -= std::floor (driftPhaseC);
            driftMod = 0.5f * (driftMod
                               + juce::dsp::FastMathApproximations::sin (juce::MathConstants<float>::twoPi * driftPhaseB) * driftDepthValue * 0.02f
                               + juce::dsp::FastMathApproximations::sin (juce::MathConstants<float>::twoPi * driftPhaseC) * driftDepthValue * 0.02f);
        }
        
        // Advance smoothed parameter values
        const float cutoffHz = smoothedCutoff.getNextValue();
        smoothedResonance.getNextValue(); // advance the ramp; the value is read at coefficient cadence
        smoothedFilterDrive.getNextValue(); // same: advance the ramp, read at cadence
        const float l1 = smoothedOsc1Level.getNextValue();
        const float l2 = smoothedOsc2Level.getNextValue();
        const float l3 = smoothedOsc3Level.getNextValue();
        const float saturation = smoothedSaturation.getNextValue();
        if (i == 0) blockStartSat = saturation;
        blockEndSat = saturation;
        const float wavetable1 = smoothedWavetable1.getNextValue();
        const float wavetable2 = smoothedWavetable2.getNextValue();
        const float wavetable3 = smoothedWavetable3.getNextValue();
        const float filterEnvAmount = smoothedFilterEnvAmount.getNextValue();
        
        const float modWheel = smoothedModWheel.getNextValue();
        const float aftertouch = smoothedAftertouch.getNextValue();
        const float lfo1 = (lfo1Active || modWheel > 0.0f)
                               ? lfoShapeValue (lfo1Shape, lfo1Phase, lfo1SampleHold)
                               : 0.0f;
        const float lfo2 = lfo2Active ? lfoShapeValue (lfo2Shape, lfo2Phase, lfo2SampleHold) : 0.0f;
        lfo1Phase += lfo1Increment;
        lfo2Phase += lfo2Increment;
        if (lfo1Phase >= 1.0f)
        {
            lfo1Phase -= std::floor (lfo1Phase);
            if (lfo1ShapePending >= 0) { lfo1Shape = lfo1ShapePending; lfo1ShapePending = -1; }
            if (lfo1Shape == 4) lfo1SampleHold = random.nextUnitFloat() * 2.0f - 1.0f;
        }
        if (lfo2Phase >= 1.0f)
        {
            lfo2Phase -= std::floor (lfo2Phase);
            if (lfo2ShapePending >= 0) { lfo2Shape = lfo2ShapePending; lfo2ShapePending = -1; }
            if (lfo2Shape == 4) lfo2SampleHold = random.nextUnitFloat() * 2.0f - 1.0f;
        }
        float pitchSemitones = smoothedPitchBend.getNextValue() + driftMod * 12.0f
                             + analogPitchSemitones;
        float lfoCutoffOctaves = 0.0f;
        float wavetableMod = 0.0f;
        const auto applyLfo = [&] (float value, float depth, int destination)
        {
            const float amount = value * depth;
            switch (destination)
            {
                case 0: pitchSemitones += amount * 12.0f; break;
                case 1: lfoCutoffOctaves += amount * 4.0f; break;
                default: wavetableMod += amount * 0.25f; break;
            }
        };
        applyLfo (lfo1, lfo1DepthValue, lfo1Target);
        applyLfo (lfo2, lfo2DepthValue, lfo2Target);
        if (modWheel > 0.0f)
        {
            lfoCutoffOctaves += modWheel * 1.5f;
            pitchSemitones += lfo1 * modWheel * 0.35f;
        }
        if (aftertouch > 0.0f)
        {
            lfoCutoffOctaves += aftertouch * 2.0f;
            wavetableMod += aftertouch * 0.15f;
        }
        if (glideCoefficient > 0.0f)
        {
            glideRatio += (1.0f - glideRatio) * glideCoefficient;
            if (std::abs (glideRatio - 1.0f) < 1.0e-4f) { glideRatio = 1.0f; glideCoefficient = 0.0f; }
        }
        const float pitchRatio = ratioForSemitones (pitchSemitones) * glideRatio;
        const float env = ampEnv.getNextSample();
        const float fenv = filterEnv.getNextSample();
        if (filterCoefficientCountdown <= 0)
        {
            heldResonance = smoothedResonance.getCurrentValue();
            heldDriveDb = smoothedFilterDrive.getCurrentValue();
            heldModulatedCutoff = SeoulDSPQuality::filterEnvelopeCutoff (
                cutoffHz, filterEnvAmount, fenv, (float) sampleRate, lfoCutoffOctaves);
            voiceFilterLeft.setParams (slope, type, heldModulatedCutoff, heldResonance,
                                       heldDriveDb, sampleRate);
            voiceFilterRight.copyParamsFrom (voiceFilterLeft);
            if (filterFadeSamplesRemaining > 0)
            {
                previousFilterLeft.setParams (fadeSlope, fadeType, heldModulatedCutoff,
                                              heldResonance, heldDriveDb, sampleRate);
                previousFilterRight.copyParamsFrom (previousFilterLeft);
            }
            filterCoefficientCountdown = 16;
        }
        --filterCoefficientCountdown;
        float osc1Left = 0.0f, osc1Right = 0.0f;
        float osc2Left = 0.0f, osc2Right = 0.0f;
        float osc3Left = 0.0f, osc3Right = 0.0f;
        const auto positionOffset = wavetableMod;
        if (osc1Active || l1 > 1.0e-5f)
            osc1Bank.processStereo (*table, osc1Count, noteHz * osc1Ratio * pitchRatio,
                                    wavetable1 + positionOffset, osc1DetuneScaled,
                                    osc1SpreadValue, osc1Left, osc1Right);
        if (osc2Active || l2 > 1.0e-5f)
            osc2Bank.processStereo (*table, osc2Count, noteHz * osc2Ratio * pitchRatio,
                                    wavetable2 + positionOffset, osc2DetuneScaled,
                                    osc2SpreadValue, osc2Left, osc2Right);
        if (osc3Active || l3 > 1.0e-5f)
            osc3Bank.processStereo (*table, osc3Count, noteHz * osc3Ratio * pitchRatio,
                                    wavetable3 + positionOffset, osc3DetuneScaled,
                                    osc3SpreadValue, osc3Left, osc3Right);
        // Osc 3 alternates which side leads between even and odd notes. This
        // used to be folded into the spread sign, which the layout clamped away,
        // so the alternation was inaudible and the oscillator was mono.
        const float osc3LeftOut = osc3PhaseFlip < 0.0f ? osc3Right : osc3Left;
        const float osc3RightOut = osc3PhaseFlip < 0.0f ? osc3Left : osc3Right;
        float left = (osc1Left * l1 + osc2Left * l2 + osc3LeftOut * l3) / 3.0f;
        float right = (osc1Right * l1 + osc2Right * l2 + osc3RightOut * l3) / 3.0f;
        const float filterInputLeft = left;
        const float filterInputRight = right;
        float filteredLeft = voiceFilterLeft.process (filterInputLeft);
        float filteredRight = 0.0f;
        if (outRight != nullptr)
            filteredRight = voiceFilterRight.process (filterInputRight);
        if (filterFadeSamplesRemaining > 0)
        {
            const float t = 1.0f - (float) filterFadeSamplesRemaining / (float) filterFadeLength;
            const float previousLeft = previousFilterLeft.process (filterInputLeft);
            filteredLeft = previousLeft + (filteredLeft - previousLeft) * t;
            if (outRight != nullptr)
            {
                const float previousRight = previousFilterRight.process (filterInputRight);
                filteredRight = previousRight + (filteredRight - previousRight) * t;
            }
            --filterFadeSamplesRemaining;
        }
        left = filteredLeft;
        if (outRight != nullptr)
            right = filteredRight;
        const float vcaGain = env * level * 0.25f;
        const float vcaLeft = left * vcaGain;
        const float vcaRight = right * vcaGain;
        preSatLeft[i] = vcaLeft * (1.0f + saturation * 8.0f);
        preSatRight[i] = outRight != nullptr ? vcaRight * (1.0f + saturation * 8.0f) : 0.0f;
    }

    const auto qualityIndex = (int) param ("saturationQuality")->load();
    // Plan C SQ-2: the High (4x) tier was removed. Swept across probe pitches
    // whose third harmonic folds just above Nyquist (see docs/quality/c2), it
    // never beat Normal (2x) by more than 0.33 dB and lost by up to 1.4 dB, while
    // costing about a quarter more CPU on a dense chord. The parameter keeps its
    // third choice so existing sessions and presets still recall, but it renders
    // as Normal.
    const int requestedQuality = juce::jlimit (0, 2, qualityIndex);
    saturationStage.setQuality (static_cast<SaturationStage::Quality> (requestedQuality >= 2 ? 1 : requestedQuality));
    constexpr float kFullWetSaturation = 0.05f;
    const float startWetMix = juce::jlimit (0.0f, 1.0f, blockStartSat / kFullWetSaturation);
    const float endWetMix = juce::jlimit (0.0f, 1.0f, blockEndSat / kFullWetSaturation);
    if (startWetMix <= 0.0f && endWetMix <= 0.0f)
        saturationStage.processBypass (preSatLeft, outRight != nullptr ? preSatRight : nullptr, count);
    else
        saturationStage.process (preSatLeft, outRight != nullptr ? preSatRight : nullptr, count,
                                 startWetMix, endWetMix);
    // Recover +6 dB of the -21.6 dB pre-filter (/3) + pre-saturation (*0.25)
    // headroom after SaturationStage so filter drive and saturation operating
    // points stay unchanged while single-oscillator patches reach -18 LUFS cleanly.
    constexpr float voiceOutputMakeup = 2.0f;
    const float startMakeup = (1.0f - blockStartSat * 0.18f) * voiceOutputMakeup;
    const float endMakeup = (1.0f - blockEndSat * 0.18f) * voiceOutputMakeup;
    const float invCount = count > 1 ? 1.0f / (float) (count - 1) : 0.0f;
    for (int i = 0; i < count; ++i)
    {
        const float satMakeup = startMakeup + (endMakeup - startMakeup) * (float) i * invCount;
        out[i] += preSatLeft[i] * satMakeup;
        if (outRight != nullptr)
            outRight[i] += preSatRight[i] * satMakeup;
    }
    if (releasing && ampEnv.isActive() == false) clearCurrentNote();
}
