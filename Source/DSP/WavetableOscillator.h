#pragma once
#include <JuceHeader.h>

class WavetableImporter;

struct WavetableData
{
    static constexpr int tableSize = 2048;
    static constexpr int numTables = 16;
    // Band-limited mip levels: each level's harmonic cap keeps that many
    // partials before the inverse FFT, so high notes select a table with no
    // content above Nyquist instead of aliasing. Level 0 is the least
    // aggressive (highest cap, used by low notes); the last level is the
    // most band-limited (used by the highest notes).
    static constexpr int numMipLevels = 11;
    static constexpr std::array<int, numMipLevels> mipHarmonicCaps {
        1024, 512, 256, 128, 64, 32, 16, 8, 4, 2, 1 };

    std::array<std::array<float, tableSize>, numTables> frames{};
    std::array<std::array<std::array<float, tableSize>, numTables>, numMipLevels> mipFrames{};

    WavetableData();
    void loadFromAudio (const juce::AudioBuffer<float>& source);

    // Rebuilds every band-limited mip level for every frame. Not realtime
    // safe (allocates via juce::dsp::FFT lookup tables and runs FFTs) - call
    // only from the message/GUI thread, never from the audio callback.
    void regenerateMips();

    // Rebuilds only one frame's mip levels; used for interactive editing
    // (waveform drawing/harmonic shifting) so a single-frame edit doesn't
    // pay for all 16 frames' FFTs on every mouse-drag event.
    void regenerateMipsForFrame (int frameIndex);

    struct MipSelection
    {
        int detailedLevel = 0;
        int saferLevel = 0;
        float saferMix = 0.0f;
    };

    // Crossfades to the next safer mip over the final 0.35 octave before the
    // detailed level would exceed Nyquist. Pure lookup and realtime safe.
    MipSelection selectMipLevels (float increment) const noexcept;
    const std::array<float, tableSize>& tableForFrameAndLevel (int frameIndex,
                                                               int level) const noexcept;

    // Retained for callers that only need the most detailed safe table.
    const std::array<float, tableSize>& tableForFrame (int frameIndex, float increment) const noexcept;

private:
    struct EmptyTag {};
    explicit WavetableData (EmptyTag) noexcept {}
    friend class WavetableImporter;
};

class WavetableOscillator
{
public:
    void prepare (double sampleRate);
    void setFrequency (float hz) noexcept;
    void setPosition (float p) noexcept { position = juce::jlimit (0.0f, 1.0f, p); }
    float process (const WavetableData& table) noexcept;
    // The frame pair and cosine blend depend only on position, which is the
    // same for every unison lane, so OscillatorUnisonBank computes them once
    // per sample and calls processFrames per lane instead of paying for the
    // frame math and cos() 8 times.
    static void computeFrameBlend (float position, int& frameA, int& frameB,
                                   float& blendFrac) noexcept;
    float processFrames (const WavetableData& table, int frameA, int frameB,
                         float blendFrac) noexcept;

    // Batched-read support for OscillatorUnisonBank: prepareFrames resolves
    // this lane's tables and read position so the bank can run the Hermite and
    // frame blends for four lanes through one SIMD pass. advancePhase must be
    // called once per prepared lane per sample, exactly as processFrames does.
    struct ReadSetup
    {
        const float* detailedA = nullptr;
        const float* detailedB = nullptr;
        const float* saferA = nullptr;
        const float* saferB = nullptr;
        float saferMix = 0.0f;
        int i0 = 0, i1 = 0, i2 = 0, i3 = 0;
        float t = 0.0f;
        bool muted = false;
    };
    ReadSetup prepareFrames (const WavetableData& table, int frameA, int frameB) noexcept;
    void advancePhase() noexcept;

    void reset() noexcept { phase = 0.0f; }
    void setPhase (float p) noexcept { phase = juce::jlimit (0.0f, 1.0f, p); }
    float getPhase() const noexcept { return phase; }
private:
    // Resolves mip selection + the four table rows for the current
    // (frame pair, increment). The selection stays valid over an increment
    // interval, so pitch drift no longer reruns the 11-level scan (and the
    // transition-band log2) on every sample.
    void selectForFrames (const WavetableData& table, int frameA, int frameB) noexcept;

    double sampleRate = 44100.0;
    float invSampleRate = 1.0f / 44100.0f;
    float phase = 0.0f, increment = 0.0f, position = 0.0f;
    float mipIncMin = -1.0f, mipIncMax = -1.0f;
    int cachedFrameA = -1, cachedFrameB = -1;
    const float* detailedAData = nullptr;
    const float* detailedBData = nullptr;
    const float* saferAData = nullptr;
    const float* saferBData = nullptr;
    WavetableData::MipSelection mipSelection {};
};
