#include "TestHarness.h"
#include "FixtureManifest.h"
#include "FixtureState.h"
#include "Metrics.h"
#include "OfflineRenderer.h"

#include <cmath>
#include <map>
#include <vector>

// A fixture manifest is only worth collecting if its fixtures actually differ.
// The v1 manifest carried 27 fixtures whose parameter sets were never applied,
// so eleven of them rendered bit-identical audio under different names: a
// preset named FIFTHS came out silent, a 32-note chord and a 128-voice stress
// test were the same file. The reports looked complete. Nothing was being
// measured.
//
// This gate re-renders every fixture through exactly the pipeline the quality
// runner uses - same manifest parse, same state application, same renderer,
// same metrics - and fails on the three ways that failure mode reappears:
//
//   1. two differently-named fixtures whose audio is the same,
//   2. a fixture that renders nothing unless it is explicitly called silent,
//   3. a fixture whose level sits under the noise floor the metrics cannot
//      resolve, where "same" and "different" are both meaningless.

namespace
{
constexpr double kSilentDbFS = -120.0;   // at or below this the fixture is "silent"
constexpr double kAudibleDbFS = -90.0;   // anything not called silent must clear this

juce::File resolveExistingPath (const juce::String& value)
{
    if (value.startsWithChar ('/'))
        return juce::File (value);
    auto directory = juce::File::getCurrentWorkingDirectory();
    for (int depth = 0; depth < 8; ++depth)
    {
        const auto candidate = directory.getChildFile (value);
        if (candidate.exists())
            return candidate;
        const auto parent = directory.getParentDirectory();
        if (parent == directory)
            break;
        directory = parent;
    }
    return juce::File::getCurrentWorkingDirectory().getChildFile (value);
}

// Two renders count as duplicates when their per-sample PCM matches. Compared
// as exact values rather than by a "close enough" metric: the defect being
// guarded produced bit-identical buffers, and a tolerance would quietly accept
// the near-duplicates (a one-unit parameter nudge) that the manifest is
// supposed to make meaningful too.
bool samePcm (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;
    for (int channel = 0; channel < a.getNumChannels(); ++channel)
        if (std::memcmp (a.getReadPointer (channel), b.getReadPointer (channel),
                         sizeof (float) * (size_t) a.getNumSamples()) != 0)
            return false;
    return true;
}

double peakDbFS (const audioquality::AudioMetrics& metrics)
{
    return metrics.samplePeakDbFS;
}

bool isSilent (const audioquality::AudioMetrics& metrics)
{
    // -infinity is the silent case; anything that is not finite is reported
    // separately by the finite check below.
    return ! (peakDbFS (metrics) > kSilentDbFS);
}
}

int main()
{
    audioquality::TestHarness test;

    const auto manifestFile = resolveExistingPath ("Tests/AudioQuality/fixture-manifest.json");
    test.expect (manifestFile.existsAsFile(),
                 "fixture manifest is readable at " + manifestFile.getFullPathName());
    if (! manifestFile.existsAsFile())
        return test.result();

    audioquality::FixtureManifest manifest;
    std::vector<audioquality::ManifestError> errors;
    test.expect (manifest.load (manifestFile, errors), "fixture manifest parses");
    for (const auto& error : errors)
        test.expect (false, "manifest error: " + error.where() + " " + error.message);
    if (errors.size() > 0)
        return test.result();

    const auto& entries = manifest.fixtures();
    test.expect (entries.size() > 0, "manifest declares fixtures, found " + juce::String ((int) entries.size()));
    if (entries.empty())
        return test.result();

    // Render each fixture with its own single build configuration. Comparing
    // across the expanded matrix would report block-size invariance, which is
    // a different property with its own gate; here the question is whether two
    // named fixtures are distinguishable at all.
    std::map<juce::String, juce::AudioBuffer<float>> rendered;
    std::map<juce::String, audioquality::AudioMetrics> metrics;

    for (const auto& entry : entries)
    {
        juce::String stateError;
        const auto configure = [&] (HybridWavetableAudioProcessor& processor)
        {
            audioquality::ParameterIndex index (processor);
            audioquality::applyManifestState (processor, entry, index, stateError);
        };
        const auto onBlock = [&] (HybridWavetableAudioProcessor& processor, int blockIndex)
        {
            audioquality::ParameterIndex index (processor);
            audioquality::applyAutomationForBlock (processor, entry.state, index, blockIndex, stateError);
        };

        auto audio = entry.state.hasAutomation()
            ? audioquality::OfflineRenderer::render (entry.audio, configure, onBlock)
            : audioquality::OfflineRenderer::render (entry.audio, configure);

        test.expect (stateError.isEmpty(),
                     "fixture " + entry.audio.id + " applies its declared state: " + stateError);

        auto measured = audioquality::measureAudio (audio, entry.audio.sampleRate);
        test.expect (measured.finite, "fixture " + entry.audio.id + " produces finite audio");

        rendered[entry.audio.id] = std::move (audio);
        metrics[entry.audio.id] = measured;
    }

    // (2) and (3): every fixture either says it is silent or is audibly present.
    for (const auto& entry : entries)
    {
        const auto& id = entry.audio.id;
        const auto& measured = metrics.at (id);
        if (! measured.finite)
            continue;   // already reported above

        // "silence" is the one fixture whose purpose is to render nothing. Any
        // other fixture that produced silence lost its parameter state or its
        // notes on the way to the renderer.
        if (id == "silence")
        {
            test.expect (isSilent (measured),
                         "the silence fixture renders silence, peak was "
                             + juce::String (peakDbFS (measured)) + " dBFS");
            continue;
        }

        test.expect (! isSilent (measured),
                     "fixture " + id + " is not called silent but renders "
                         + juce::String (peakDbFS (measured)) + " dBFS");
        test.expect (peakDbFS (measured) > kAudibleDbFS,
                     "fixture " + id + " must clear " + juce::String (kAudibleDbFS)
                         + " dBFS to be measurable, peak was " + juce::String (peakDbFS (measured)) + " dBFS");
    }

    // (1): no two differently-named fixtures may render the same audio.
    int comparedPairs = 0;
    for (std::size_t first = 0; first < entries.size(); ++first)
    {
        for (std::size_t second = first + 1; second < entries.size(); ++second)
        {
            const auto& left = entries[first].audio.id;
            const auto& right = entries[second].audio.id;
            const auto& leftAudio = rendered.at (left);
            const auto& rightAudio = rendered.at (right);

            // Fixtures of different length or channel count are trivially
            // distinct; only same-shape renders can hide behind each other.
            ++comparedPairs;
            if (! samePcm (leftAudio, rightAudio))
                continue;

            // Two fixtures that both render silence are covered by the silence
            // rule above: only the fixture named silence is allowed to be
            // silent at all, so a silent duplicate is already a failure.
            test.expect (false, "fixtures " + left + " and " + right
                                    + " render identical audio");
        }
    }

    test.expect (comparedPairs > 0, "the gate compared at least one fixture pair");
    std::cout << "compared " << comparedPairs << " fixture pairs across "
              << entries.size() << " fixtures" << std::endl;

    return test.result();
}
