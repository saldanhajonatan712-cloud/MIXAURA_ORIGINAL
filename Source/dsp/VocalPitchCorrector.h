#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>

namespace mixaura::dsp
{
/** Independent monophonic vocal pitch correction. The detector is decimated YIN;
    correction uses two crossfaded variable-delay heads. All storage is allocated in prepare(). */
class VocalPitchCorrector
{
public:
    static constexpr int analysisDecimation = 4;
    static constexpr int frameSize = 256;
    static constexpr int minLag = 12;  // 1000 Hz at 12 kHz
    static constexpr int maxLag = 200; // 60 Hz at 12 kHz
    static constexpr int analysisHop = 64; // 256 input samples

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;
    void process (juce::AudioBuffer<float>& audio, float amount, float speedMs,
                  int rootNote, uint16_t allowedNotes, float transposeSemitones = 0.0f) noexcept;

    float detectedHz() const noexcept { return detectedHzValue.load (std::memory_order_relaxed); }
    float detectedMidiNote() const noexcept { return detectedMidiValue.load (std::memory_order_relaxed); }
    float deviationCents() const noexcept { return centsValue.load (std::memory_order_relaxed); }
    float correctionSemitones() const noexcept { return correctionValue.load (std::memory_order_relaxed); }
    float confidence() const noexcept { return confidenceValue.load (std::memory_order_relaxed); }

private:
    void analyseFrame() noexcept;
    float chooseTargetSemitones (float midiNote, int rootNote, uint16_t allowedNotes, float transpose) const noexcept;
    float readDelay (int channel, float delaySamples) const noexcept;

    double sampleRate = 48000.0;
    int maxBlock = 512;
    int analysisWrite = 0, analysisCount = 0, analysisHopCounter = 0;
    std::array<float, frameSize> analysisRing {};
    std::array<float, frameSize> yinDifference {};
    std::array<float, frameSize> yinCmnd {};

    std::vector<float> delayLeft, delayRight;
    int delayWrite = 0;
    float trackedMidi = -1.0f, targetSemitones = 0.0f, smoothedSemitones = 0.0f;
    float shiftPhase = 0.0f;
    float minDelaySamples = 0.0f, delaySpanSamples = 0.0f;
    std::atomic<float> detectedHzValue { 0 }, detectedMidiValue { -1 }, centsValue { 0 }, correctionValue { 0 }, confidenceValue { 0 };
};
} // namespace mixaura::dsp
