#include "FixtureState.h"

#include <JuceHeader.h>
#include "../../Source/PluginProcessor.h"

namespace audioquality
{
bool FixtureState::hasAutomation() const noexcept
{
    for (const auto& entry : parameters)
        if (entry.second.atBlock >= 0)
            return true;
    return false;
}

ParameterIndex::ParameterIndex (const juce::AudioProcessor& processor)
{
    for (auto* parameter : processor.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
            sortedIds.add (withId->paramID);
    sortedIds.sort (false);
    sortedIds.removeDuplicates (false);
}

bool ParameterIndex::contains (const juce::String& id) const
{
    return sortedIds.contains (id);
}

bool ParameterIndex::set (juce::AudioProcessor& processor, const juce::String& id, float value) const
{
    if (! contains (id))
        return false;
    // getParameters() is the public surface; ParameterID lookup via the APVTS
    // needs the concrete processor type, which this file deliberately keeps out
    // of so the library does not depend on the plugin implementation.
    for (auto* parameter : processor.getParameters())
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter);
        if (withId == nullptr || withId->paramID != id)
            continue;
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (withId);
        if (ranged == nullptr)
            return false;
        withId->setValueNotifyingHost (ranged->convertTo0to1 (value));
        return true;
    }
    return false;
}

namespace
{
bool applyPreset (juce::AudioProcessor& processor, int index, juce::String& error)
{
    auto* hybrid = dynamic_cast<HybridWavetableAudioProcessor*> (&processor);
    if (hybrid == nullptr)
    {
        error = "fixture requested a factory preset on a processor that has no factory bank";
        return false;
    }
    if (index < 0 || index >= hybrid->getFactoryPresetNames().size())
    {
        error = "factory preset index " + juce::String (index) + " is out of range (bank holds "
              + juce::String (hybrid->getFactoryPresetNames().size()) + ")";
        return false;
    }
    hybrid->applyFactoryPreset (index);
    return true;
}

bool applyOne (juce::AudioProcessor& processor, const ParameterIndex& index,
               const juce::String& id, float value, juce::String& error)
{
    if (! index.contains (id))
    {
        error = "unknown parameter id '" + id + "'";
        return false;
    }
    if (! index.set (processor, id, value))
    {
        error = "parameter '" + id + "' is not reachable through the APVTS";
        return false;
    }
    return true;
}
}

bool applyFixtureState (juce::AudioProcessor& processor,
                        const FixtureState& state,
                        const ParameterIndex& index,
                        juce::String& error)
{
    if (state.factoryPresetIndex >= 0 && ! applyPreset (processor, state.factoryPresetIndex, error))
        return false;

    // Static settings only. Automation values wait for their block so a sweep
    // really sweeps instead of rendering the final value from the first block.
    for (const auto& entry : state.parameters)
        if (entry.second.atBlock < 0 && ! applyOne (processor, index, entry.first, entry.second.value, error))
            return false;
    return true;
}

bool applyAutomationForBlock (juce::AudioProcessor& processor,
                              const FixtureState& state,
                              const ParameterIndex& index,
                              int blockIndex,
                              juce::String& error)
{
    for (const auto& entry : state.parameters)
    {
        if (entry.second.atBlock < 0 || entry.second.atBlock > blockIndex)
            continue;
        if (! applyOne (processor, index, entry.first, entry.second.value, error))
            return false;
    }
    return true;
}

juce::String describeState (const FixtureState& state)
{
    juce::String text;
    text << "preset=" << state.factoryPresetIndex;
    for (const auto& entry : state.parameters)
    {
        text << ";" << entry.first << "="
             << juce::String (entry.second.value, 6);
        if (entry.second.atBlock >= 0)
            text << "@" << entry.second.atBlock;
    }
    return text;
}

}
