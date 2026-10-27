#pragma once

// Reading and expansion of the offline quality fixture manifest.
//
// Split out of AudioQualityRunner.cpp so the runner and the distinctness gate
// resolve fixtures through exactly the same code. Two implementations would
// drift, and the gate would end up vouching for a pipeline the runner does not
// use.

#include "AudioQualityTypes.h"
#include "FixtureState.h"

#include <juce_core/juce_core.h>
#include <vector>

namespace audioquality
{
struct ManifestFixture
{
    AudioQualityFixture audio;
    FixtureState state;
    // Parameter ids used by this fixture, declared or automated. Handed to the
    // runner so it can resolve them against the processor once instead of
    // rebuilding an index per fixture.
    juce::StringArray usedParameterIds;
    juce::StringArray groups;
};

// A manifest-level problem (bad schema, unknown parameter id, out-of-range
// preset). Reported with exit code 2, never as a quiet skip.
struct ManifestError
{
    juce::String fixtureId;
    juce::String message;
    juce::String where() const { return fixtureId.isNotEmpty() ? fixtureId + ": " + message : message; }
};

class FixtureManifest
{
public:
    static constexpr int supportedSchemaVersion = 2;

    // Returns false and fills `errors` when the document cannot be used at all
    // (unreadable, wrong schema version, no fixtures array, malformed binding).
    bool load (const juce::File& file, std::vector<ManifestError>& errors);

    const std::vector<ManifestFixture>& fixtures() const noexcept { return parsed; }
    int schemaVersion() const noexcept { return schema; }
    // Every parameter id any fixture touches, sorted, so a caller can resolve
    // the whole set in one pass.
    const juce::StringArray& allParameterIds() const noexcept { return everyParameterId; }

private:
    std::vector<ManifestFixture> parsed;
    juce::StringArray everyParameterId;
    int schema = 0;
};

// Same expansion the runner renders: the fixture crossed with the matrix.
std::vector<AudioQualityFixture> expandFixtures (const AudioQualityFixture& source,
                                                 const juce::String& matrix);

// Applies a parsed fixture's state to a prepared processor. `index` must have
// been built from that processor type.
bool applyManifestState (juce::AudioProcessor& processor,
                         const ManifestFixture& fixture,
                         const ParameterIndex& index,
                         juce::String& error);
}
