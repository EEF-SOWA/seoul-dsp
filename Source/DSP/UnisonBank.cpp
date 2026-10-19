#include "UnisonBank.h"

std::array<UnisonLane, 8> makeUnisonLayout (int count,
                                            float detuneCents,
                                            float stereoSpread) noexcept
{
    std::array<UnisonLane, 8> lanes {};
    const auto active = juce::jlimit (1, 8, count);
    const auto detune = juce::jmax (0.0f, detuneCents);
    const auto spread = juce::jlimit (0.0f, 1.0f, stereoSpread);
    for (int index = 0; index < active; ++index)
    {
        const auto position = active == 1 ? 0.0f : 2.0f * (float) index / (float) (active - 1) - 1.0f;
        // A single lane keeps the pure layout centred, while the oscillator's
        // legacy spread control still provides its intentional stereo image.
        const auto pan = juce::jlimit (-1.0f, 1.0f, active == 1 ? spread : position * spread);
        lanes[(size_t) index] = { position * detune, position * spread,
                                  1.0f / std::sqrt ((float) active),
                                  std::exp2 (position * detune * 0.01f / 12.0f),
                                  std::sqrt (0.5f * (1.0f - pan)),
                                  std::sqrt (0.5f * (1.0f + pan)) };
    }
    return lanes;
}

void OscillatorUnisonBank::prepare (double sampleRate) noexcept
{
    for (auto& oscillator : oscillators)
        oscillator.prepare (sampleRate);
    for (auto& oscillator : previousOscillators)
        oscillator.prepare (sampleRate);
    unisonFadeLength = juce::jmax (1, (int) (0.005 * sampleRate));
    unisonFadeSamplesRemaining = 0;
    cachedCount = -1;
}

void OscillatorUnisonBank::resetPhases() noexcept
{
    for (auto& oscillator : oscillators)
        oscillator.reset();
    unisonFadeSamplesRemaining = 0;
    cachedCount = -1;
}

void OscillatorUnisonBank::setRandomPhases (RealtimeRandom& random, float amount) noexcept
{
    const auto normalizedAmount = juce::jlimit (0.0f, 1.0f, amount);
    for (auto& oscillator : oscillators)
        oscillator.setPhase (random.nextUnitFloat() * normalizedAmount);
    unisonFadeSamplesRemaining = 0;
    cachedCount = -1;
}

void OscillatorUnisonBank::processStereo (const WavetableData& table, int count, float frequency,
                                          float position, float detuneCents, float stereoSpread,
                                          float& left, float& right) noexcept
{
    left = 0.0f;
    right = 0.0f;
    const auto active = juce::jlimit (1, 8, count);
    const auto detune = juce::jmax (0.0f, detuneCents);
    const auto spread = juce::jlimit (0.0f, 1.0f, stereoSpread);
    // Detune/spread change at block rate at most; rebuild the lane layout only
    // when one of them actually moved instead of on every audio sample.
    if (count != cachedCount || detune != cachedDetuneCents || spread != cachedStereoSpread)
    {
        if (cachedCount > 0 && active != cachedCount)
        {
            previousOscillators = oscillators;
            previousLanes = cachedLanes;
            previousCount = juce::jlimit (1, 8, cachedCount);
            unisonFadeSamplesRemaining = unisonFadeLength;
            const float basePhase = oscillators[0].getPhase();
            for (int index = previousCount; index < active; ++index)
                oscillators[(size_t) index].setPhase (
                    std::fmod (basePhase + (float) index * 0.61803398875f, 1.0f));
        }
        cachedLanes = makeUnisonLayout (active, detune, spread);
        cachedCount = count;
        cachedDetuneCents = detune;
        cachedStereoSpread = spread;
    }
    // Frame pair and cosine blend are shared by every lane in this bank, so
    // they are computed once per sample rather than once per lane.
    int frameA = 0, frameB = 0;
    float blendFrac = 0.0f;
    WavetableOscillator::computeFrameBlend (position, frameA, frameB, blendFrac);
    for (int index = 0; index < active; ++index)
    {
        const auto& lane = cachedLanes[(size_t) index];
        auto& oscillator = oscillators[(size_t) index];
        oscillator.setFrequency (frequency * lane.frequencyRatio);
        const auto value = oscillator.processFrames (table, frameA, frameB, blendFrac) * lane.gain;
        left += value * lane.leftGain;
        right += value * lane.rightGain;
    }
    if (unisonFadeSamplesRemaining > 0)
    {
        float prevLeft = 0.0f, prevRight = 0.0f;
        for (int index = 0; index < previousCount; ++index)
        {
            const auto& lane = previousLanes[(size_t) index];
            auto& oscillator = previousOscillators[(size_t) index];
            oscillator.setFrequency (frequency * lane.frequencyRatio);
            const auto value = oscillator.processFrames (table, frameA, frameB, blendFrac) * lane.gain;
            prevLeft += value * lane.leftGain;
            prevRight += value * lane.rightGain;
        }
        const float t = 1.0f - (float) unisonFadeSamplesRemaining / (float) unisonFadeLength;
        left = prevLeft + (left - prevLeft) * t;
        right = prevRight + (right - prevRight) * t;
        --unisonFadeSamplesRemaining;
    }
}
