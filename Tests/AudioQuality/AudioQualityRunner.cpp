#include "OfflineRenderer.h"
#include "QualityReport.h"
#include "Metrics.h"
#include "FixtureManifest.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_cryptography/juce_cryptography.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

using namespace audioquality;

namespace
{
struct Options
{
    juce::File manifest;
    juce::File outputDirectory;
    juce::String fixtureId;
    juce::String fixtureGroup;
    juce::String matrix = "per-build";
    bool writeAudio = false;
};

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

bool takeValue (int& index, int argc, char** argv, juce::String& value)
{
    if (index + 1 >= argc)
        return false;
    value = argv[++index];
    return true;
}

bool parseOptions (int argc, char** argv, Options& options)
{
    juce::String manifestValue, outputValue;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String argument (argv[i]);
        juce::String value;
        if (argument == "--manifest" && takeValue (i, argc, argv, value)) manifestValue = value;
        else if (argument == "--output-dir" && takeValue (i, argc, argv, value)) outputValue = value;
        else if (argument == "--fixture" && takeValue (i, argc, argv, options.fixtureId)) {}
        else if (argument == "--fixture-group" && takeValue (i, argc, argv, options.fixtureGroup)) {}
        else if (argument == "--matrix" && takeValue (i, argc, argv, options.matrix)) {}
        else if (argument == "--write-audio") options.writeAudio = true;
        else return false;
    }
    options.manifest = resolveExistingPath (manifestValue);
    if (outputValue.startsWithChar ('/'))
        options.outputDirectory = juce::File (outputValue);
    else
        options.outputDirectory = juce::File::getCurrentWorkingDirectory().getChildFile (outputValue);
    return options.manifest.existsAsFile() && outputValue.isNotEmpty();
}

juce::String fixtureStateHash (const AudioQualityFixture& fixture, const FixtureState& state)
{
    // The applied settings belong in the hash. Without them a golden recorded
    // with unison at one voice would still "pass" against a render at eight,
    // because every other input to the render is identical.
    juce::String text = describeState (state) + "|" + fixture.id + ":" + juce::String (fixture.sampleRate, 3)
                      + ":" + juce::String (fixture.blockSize)
                      + ":" + juce::String (fixture.channels)
                      + ":" + juce::String (fixture.durationSeconds, 3)
                      + ":" + juce::String (fixture.tailSeconds, 3)
                      + ":" + juce::String ((juce::int64) fixture.randomSeed);
    for (const auto& event : fixture.midi)
        text << ":" << event.sampleOffset << ":" << event.message.getDescription();
    return juce::SHA256 (text.toRawUTF8(), text.getNumBytesAsUTF8()).toHexString();
}

bool writeAudioFile (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate)
{
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr)
        return false;
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                         .withNumChannels (audio.getNumChannels())
                                                         .withBitsPerSample (24);
    auto writer = format.createWriterFor (stream, options);
    return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}

struct GoldenSpec
{
    juce::File file;
    juce::String sha256;
    double sampleRate = -1.0;
    int blockSize = -1;
    int channels = -1;
    juce::String parameterStateHash;
};

juce::File resolveRelativeTo (const juce::File& base, const juce::String& value)
{
    if (value.startsWithChar ('/'))
        return juce::File (value);
    return base.getChildFile (value);
}

struct GoldenEntry
{
    juce::String id;
    GoldenSpec spec;
};

std::vector<GoldenEntry> loadGoldenEntries (const juce::File& fixtureManifest)
{
    std::vector<GoldenEntry> entries;
    const auto manifest = fixtureManifest.getParentDirectory().getChildFile ("golden/manifest.json");
    if (! manifest.existsAsFile())
        return entries;

    const auto parsed = juce::JSON::parse (manifest);
    auto* root = parsed.getDynamicObject();
    auto* values = root != nullptr ? root->getProperty ("goldens").getArray() : nullptr;
    if (root == nullptr || (int) root->getProperty ("schemaVersion") != 1 || values == nullptr)
        return entries;

    const auto base = manifest.getParentDirectory();
    for (const auto& value : *values)
    {
        auto* object = value.getDynamicObject();
        if (object == nullptr)
            continue;
        GoldenEntry entry;
        entry.id = object->getProperty ("id").toString();
        const auto fileValue = object->getProperty ("file").toString().isNotEmpty()
                              ? object->getProperty ("file").toString()
                              : object->getProperty ("wav").toString();
        entry.spec.file = resolveRelativeTo (base, fileValue.isNotEmpty() ? fileValue : entry.id + ".wav");
        entry.spec.sha256 = object->getProperty ("sha256").toString();
        if (object->hasProperty ("sampleRate")) entry.spec.sampleRate = (double) object->getProperty ("sampleRate");
        if (object->hasProperty ("blockSize")) entry.spec.blockSize = (int) object->getProperty ("blockSize");
        if (object->hasProperty ("channels")) entry.spec.channels = (int) object->getProperty ("channels");
        entry.spec.parameterStateHash = object->getProperty ("parameterStateHash").toString();
        if (entry.id.isNotEmpty())
            entries.push_back (std::move (entry));
    }
    return entries;
}

const GoldenEntry* findGolden (const std::vector<GoldenEntry>& entries, const juce::String& id)
{
    for (const auto& entry : entries)
        if (entry.id == id)
            return &entry;
    return nullptr;
}

juce::AudioBuffer<float> readAudioFile (const juce::File& file, double& sampleRate)
{
    juce::AudioBuffer<float> result;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels <= 0)
        return result;
    sampleRate = reader->sampleRate;
    result.setSize ((int) reader->numChannels, (int) reader->lengthInSamples, false, true, true);
    reader->read (&result, 0, result.getNumSamples(), 0, true, true);
    return result;
}

}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    Options options;
    if (! parseOptions (argc, argv, options))
    {
        std::cerr << "usage: --manifest <path> --output-dir <path> [--fixture <id> | --fixture-group <name>] [--matrix per-build|full] [--write-audio]\n";
        return 2;
    }
    if (options.matrix != "per-build" && options.matrix != "full")
        return 2;
    if (! options.outputDirectory.createDirectory().wasOk())
        return 2;
    FixtureManifest manifest;
    std::vector<ManifestError> manifestErrors;
    if (! manifest.load (options.manifest, manifestErrors))
    {
        // A manifest that cannot be read is not a quality result. Exit 2 keeps
        // it distinct from "rendered, gate failed" (exit 1).
        for (const auto& error : manifestErrors)
            std::cerr << "MANIFEST " << error.where() << "\n";
        return 2;
    }
    const auto schemaVersion = manifest.schemaVersion();

    juce::StringArray failures;
    juce::StringArray passes;
    juce::String summary = "# SEOUL DSP Audio Quality Report\n\n";
    summary << "Manifest schema: " << schemaVersion << "\n\n";
    const auto executable = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    const auto executableHash = executable.existsAsFile() ? juce::SHA256 (executable).toHexString() : "unavailable";
    const auto goldenEntries = loadGoldenEntries (options.manifest);
    int fixtureCount = 0;
    int finiteFailureCount = 0;
    for (const auto& entry : manifest.fixtures())
    {
        if (options.fixtureId.isNotEmpty() && entry.audio.id != options.fixtureId)
            continue;
        if (options.fixtureGroup.isNotEmpty() && ! entry.groups.contains (options.fixtureGroup))
            continue;

        for (const auto& fixture : expandFixtures (entry.audio, options.matrix))
        {
            ++fixtureCount;
            // The state is applied through the same helper the distinctness
            // gate uses, so the gate cannot vouch for a pipeline the runner
            // does not run.
            juce::String stateError;
            const auto configure = [&] (HybridWavetableAudioProcessor& processor)
            {
                ParameterIndex index (processor);
                applyManifestState (processor, entry, index, stateError);
            };
            const auto rendered = entry.state.hasAutomation()
                ? OfflineRenderer::render (fixture, configure,
                                           [&] (HybridWavetableAudioProcessor& processor, int blockIndex)
                                           {
                                               ParameterIndex index (processor);
                                               applyAutomationForBlock (processor, entry.state, index,
                                                                        blockIndex, stateError);
                                           })
                : OfflineRenderer::render (fixture, configure);
            if (stateError.isNotEmpty())
            {
                failures.add (fixture.id + " (" + stateError + ")");
                continue;
            }
            QualityReportData report;
            report.fixtureId = fixture.id;
            report.manifestSchemaVersion = schemaVersion;
            report.executableSha256 = executableHash;
            report.sampleRate = fixture.sampleRate;
            report.blockSize = fixture.blockSize;
            report.channels = fixture.channels;
            report.seed = fixture.randomSeed;
            report.durationSeconds = fixture.durationSeconds;
            report.tailSeconds = fixture.tailSeconds;
            report.appliedState = describeState (entry.state);
            report.metrics = measureAudio (rendered, fixture.sampleRate);
            if (! report.metrics.finite)
                ++finiteFailureCount;
            report.parameterStateHash = fixtureStateHash (fixture, entry.state);

            const auto* golden = findGolden (goldenEntries, fixture.id);
            juce::AudioBuffer<float> goldenAudio;
            double goldenSampleRate = 0.0;
            bool metadataMatches = golden != nullptr;
            if (golden != nullptr)
            {
                metadataMatches = golden->spec.file.existsAsFile();
                if (metadataMatches && golden->spec.sha256.isNotEmpty())
                    metadataMatches = juce::SHA256 (golden->spec.file).toHexString().equalsIgnoreCase (golden->spec.sha256);
                goldenAudio = readAudioFile (golden->spec.file, goldenSampleRate);
                metadataMatches = metadataMatches && goldenAudio.getNumSamples() > 0
                               && goldenAudio.getNumChannels() == fixture.channels
                               && std::abs (goldenSampleRate - fixture.sampleRate) < 0.5;
                if (golden->spec.sampleRate > 0.0)
                    metadataMatches = metadataMatches && std::abs (golden->spec.sampleRate - fixture.sampleRate) < 0.5;
                if (golden->spec.blockSize > 0)
                    metadataMatches = metadataMatches && golden->spec.blockSize == fixture.blockSize;
                if (golden->spec.channels > 0)
                    metadataMatches = metadataMatches && golden->spec.channels == fixture.channels;
                if (golden->spec.parameterStateHash.isNotEmpty())
                    metadataMatches = metadataMatches && golden->spec.parameterStateHash == report.parameterStateHash;
            }
            report.goldenPresent = golden != nullptr && metadataMatches;
            if (report.goldenPresent)
            {
                report.comparison = compareWithGolden (rendered, goldenAudio, fixture.sampleRate);
                report.passed = report.metrics.finite
                             && report.comparison.alignedErrorDbFS <= -120.0
                             && report.comparison.loudnessDelta <= 0.25
                             && report.comparison.truePeakDeltaDb <= 0.5
                             && report.comparison.spectralMedianDeltaDb <= 0.5
                             && report.comparison.spectralP95DeltaDb <= 2.0;
                if (! report.comparison.identityMatches)
                    report.firstDivergentBlock = 0;
            }
            else
            {
                report.passed = false;
            }

            const auto reportFile = options.outputDirectory.getChildFile (fixture.id + ".json");
            if (! writeQualityReport (reportFile, report))
                failures.add (fixture.id + " (report write failed)");
            else if (! report.goldenPresent)
                failures.add (fixture.id + (golden == nullptr ? " (golden missing)" : " (golden metadata mismatch)"));
            else if (! report.passed)
                failures.add (fixture.id + " (quality threshold failed)");
            else
                passes.add (fixture.id);
            if (options.writeAudio)
                writeAudioFile (options.outputDirectory.getChildFile (fixture.id + ".wav"), rendered, fixture.sampleRate);
        }
    }
    summary << "Matrix: " << options.matrix << "\nFixtures rendered: " << fixtureCount << "\n\n";
    for (const auto& failure : failures)
        summary << "- FAIL: " << failure << "\n";
    for (const auto& pass : passes)
        summary << "- PASS: " << pass << "\n";
    if (failures.isEmpty() && passes.isEmpty())
        summary << "- FAIL: no fixture matched the selector\n";
    options.outputDirectory.getChildFile ("summary.md").replaceWithText (summary);

    auto runReport = std::make_unique<juce::DynamicObject>();
    runReport->setProperty ("manifestSchemaVersion", schemaVersion);
    runReport->setProperty ("sourceIdentity", "SEOUL DSP");
    runReport->setProperty ("matrix", options.matrix);
    runReport->setProperty ("fixtureCount", fixtureCount);
    runReport->setProperty ("finiteFailureCount", finiteFailureCount);
    runReport->setProperty ("passed", failures.isEmpty() && ! passes.isEmpty());
    juce::Array<juce::var> failureArray;
    for (const auto& failure : failures)
        failureArray.add (failure);
    runReport->setProperty ("failures", juce::var (failureArray));
    juce::Array<juce::var> passArray;
    for (const auto& pass : passes)
        passArray.add (pass);
    runReport->setProperty ("passes", juce::var (passArray));
    options.outputDirectory.getChildFile ("report.json")
        .replaceWithText (juce::JSON::toString (juce::var (runReport.release()), true));
    for (const auto& failure : failures)
        std::cout << "FAIL " << failure << "\n";
    return failures.isEmpty() && ! passes.isEmpty() ? 0 : 1;
}
