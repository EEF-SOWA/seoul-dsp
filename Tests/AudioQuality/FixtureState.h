#pragma once

// Fixture state: the part of a quality fixture that decides *what the plugin
// is set to* rather than when it plays.
//
// History: the runner used to render every fixture with the plugin's stock
// defaults. `unison-1` through `unison-8`, `pulse-25` through `pulse-75` and
// the drift fixtures therefore produced byte-identical audio, and nothing in
// the report said so. This type carries the settings into the render, and
// `stateHash` folds them into `parameterStateHash` so a golden recorded under
// one setting can never silently pass under another.

#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include <vector>

namespace audioquality
{
struct ParameterSetting
{
    float value = 0.0f;
    // Block index at which the value is written, or -1 before the first block.
    // Set by manifest automation; plain settings leave it alone.
    int atBlock = -1;
};

struct FixtureState
{
    // -1 means "leave the plugin at its default patch".
    int factoryPresetIndex = -1;
    std::map<juce::String, ParameterSetting> parameters;

    bool isEmpty() const noexcept { return factoryPresetIndex < 0 && parameters.empty(); }
    bool hasAutomation() const noexcept;
};

// Resolves the processor's real parameter ids, so a typo in a manifest is a
// hard error instead of a silently ignored setting.
class ParameterIndex
{
public:
    explicit ParameterIndex (const juce::AudioProcessor& processor);

    bool contains (const juce::String& id) const;
    // Applies one real-unit value. Returns false when the id is unknown or the
    // processor holds no matching parameter.
    bool set (juce::AudioProcessor& processor, const juce::String& id, float value) const;

    const juce::StringArray& ids() const noexcept { return sortedIds; }

private:
    juce::StringArray sortedIds;
};

// Applies preset first, then explicit parameters (parameters win), which is
// what a manifest author expects when they say "SATURATE preset, but open the
// filter". Calls convertTo0to1 via the parameter, so the value lands on the
// same grid a host automation write would use.
bool applyFixtureState (juce::AudioProcessor& processor,
                        const FixtureState& state,
                        const ParameterIndex& index,
                        juce::String& error);

// Applies whatever is due at this block (automation) without touching the rest.
bool applyAutomationForBlock (juce::AudioProcessor& processor,
                              const FixtureState& state,
                              const ParameterIndex& index,
                              int blockIndex,
                              juce::String& error);

// Stable text for hashing. Sorted by id so map order never matters, and the
// float formatting keeps enough digits to tell 12.5 cents from 12.6.
juce::String describeState (const FixtureState& state);
}
