#include "OfflineRenderer.h"

#include <algorithm>

namespace audioquality
{
juce::AudioBuffer<float> OfflineRenderer::render (const AudioQualityFixture& fixture,
                                                   const std::function<void (HybridWavetableAudioProcessor&)>& configure,
                                                   const std::function<void (HybridWavetableAudioProcessor&, int)>& onBlock)
{
    const auto channels = juce::jlimit (1, 2, fixture.channels);
    const auto sampleRate = fixture.sampleRate > 0.0 ? fixture.sampleRate : 48000.0;
    const auto blockSize = juce::jmax (1, fixture.blockSize);
    const auto renderSeconds = juce::jmax (0.0, fixture.durationSeconds + fixture.tailSeconds);
    const auto totalSamples = juce::jmax (0, (int) std::ceil (renderSeconds * sampleRate));
    juce::AudioBuffer<float> result (channels, totalSamples);
    result.clear();

    HybridWavetableAudioProcessor processor (fixture.randomSeed);
    const auto busSet = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    processor.setBusesLayout ({ {}, busSet });
    // Configure before preparing. prepareToPlay() seeds every smoother - the
    // output gain, master width and the voice parameters - from whatever the
    // processor holds at that moment, so applying the preset afterwards left
    // each of them ramping from its default for the first 50 ms while the note
    // was already sounding. That made the first 50 ms of every render up to
    // 12 dB hot and made onset measurements depend on the render order rather
    // than on the patch.
    if (configure)
        configure (processor);
    processor.prepareToPlay (sampleRate, blockSize);

    std::vector<MidiEventSpec> events = fixture.midi;
    std::stable_sort (events.begin(), events.end(), [] (const auto& lhs, const auto& rhs)
    {
        return lhs.sampleOffset < rhs.sampleOffset;
    });

    size_t nextEvent = 0;
    int blockIndex = 0;
    for (int absoluteStart = 0; absoluteStart < totalSamples; absoluteStart += blockSize)
    {
        const auto samplesThisBlock = juce::jmin (blockSize, totalSamples - absoluteStart);
        juce::AudioBuffer<float> block (channels, samplesThisBlock);
        block.clear();
        juce::MidiBuffer midi;
        // Runs on the caller's thread before the block is rendered, so a test
        // can step a parameter between blocks and observe the transition.
        if (onBlock)
            onBlock (processor, blockIndex);
        while (nextEvent < events.size() && events[nextEvent].sampleOffset < absoluteStart)
            ++nextEvent;
        auto eventCursor = nextEvent;
        while (eventCursor < events.size() && events[eventCursor].sampleOffset < absoluteStart + samplesThisBlock)
        {
            const auto localOffset = juce::jmax (0, events[eventCursor].sampleOffset - absoluteStart);
            midi.addEvent (events[eventCursor].message, localOffset);
            ++eventCursor;
        }
        nextEvent = eventCursor;
        processor.processBlock (block, midi);
        for (int channel = 0; channel < channels; ++channel)
            result.copyFrom (channel, absoluteStart, block, channel, 0, samplesThisBlock);
        ++blockIndex;
    }
    processor.releaseResources();
    return result;
}
}
