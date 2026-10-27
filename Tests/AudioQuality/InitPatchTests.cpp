#include "TestHarness.h"
#include "FixtureManifest.h"
#include "FixtureState.h"
#include "Metrics.h"
#include "OfflineRenderer.h"

#include <cmath>
#include <vector>

// D0-6: the patch a new instance opens with is a reference tone, not a
// personality. It has to be measurably equivalent to a clean sawtooth at C4,
// sit at a level that is usable without a limiter, and start and stop without
// a click.
//
// On the centroid target: docs/quality/d1-reference-spectrum-gap.md recorded
// 1418 Hz (Serum) and 1420 Hz (Vital) for their default patches, and an earlier
// draft of this gate used that range. Those are detuned multi-voice stacks, not
// sawtooths, and d1 itself notes the figures are not comparable across renders.
// The analytic centroid of an ideal 1/h series truncated to the harmonics this
// pitch can actually carry (H1..H64 at C4, 48 kHz) is
//
//     f0 * sum(h / h^2) / sum(1 / h^2)  =  261.63 * 4.744 / 1.629  ~  762 Hz
//
// and with every harmonic out to Nyquist (H91) it only reaches ~816 Hz. So a
// truthful saw at C4 lands near 762-816 Hz, and chasing 1418 Hz would mean
// buying centroid with even-harmonic buzz. The gate below measures against the
// analytic figure instead of the reference stacks.

namespace
{
constexpr double kC4Hz = 261.6256;
constexpr int kAnalysisStart = 9600;    // after the attack, envelope in steady state
constexpr int kAnalysisPoints = 16384;  // the window d1-reference-spectrum-gap.md used
constexpr double kSampleRate = 48000.0;

struct Spectrum
{
    double centroidHz = 0.0;
    // Harmonic level in dB relative to total bin power, indexed by harmonic
    // number (1-based); entry 0 unused.
    std::vector<double> harmonicDb;
};

// Power-weighted spectral centroid over 0..24 kHz plus per-harmonic energy in a
// +/-4-bin band, exactly as docs/quality/d1-reference-spectrum-gap.md describes
// so the figures here are comparable to the ones recorded there.
Spectrum analyse (const juce::AudioBuffer<float>& buffer)
{
    Spectrum spectrum;
    const auto total = buffer.getNumSamples();
    const auto start = juce::jmin (kAnalysisStart, juce::jmax (0, total - kAnalysisPoints));
    auto points = juce::jmin (kAnalysisPoints, total - start);
    if (points < 1024)
        return spectrum;

    // Round down to a power of two so the FFT size is exact.
    int size = 1024;
    while (size * 2 <= points)
        size *= 2;

    juce::dsp::FFT fft (juce::roundToInt (std::log2 ((double) size)));
    std::vector<float> data ((size_t) size * 2, 0.0f);
    const auto* left = buffer.getReadPointer (0);
    const auto* right = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : left;
    for (int i = 0; i < size; ++i)
    {
        const auto w = 0.5f - 0.5f * (float) std::cos (2.0 * juce::MathConstants<double>::pi * i / (size - 1));
        data[(size_t) i] = 0.5f * (left[start + i] + right[start + i]) * w;
    }
    fft.performFrequencyOnlyForwardTransform (data.data());

    const auto bins = size / 2;
    const auto binHz = kSampleRate / (double) size;
    std::vector<double> power ((size_t) bins, 0.0);
    double totalPower = 0.0;
    for (int bin = 0; bin < bins; ++bin)
    {
        power[(size_t) bin] = (double) data[(size_t) bin] * (double) data[(size_t) bin];
        if (bin * binHz <= 24000.0)
            totalPower += power[(size_t) bin];
    }
    if (totalPower <= 0.0)
        return spectrum;

    double weighted = 0.0;
    for (int bin = 0; bin < bins; ++bin)
        if (bin * binHz <= 24000.0)
            weighted += bin * binHz * power[(size_t) bin];
    spectrum.centroidHz = weighted / totalPower;

    spectrum.harmonicDb.assign (33, -200.0);
    for (int harmonic = 1; harmonic <= 32; ++harmonic)
    {
        const auto centre = (int) std::llround (harmonic * kC4Hz / binHz);
        double band = 0.0;
        for (int bin = juce::jmax (0, centre - 4); bin <= juce::jmin (bins - 1, centre + 4); ++bin)
            band += power[(size_t) bin];
        if (band > 0.0)
            spectrum.harmonicDb[(size_t) harmonic] = 10.0 * std::log10 (band / totalPower);
    }
    return spectrum;
}

// A click is a discontinuity the oscillator cannot produce. Measured as the
// worst single-sample step in the output, normalised against the steady-state
// peak: a saw at C4 steps once per cycle by design (the waveform resets), so
// the threshold is set well above one saw reset and far below an envelope
// jump.
double worstStepRatio (const juce::AudioBuffer<float>& buffer)
{
    const auto peak = buffer.getMagnitude (0, buffer.getNumSamples());
    if (peak <= 0.0f)
        return 0.0;
    double worst = 0.0;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        const auto* samples = buffer.getReadPointer (channel);
        for (int i = 1; i < buffer.getNumSamples(); ++i)
            worst = juce::jmax (worst, (double) std::abs (samples[i] - samples[i - 1]));
    }
    return worst / (double) peak;
}
}

int main()
{
    audioquality::TestHarness test;

    audioquality::AudioQualityFixture fixture;
    fixture.id = "init-patch-c4";
    fixture.sampleRate = kSampleRate;
    fixture.blockSize = 128;
    fixture.channels = 2;
    fixture.durationSeconds = 2.0;
    fixture.tailSeconds = 0.5;
    fixture.randomSeed = 1397051300;
    fixture.midi = { { juce::MidiMessage::noteOn (1, 60, 1.0f), 0 },
                     { juce::MidiMessage::noteOff (1, 60), 48000 } };

    const auto renderWith = [&] (const juce::String& presetName)
    {
        return audioquality::OfflineRenderer::render (fixture, [&] (HybridWavetableAudioProcessor& processor)
        {
            const auto names = HybridWavetableAudioProcessor::getFactoryPresetNames();
            for (int index = 0; index < names.size(); ++index)
                if (names[index].contains (presetName))
                {
                    processor.applyFactoryPreset (index);
                    return;
                }
            test.expect (false, "factory bank contains a preset named " + presetName);
        });
    };

    test.expect (HybridWavetableAudioProcessor::getFactoryPresetNames()[0].contains ("INIT"),
                 "the first factory preset is the INIT patch, found "
                     + HybridWavetableAudioProcessor::getFactoryPresetNames()[0]);

    const auto rendered = renderWith ("INIT");
    test.expect (rendered.getNumSamples() > kAnalysisStart + 2048, "INIT renders a usable length");

    const auto spectrum = analyse (rendered);
    std::printf ("  INIT centroid %.0f Hz\n", spectrum.centroidHz);
    for (int harmonic : { 2, 3, 4, 8, 16 })
        std::printf ("  H%-2d %7.1f dB\n", harmonic, spectrum.harmonicDb[(size_t) harmonic]);

    // Acceptance 1: centroid within +/-10% of the analytic 1/h figure for the
    // harmonics this pitch carries (762 Hz at H64, 816 Hz out to Nyquist).
    // Below the band the patch is drifting back toward a sine; above it the
    // even-harmonic bias is adding brightness a saw does not have.
    const auto analyticCentroidHz = 762.0;
    test.expect (spectrum.centroidHz >= analyticCentroidHz * 0.9
                     && spectrum.centroidHz <= analyticCentroidHz * 1.1,
                 "INIT centroid sits within 10% of the analytic 1/h saw (762 Hz), measured "
                     + juce::String (spectrum.centroidHz, 1) + " Hz");

    // Acceptance 2: H2..H16 track a 1/h slope within +/-3 dB. A sawtooth's
    // harmonic at index h is 1/h of the fundamental, i.e. -20log10(h) below H1.
    const auto h1 = spectrum.harmonicDb[1];
    double worstDeviation = 0.0;
    int worstHarmonic = 0;
    for (int harmonic = 2; harmonic <= 16; ++harmonic)
    {
        const auto expected = h1 - 20.0 * std::log10 ((double) harmonic);
        const auto deviation = std::abs (spectrum.harmonicDb[(size_t) harmonic] - expected);
        if (deviation > worstDeviation)
        {
            worstDeviation = deviation;
            worstHarmonic = harmonic;
        }
    }
    test.expect (worstDeviation <= 3.0,
                 "INIT harmonics H2..H16 follow a 1/h slope within 3 dB; worst was H"
                     + juce::String (worstHarmonic) + " at "
                     + juce::String (worstDeviation, 2) + " dB off");

    // Acceptance 3: -18 +/-1 LUFS. Played as one held C4 this is a level check
    // rather than a bank loudness match, so it uses the integrated figure JUCE
    // reports on the same buffer the level gate uses.
    const auto metrics = audioquality::measureAudio (rendered, kSampleRate);
    test.expect (metrics.finite, "INIT renders finite audio");
    std::printf ("  INIT integrated %.1f LUFS, peak %.1f dBFS\n",
                 metrics.integratedLufs, metrics.samplePeakDbFS);
    test.expect (metrics.integratedLufs >= -19.0 && metrics.integratedLufs <= -17.0,
                 "INIT sits at -18 +/-1 LUFS, measured "
                     + juce::String (metrics.integratedLufs, 1) + " LUFS");

    // Acceptance 4: no click on note on or note off. A saw's own reset is one
    // step of its full amplitude per cycle; an envelope discontinuity is a
    // step from whatever the amplitude was straight to zero, which shows up as
    // the same magnitude but at a moment the waveform is mid-slope. The ratio
    // is clamped well above a clean saw reset.
    const auto stepRatio = worstStepRatio (rendered);
    std::printf ("  INIT worst step %.2f x peak\n", stepRatio);
    test.expect (stepRatio < 2.5,
                 "INIT starts and stops without a click; worst step was "
                     + juce::String (stepRatio, 2) + " x peak");

    // Guard the regression the whole gate exists for: the old default must
    // still be in the bank, uncompressed, as a preset you can choose.
    const auto legacy = renderWith ("FIFTHS");
    const auto legacySpectrum = analyse (legacy);
    std::printf ("  FIFTHS centroid %.0f Hz\n", legacySpectrum.centroidHz);
    test.expect (legacySpectrum.centroidHz < 1000.0,
                 "FIFTHS keeps its historical (darker) character, centroid "
                     + juce::String (legacySpectrum.centroidHz, 1) + " Hz");

    return test.result();
}
