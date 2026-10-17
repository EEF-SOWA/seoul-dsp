#pragma once

#include <JuceHeader.h>

#include <array>
#include <cmath>
#include <vector>

// Stereo feedback-delay-network reverb. Replaces juce::dsp::Reverb, whose
// Freeverb comb bank rings at fixed 25-31 ms lengths and reads metallic on a
// sustained tail.
//
// Eight fixed delay lines feed back through a Hadamard matrix, each line
// carrying an RT60-mapped loop gain and a one-pole damping filter, and each
// read tap drifts a few samples under a slow LFO so the tail diffuses instead
// of fluttering. The lengths themselves never move, so room-size automation
// cannot pitch-shift the tail.
//
// The parameter contract keeps juce::dsp::Reverb's semantics so the processor
// code is unchanged: roomSize maps to decay time (which is what JUCE's comb
// feedback already encoded), damping to the in-loop low-pass, wetLevel and
// dryLevel mix at the output, freezeMode holds the tail.
class FdnReverb
{
public:
    struct Parameters
    {
        float roomSize = 0.5f;
        float damping = 0.5f;
        float wetLevel = 0.33f;
        float dryLevel = 0.4f;
        float width = 1.0f;
        float freezeMode = 0.0f;
    };

    void prepare (const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate;
        modulationDepth = 8.0 * sampleRate / 44100.0;
        for (int line = 0; line < numLines; ++line)
        {
            const int delay = juce::jmax (1, (int) std::lround (baseDelays[(size_t) line] * sampleRate / 44100.0));
            delays[(size_t) line] = delay;
            const int capacity = (int) std::ceil ((double) delay + 2.0 * modulationDepth + 8.0);
            buffers[(size_t) line].assign ((size_t) capacity, 0.0f);
            writeIndex[(size_t) line] = 0;
            modPhase[(size_t) line] = (double) line * 0.7; // decorrelate the LFOs
            modIncrement[(size_t) line] = juce::MathConstants<double>::twoPi
                                          * baseModRates[(size_t) line] / sampleRate;
        }
        reset();
        setParameters (parameters);
    }

    void reset() noexcept
    {
        for (auto& buffer : buffers)
            std::fill (buffer.begin(), buffer.end(), 0.0f);
        writeIndex.fill (0);
        dampState.fill (0.0f);
    }

    void setParameters (const Parameters& next) noexcept
    {
        parameters = next;
        const float roomSize = juce::jlimit (0.0f, 1.0f, parameters.roomSize);
        const float damping = juce::jlimit (0.0f, 1.0f, parameters.damping);
        const bool frozen = parameters.freezeMode > 0.5f;

        // roomSize spans 0.15 s to 6.0 s of RT60, the same role it plays on the
        // Freeverb comb feedback it replaces.
        const double t60 = 0.15 + 5.85 * (double) roomSize;
        for (int line = 0; line < numLines; ++line)
            feedbackGain[(size_t) line] = (float) (frozen ? 0.9999
                                                          : std::pow (10.0, -3.0 * (double) delays[(size_t) line]
                                                                                / (t60 * sampleRate)));
        // damping 0 keeps the loop bright, 1 pulls it down to ~200 Hz.
        const double cutoff = frozen ? 18000.0
                                     : 18000.0 * std::pow (200.0 / 18000.0, (double) damping);
        dampCoefficient = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi
                                                   * cutoff / sampleRate));
    }

    void process (const juce::dsp::ProcessContextReplacing<float>& context) noexcept
    {
        auto& block = context.getOutputBlock();
        const int numSamples = (int) block.getNumSamples();
        const int channels = juce::jmin (2, (int) block.getNumChannels());
        const float dry = juce::jlimit (0.0f, 1.0f, parameters.dryLevel);
        const float wet = juce::jlimit (0.0f, 1.0f, parameters.wetLevel);

        for (int sample = 0; sample < numSamples; ++sample)
        {
            const float inLeft = block.getSample (0, sample);
            const float inRight = channels > 1 ? block.getSample (1, sample) : 0.0f;
            const float input = 0.25f * (inLeft + inRight);

            std::array<float, numLines> taps {};
            for (int line = 0; line < numLines; ++line)
            {
                auto& buffer = buffers[(size_t) line];
                const int capacity = (int) buffer.size();
                double read = (double) writeIndex[(size_t) line] - (double) delays[(size_t) line]
                              - modulationDepth - modulationDepth * std::sin (modPhase[(size_t) line]);
                if (read < 0.0)
                    read += (double) capacity;
                const int i0 = (int) read;
                const int i1 = (i0 + 1) % capacity;
                const float frac = (float) (read - (double) i0);
                taps[(size_t) line] = buffer[(size_t) i0] + frac * (buffer[(size_t) i1] - buffer[(size_t) i0]);

                modPhase[(size_t) line] += modIncrement[(size_t) line];
                if (modPhase[(size_t) line] >= juce::MathConstants<double>::twoPi)
                    modPhase[(size_t) line] -= juce::MathConstants<double>::twoPi;
            }

            // Orthogonal Hadamard tap patterns give a decorrelated stereo tail
            // from the shared network.
            const float wetLeft = (taps[0] - taps[1] + taps[2] - taps[3]
                                   + taps[4] - taps[5] + taps[6] - taps[7]) * 0.25f;
            const float wetRight = (taps[0] + taps[1] - taps[2] - taps[3]
                                    + taps[4] + taps[5] - taps[6] - taps[7]) * 0.25f;

            hadamard (taps);
            for (int line = 0; line < numLines; ++line)
            {
                const float fed = taps[(size_t) line] * feedbackGain[(size_t) line];
                dampState[(size_t) line] += dampCoefficient * (fed - dampState[(size_t) line]);
                auto& buffer = buffers[(size_t) line];
                buffer[(size_t) writeIndex[(size_t) line]] = input + dampState[(size_t) line];
                writeIndex[(size_t) line] = (writeIndex[(size_t) line] + 1) % (int) buffer.size();
            }

            block.setSample (0, sample, inLeft * dry + wetLeft * wet);
            if (channels > 1)
                block.setSample (1, sample, inRight * dry + wetRight * wet);
        }
    }

private:
    static constexpr int numLines = 8;
    // Co-prime comb lengths, 21-53 ms at 44.1 kHz, scaled with the sample rate
    // so the RT60 mapping holds from 44.1 kHz to 192 kHz.
    static constexpr std::array<double, numLines> baseDelays
        { 947.0, 1151.0, 1361.0, 1553.0, 1741.0, 1973.0, 2137.0, 2357.0 };
    static constexpr std::array<double, numLines> baseModRates
        { 0.19, 0.23, 0.27, 0.31, 0.37, 0.41, 0.47, 0.53 };

    // Normalised Hadamard feedback: energy-preserving mixing so every line
    // feeds every other line without a loop-gain buildup.
    static void hadamard (std::array<float, numLines>& v) noexcept
    {
        for (int span = 1; span < numLines; span <<= 1)
            for (int base = 0; base < numLines; base += 2 * span)
                for (int k = 0; k < span; ++k)
                {
                    const float x = v[(size_t) (base + k)];
                    const float y = v[(size_t) (base + k + span)];
                    v[(size_t) (base + k)] = x + y;
                    v[(size_t) (base + k + span)] = x - y;
                }
        constexpr float scale = 0.3535533905932738f; // 1 / sqrt(8)
        for (auto& x : v)
            x *= scale;
    }

    double sampleRate = 44100.0;
    double modulationDepth = 8.0;
    Parameters parameters;
    std::array<std::vector<float>, numLines> buffers;
    std::array<int, numLines> delays {};
    std::array<int, numLines> writeIndex {};
    std::array<double, numLines> modPhase {};
    std::array<double, numLines> modIncrement {};
    std::array<float, numLines> feedbackGain {};
    std::array<float, numLines> dampState {};
    float dampCoefficient = 0.0f;
};
