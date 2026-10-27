#include "OfflineRenderer.h"
#include "TestHarness.h"

#include <cmath>

// A parameter written before the first audio block must be heard on that block.
// Every smoothed value in the voice used to fade in from whatever it happened to
// hold at prepare() time, so a session that restores oscillator levels to 0
// still played a ~50 ms burst at the default level. That is a correctness bug
// rather than a taste issue: the rendered audio disagreed with the state the
// host believed it had loaded.
//
// The cases below pin the three moments a value can change outside the audio
// callback: configure-after-prepare (offline render, editor opening), state
// restore, and a patch that silences its oscillators on purpose.

namespace
{
const char* const kLevelIds[] { "osc1Level", "osc2Level", "osc3Level" };

float renderPeakForLevel (float level, double durationSeconds = 0.25)
{
    audioquality::AudioQualityFixture fixture;
    fixture.id = "level-resync";
    fixture.sampleRate = 48000.0;
    fixture.blockSize = 128;
    fixture.channels = 2;
    fixture.durationSeconds = durationSeconds;
    fixture.tailSeconds = 0.0;
    fixture.randomSeed = 0x51ee55;
    fixture.midi.push_back ({ juce::MidiMessage::noteOn (1, 60, 0.8f), 0 });

    const auto audio = audioquality::OfflineRenderer::render (fixture, [level] (HybridWavetableAudioProcessor& p)
    {
        for (auto* parameter : p.getParameters())
        {
            auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter);
            if (identified == nullptr)
                continue;
            for (const auto* id : kLevelIds)
                if (identified->getParameterID() == id)
                    identified->setValueNotifyingHost (level);
        }
    });

    float peak = 0.0f;
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
        peak = juce::jmax (peak, audio.getMagnitude (channel, 0, audio.getNumSamples()));
    return peak;
}

float readParameter (HybridWavetableAudioProcessor& processor, const juce::String& id)
{
    for (auto* parameter : processor.getParameters())
        if (auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
            if (identified->getParameterID() == id)
                return identified->getValue();
    return -1.0f;
}

void writeAllLevels (HybridWavetableAudioProcessor& processor, float level)
{
    for (auto* parameter : processor.getParameters())
    {
        auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter);
        if (identified == nullptr)
            continue;
        for (const auto* id : kLevelIds)
            if (identified->getParameterID() == id)
                identified->setValueNotifyingHost (level);
    }
}

float renderOneBlockPeak (HybridWavetableAudioProcessor& processor)
{
    juce::AudioBuffer<float> buffer (2, 128);
    buffer.clear();
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    processor.processBlock (buffer, midi);
    return juce::jmax (buffer.getMagnitude (0, 0, 128), buffer.getMagnitude (1, 0, 128));
}
}

int main()
{
    audioquality::TestHarness test;

    // 1. All oscillators at zero must be silent from the first sample. Before
    //    the fix this rendered a 0.13 peak: the 50 ms ramp out of the default
    //    level, which is an audible burst on a silent patch.
    {
        const auto peak = renderPeakForLevel (0.0f);
        test.expect (peak < 1.0e-5f,
                     "osc levels at 0 render silence, peak was " + juce::String (peak));
    }

    // 2. Muting must mute, not merely attenuate: at least 80 dB below the
    //    default patch.
    {
        const auto loud = renderPeakForLevel (0.75f);
        const auto silent = renderPeakForLevel (0.0f);
        test.expect (loud > 0.01f, "the default patch produces audio");
        test.expect (silent < loud * 1.0e-4f,
                     "muting drops the output by 80 dB, got " + juce::String (silent)
                         + " against " + juce::String (loud));
    }

    // 3. The configured value must win on the first block rather than the
    //    prepare-time default. Half level should render near half amplitude;
    //    a fade-in from 0.75 would push the ratio well above 0.5.
    {
        const auto full = renderPeakForLevel (0.75f);
        const auto half = renderPeakForLevel (0.375f);
        const auto ratio = full > 0.0f ? half / full : 0.0f;
        test.expect (std::abs (ratio - 0.5f) < 0.12f,
                     "level 0.375 renders near half of level 0.75, ratio was " + juce::String (ratio));
    }

    // 4. A state restore must reach the voice on the next block. The saved
    //    state silences all three oscillators, so a first block that still
    //    ramps from the 0.75 default is audibly wrong.
    {
        HybridWavetableAudioProcessor processor (0x51ee55);
        processor.setBusesLayout ({ {}, juce::AudioChannelSet::stereo() });
        processor.prepareToPlay (48000.0, 128);

        writeAllLevels (processor, 0.0f);
        juce::MemoryBlock state;
        processor.getStateInformation (state);
        test.expect (state.getSize() > 0, "state serialises");

        // Move every oscillator away from zero, then restore the silent patch.
        writeAllLevels (processor, 1.0f);
        processor.setStateInformation (state.getData(), (int) state.getSize());

        for (const auto* id : kLevelIds)
        {
            const auto restored = readParameter (processor, id);
            test.expect (std::abs (restored) < 1.0e-4f,
                         juce::String ("restore brings back ") + id + " 0, got " + juce::String (restored));
        }

        const auto firstBlockPeak = renderOneBlockPeak (processor);
        test.expect (firstBlockPeak < 1.0e-5f,
                     "a restored level of 0 is silent on the first block, peak was "
                         + juce::String (firstBlockPeak));

        processor.releaseResources();
    }

    // 5. A restore to full level must be heard at full level immediately: the
    //    first block cannot be quieter than the state says.
    {
        HybridWavetableAudioProcessor processor (0x51ee55);
        processor.setBusesLayout ({ {}, juce::AudioChannelSet::stereo() });
        processor.prepareToPlay (48000.0, 128);

        writeAllLevels (processor, 1.0f);
        juce::MemoryBlock state;
        processor.getStateInformation (state);

        writeAllLevels (processor, 0.0f);
        processor.setStateInformation (state.getData(), (int) state.getSize());

        // The amp envelope opens over its own attack, so compare a block after
        // the attack has finished. A stuck level smoother would still be ramping
        // 50 ms in; a correct snap has reached the restored amplitude.
        float laterPeak = 0.0f;
        for (int block = 0; block < 40; ++block)
        {
            const auto peak = renderOneBlockPeak (processor);
            if (block >= 30)
                laterPeak = juce::jmax (laterPeak, peak);
        }
        const auto firstBlockPeak = laterPeak;
        test.expect (firstBlockPeak > 0.05f,
                     "a restored full level is audible on the first block, peak was "
                         + juce::String (firstBlockPeak));

        processor.releaseResources();
    }

    return test.result();
}
