#include "FixtureManifest.h"

#include <JuceHeader.h>
#include "../../Source/PluginProcessor.h"

namespace audioquality
{
namespace
{
bool readNumber (const juce::var& value, double& number);

const juce::var getProperty (juce::DynamicObject* object, const char* name, const juce::var& fallback = {})
{
    return object != nullptr ? object->getProperty (name) : fallback;
}

AudioQualityFixture audioFromVar (const juce::var& value)
{
    AudioQualityFixture fixture;
    if (auto* object = value.getDynamicObject())
    {
        fixture.id = getProperty (object, "id", "unnamed").toString();
        double sampleRate = 48000.0;
        double duration = 2.0;
        double tail = 0.5;
        readNumber (getProperty (object, "sampleRate", 48000), sampleRate);
        readNumber (getProperty (object, "durationSeconds", 2.0), duration);
        readNumber (getProperty (object, "tailSeconds", 0.5), tail);
        fixture.sampleRate = sampleRate;
        fixture.durationSeconds = duration;
        fixture.tailSeconds = tail;
        fixture.blockSize = (int) getProperty (object, "blockSize", 128);
        fixture.channels = (int) getProperty (object, "channels", 2);
        fixture.randomSeed = (std::uint32_t) (juce::int64) getProperty (object, "seed", 0x53454f55);
        if (auto* midi = getProperty (object, "midi").getArray())
            for (const auto& event : *midi)
                if (auto* eventObject = event.getDynamicObject())
                {
                    const auto type = getProperty (eventObject, "type").toString();
                    const auto note = (int) getProperty (eventObject, "note", 60);
                    const auto velocity = (float) getProperty (eventObject, "velocity", 0.8);
                    const auto sample = (int) getProperty (eventObject, "sample", 0);
                    auto message = type == "noteOff" ? juce::MidiMessage::noteOff (1, note)
                                                       : juce::MidiMessage::noteOn (1, note, velocity);
                    fixture.midi.push_back ({ message, sample });
                }
    }
    return fixture;
}

// Resolves a preset name against the running plugin's bank. Names are the
// stable spelling: the bank order is an implementation detail, and a numeric
// index in a manifest silently retargets if the bank is ever reordered.
bool resolvePresetName (const juce::String& name, int& index, juce::String& message)
{
    const auto& names = HybridWavetableAudioProcessor::getFactoryPresetNames();
    for (int i = 0; i < names.size(); ++i)
    {
        // "01 // NEON PULSE" also answers to "NEON PULSE" and "neon pulse".
        const auto trimmed = names[i].fromFirstOccurrenceOf ("//", false, false).trim();
        if (name.equalsIgnoreCase (names[i]) || name.equalsIgnoreCase (trimmed))
        {
            index = i;
            return true;
        }
    }
    message = "unknown factory preset '" + name + "' (bank holds " + names.joinIntoString (", ") + ")";
    return false;
}

bool readNumber (const juce::var& value, double& number)
{
    if (value.isDouble() || value.isInt() || value.isInt64() || value.isBool())
    {
        number = (double) value;
        return true;
    }
    if (value.isString())
    {
        // Strings are accepted so a manifest can write "12000" when that reads
        // better, but only when the whole string is a number. A typo must be an
        // error, not a silent zero.
        const auto text = value.toString().trim();
        if (text.isEmpty() || ! text.containsAnyOf ("0123456789"))
            return false;
        for (const auto character : text)
            if (! juce::String ("0123456789+-.eE").containsChar (character))
                return false;
        number = text.getDoubleValue();
        return true;
    }
    return false;
}
}

bool FixtureManifest::load (const juce::File& file, std::vector<ManifestError>& errors)
{
    parsed.clear();
    everyParameterId.clear();
    schema = 0;

    if (! file.existsAsFile())
    {
        errors.push_back ({ {}, "manifest not found: " + file.getFullPathName() });
        return false;
    }
    const auto document = juce::JSON::parse (file.loadFileAsString());
    auto* root = document.getDynamicObject();
    if (root == nullptr)
    {
        errors.push_back ({ {}, "manifest is not a JSON object" });
        return false;
    }
    schema = (int) root->getProperty ("schemaVersion");
    if (schema != supportedSchemaVersion)
    {
        errors.push_back ({ {}, "unsupported manifest schemaVersion " + juce::String (schema)
                                + " (this runner reads v" + juce::String (supportedSchemaVersion)
                                + "; v1 silently ignored every preset and parameter setting)" });
        return false;
    }

    // Parameter ranges come from a throwaway processor. Its wavetable is the
    // only expensive member, and it is built once here rather than per fixture.
    HybridWavetableAudioProcessor reference;
    ParameterIndex index (reference);
    const auto checkBinding = [&] (const juce::String& id, double value, juce::String& message)
    {
        if (! index.contains (id))
        {
            message = "unknown parameter id '" + id + "'";
            return false;
        }
        auto* parameter = reference.parameters.getParameter (id);
        const auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);
        if (ranged == nullptr)
        {
            message = "parameter '" + id + "' is not a ranged parameter";
            return false;
        }
        const auto range = ranged->getNormalisableRange();
        if (value < range.start - 1.0e-4 || value > range.end + 1.0e-4)
        {
            message = "parameter '" + id + "' value " + juce::String (value, 4) + " is outside "
                    + juce::String (range.start, 4) + ".." + juce::String (range.end, 4);
            return false;
        }
        return true;
    };

    auto* fixtures = root->getProperty ("fixtures").getArray();
    if (fixtures == nullptr || fixtures->isEmpty())
    {
        errors.push_back ({ {}, "manifest holds no fixtures" });
        return false;
    }

    for (const auto& value : *fixtures)
    {
        auto* object = value.getDynamicObject();
        if (object == nullptr)
        {
            errors.push_back ({ {}, "a fixture entry is not an object" });
            continue;
        }
        ManifestFixture entry;
        entry.audio = audioFromVar (value);
        if (entry.audio.id.isEmpty())
        {
            errors.push_back ({ {}, "a fixture entry has no id" });
            continue;
        }
        const auto fail = [&] (const juce::String& message)
        {
            errors.push_back ({ entry.audio.id, message });
        };

        auto* groups = object->getProperty ("groups").getArray();
        if (groups != nullptr)
            for (const auto& group : *groups)
                entry.groups.add (group.toString());

        if (object->hasProperty ("preset"))
        {
            const auto presetValue = object->getProperty ("preset");
            juce::String why;
            if (! presetValue.isString())
                fail ("'preset' must be a factory preset name");
            else if (! resolvePresetName (presetValue.toString(), entry.state.factoryPresetIndex, why))
                fail (why);
        }

        if (object->hasProperty ("parameters"))
        {
            auto* parameters = object->getProperty ("parameters").getDynamicObject();
            if (parameters == nullptr)
            {
                fail ("'parameters' must be an object of id -> value");
            }
            else
            {
                for (const auto& property : parameters->getProperties())
                {
                    const auto id = property.name.toString();
                    double number = 0.0;
                    if (! readNumber (property.value, number))
                    {
                        fail ("parameter '" + id + "' is not a number");
                        continue;
                    }
                    juce::String why;
                    if (! checkBinding (id, number, why))
                    {
                        fail (why);
                        continue;
                    }
                    entry.state.parameters[id] = { (float) number, -1 };
                    entry.usedParameterIds.add (id);
                }
            }
        }

        if (object->hasProperty ("automation"))
        {
            auto* automation = object->getProperty ("automation").getArray();
            if (automation == nullptr)
            {
                fail ("'automation' must be an array of {parameter, value, seconds}");
            }
            else
            {
                for (const auto& event : *automation)
                {
                    auto* eventObject = event.getDynamicObject();
                    const auto id = getProperty (eventObject, "parameter").toString();
                    double number = 0.0;
                    double seconds = 0.0;
                    if (id.isEmpty() || ! readNumber (getProperty (eventObject, "value"), number)
                        || ! readNumber (getProperty (eventObject, "seconds"), seconds))
                    {
                        fail ("an automation entry needs 'parameter', numeric 'value' and numeric 'seconds'");
                        continue;
                    }
                    if (seconds < 0.0)
                    {
                        fail ("automation for '" + id + "' has negative seconds");
                        continue;
                    }
                    juce::String why;
                    if (! checkBinding (id, number, why))
                    {
                        fail (why);
                        continue;
                    }
                    auto block = (int) std::llround (seconds * entry.audio.sampleRate / juce::jmax (1, entry.audio.blockSize));
                    if (auto found = entry.state.parameters.find (id); found != entry.state.parameters.end())
                        found->second.atBlock = block;
                    else
                        entry.state.parameters[id] = { (float) number, block };
                    entry.usedParameterIds.add (id);
                }
            }
        }

        if (! object->hasProperty ("preset") && ! object->hasProperty ("parameters")
            && ! object->hasProperty ("automation"))
            errors.push_back ({ entry.audio.id, "fixture sets neither 'preset', 'parameters' nor 'automation'; "
                                                "it would render the default patch, which is what an unnamed "
                                                "fixture is supposed to be only when it says so" });

        for (const auto& id : entry.usedParameterIds)
            everyParameterId.addIfNotAlreadyThere (id);
        parsed.push_back (std::move (entry));
    }

    everyParameterId.sort (false);
    return errors.empty();
}

std::vector<AudioQualityFixture> expandFixtures (const AudioQualityFixture& source,
                                                  const juce::String& matrix)
{
    const std::vector<double> sampleRates = matrix == "full"
        ? std::vector<double> { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 }
        : std::vector<double> { 48000.0 };
    const std::vector<int> blockSizes = matrix == "full"
        ? std::vector<int> { 16, 32, 64, 128, 256, 512, 1024, 2048 }
        : std::vector<int> { 64, 128, 512 };
    const std::vector<int> channels = { 1, 2 };
    std::vector<AudioQualityFixture> result;
    std::size_t variantIndex = 0;
    for (const auto sampleRate : sampleRates)
        for (const auto blockSize : blockSizes)
            for (const auto channelCount : channels)
            {
                auto fixture = source;
                fixture.sampleRate = sampleRate;
                fixture.blockSize = blockSize;
                fixture.channels = channelCount;
                fixture.id = source.id + "__sr" + juce::String ((int) std::llround (sampleRate))
                           + "_bs" + juce::String (blockSize) + "_ch" + juce::String (channelCount);

                if (matrix == "full" && ! fixture.midi.empty())
                {
                    // Keep the event's block index (and therefore its musical
                    // timing) while cycling the remainder through the three
                    // callback-boundary positions. Across the full matrix this
                    // covers offset 0, block-1, and block/3 without tripling
                    // the matrix size.
                    const std::array<int, 3> remainders { 0, juce::jmax (0, blockSize - 1), blockSize / 3 };
                    const auto boundaryMode = (int) (variantIndex % remainders.size());
                    for (std::size_t eventIndex = 0; eventIndex < fixture.midi.size(); ++eventIndex)
                    {
                        auto& event = fixture.midi[eventIndex];
                        if (event.sampleOffset <= 0)
                            continue;
                        const auto blockIndex = event.sampleOffset / blockSize;
                        event.sampleOffset = blockIndex * blockSize
                                           + remainders[(eventIndex + (std::size_t) boundaryMode) % remainders.size()];
                    }
                    fixture.id << "_b" << boundaryMode;
                }

                const auto totalSamples = (int) std::llround ((fixture.durationSeconds + fixture.tailSeconds)
                                                               * fixture.sampleRate);
                if (matrix == "full" && totalSamples > 0 && totalSamples % fixture.blockSize == 0)
                {
                    // Force the renderer to exercise its short final block.
                    fixture.durationSeconds += 1.0 / fixture.sampleRate;
                    fixture.id << "_irr";
                }
                result.push_back (std::move (fixture));
                ++variantIndex;
            }
    return result;
}

bool applyManifestState (juce::AudioProcessor& processor,
                         const ManifestFixture& fixture,
                         const ParameterIndex& index,
                         juce::String& error)
{
    return applyFixtureState (processor, fixture.state, index, error);
}
}
