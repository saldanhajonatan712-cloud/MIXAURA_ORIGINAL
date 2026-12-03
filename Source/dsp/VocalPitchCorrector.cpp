#include "VocalPitchCorrector.h"
#include <algorithm>
#include <cmath>

namespace mixaura::dsp
{
namespace
{
constexpr float yinThreshold = 0.16f;
constexpr float minConfidence = 0.35f;
constexpr float pi = juce::MathConstants<float>::pi;
}

void VocalPitchCorrector::prepare (double newSampleRate, int blockSize)
{
    sampleRate = std::isfinite (newSampleRate) && newSampleRate >= 8000.0 ? newSampleRate : 48000.0;
    maxBlock = std::max (1, blockSize);
    const int capacity = std::max (maxBlock * 2, (int) std::ceil (sampleRate * 0.12) + 8);
    delayLeft.assign ((size_t) capacity, 0.0f);
    delayRight.assign ((size_t) capacity, 0.0f);
    minDelaySamples = (float) (sampleRate * 0.012);
    delaySpanSamples = (float) (sampleRate * 0.024);
    reset();
}

void VocalPitchCorrector::reset() noexcept
{
    analysisRing.fill (0.0f);
    yinDifference.fill (0.0f);
    yinCmnd.fill (1.0f);
    std::fill (delayLeft.begin(), delayLeft.end(), 0.0f);
    std::fill (delayRight.begin(), delayRight.end(), 0.0f);
    analysisWrite = analysisCount = analysisHopCounter = delayWrite = 0;
    trackedMidi = -1.0f;
    targetSemitones = smoothedSemitones = shiftPhase = 0.0f;
    detectedHzValue.store (0, std::memory_order_relaxed);
    detectedMidiValue.store (-1, std::memory_order_relaxed);
    centsValue.store (0, std::memory_order_relaxed);
    correctionValue.store (0, std::memory_order_relaxed);
    confidenceValue.store (0, std::memory_order_relaxed);
}

void VocalPitchCorrector::analyseFrame() noexcept
{
    if (analysisCount < frameSize) return;

    // Difference function on a decimated, windowed 256-sample frame.
    // The frame/hop cadence is bounded to one analysis per 256 input samples.
    for (int lag = 0; lag <= maxLag; ++lag)
    {
        double sum = 0.0;
        for (int i = 0; i < frameSize - lag; ++i)
        {
            const float a = analysisRing[(size_t) ((analysisWrite + i) % frameSize)];
            const float b = analysisRing[(size_t) ((analysisWrite + i + lag) % frameSize)];
            const double d = (double) a - b;
            sum += d * d;
        }
        yinDifference[(size_t) lag] = (float) sum;
    }

    yinCmnd[0] = 1.0f;
    double runningSum = 0.0;
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        runningSum += yinDifference[(size_t) lag];
        yinCmnd[(size_t) lag] = runningSum > 1.0e-20
            ? (float) (yinDifference[(size_t) lag] * lag / runningSum) : 1.0f;
    }

    int bestLag = 0;
    for (int lag = minLag; lag < maxLag; ++lag)
    {
        if (yinCmnd[(size_t) lag] < yinThreshold
            && yinCmnd[(size_t) lag] <= yinCmnd[(size_t) (lag - 1)]
            && yinCmnd[(size_t) lag] < yinCmnd[(size_t) (lag + 1)])
        {
            bestLag = lag;
            break;
        }
    }
    if (bestLag == 0)
    {
        float lowest = yinThreshold;
        for (int lag = minLag; lag <= maxLag; ++lag)
            if (yinCmnd[(size_t) lag] < lowest) { lowest = yinCmnd[(size_t) lag]; bestLag = lag; }
    }

    const float clarity = bestLag > 0 ? 1.0f - yinCmnd[(size_t) bestLag] : 0.0f;
    if (bestLag == 0 || clarity < minConfidence)
    {
        confidenceValue.store (std::max (0.0f, clarity), std::memory_order_relaxed);
        // retain the previous estimate briefly; silence/noise must not cause target jumps
        return;
    }

    float refinedLag = (float) bestLag;
    if (bestLag > minLag && bestLag < maxLag)
    {
        const float left = yinCmnd[(size_t) (bestLag - 1)], centre = yinCmnd[(size_t) bestLag], right = yinCmnd[(size_t) (bestLag + 1)];
        const float denominator = left - 2.0f * centre + right;
        if (std::abs (denominator) > 1.0e-6f)
            refinedLag += juce::jlimit (-0.5f, 0.5f, 0.5f * (left - right) / denominator);
    }
    const float analysisRate = (float) sampleRate / analysisDecimation;
    const float hz = analysisRate / std::max (1.0f, refinedLag);
    if (! std::isfinite (hz) || hz < 40.0f || hz > 1200.0f) return;

    float midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
    // Hysteresis prevents half/double-frequency jumps from replacing a stable track.
    if (trackedMidi >= 0.0f && std::abs (midi - trackedMidi) > 7.0f)
    {
        const float octaveCandidate = midi + (midi < trackedMidi ? 12.0f : -12.0f);
        if (std::abs (octaveCandidate - trackedMidi) < 2.5f) midi = octaveCandidate;
    }
    trackedMidi = trackedMidi < 0.0f ? midi : trackedMidi + 0.25f * (midi - trackedMidi);
    const float trackedHz = 440.0f * std::pow (2.0f, (trackedMidi - 69.0f) / 12.0f);
    detectedHzValue.store (trackedHz, std::memory_order_relaxed);
    detectedMidiValue.store (trackedMidi, std::memory_order_relaxed);
    confidenceValue.store (juce::jlimit (0.0f, 1.0f, clarity), std::memory_order_relaxed);
}

float VocalPitchCorrector::chooseTargetSemitones (float midiNote, int rootNote, uint16_t allowedNotes, float transpose) const noexcept
{
    if (! std::isfinite (midiNote)) return 0.0f;
    const int root = juce::jlimit (0, 11, rootNote);
    const int chroma = ((int) std::lround (midiNote) % 12 + 12) % 12;
    const int mask = allowedNotes == 0 ? 0x0fff : (int) allowedNotes & 0x0fff;
    int best = chroma;
    float bestDistance = std::numeric_limits<float>::max();
    for (int note = 0; note < 12; ++note)
    {
        const int scaleIndex = (note - root + 12) % 12;
        if ((mask & (1 << scaleIndex)) == 0) continue;
        const float candidate = std::round ((midiNote - (float) note) / 12.0f) * 12.0f + (float) note;
        const float distance = std::abs (candidate - midiNote);
        if (distance < bestDistance) { bestDistance = distance; best = (int) std::lround (candidate); }
    }
    return (float) best - midiNote + (std::isfinite (transpose) ? juce::jlimit (-24.0f, 24.0f, transpose) : 0.0f);
}

float VocalPitchCorrector::readDelay (int channel, float delaySamples) const noexcept
{
    const auto& line = channel == 0 ? delayLeft : delayRight;
    if (line.empty()) return 0.0f;
    const int size = (int) line.size();
    delaySamples = juce::jlimit (2.0f, (float) size - 2.0f, delaySamples);
    float position = (float) delayWrite - delaySamples;
    while (position < 0) position += (float) size;
    const int i0 = juce::jlimit (0, size - 1, (int) position), i1 = (i0 + 1) % size;
    const float fraction = position - (float) i0;
    return line[(size_t) i0] + (line[(size_t) i1] - line[(size_t) i0]) * fraction;
}

void VocalPitchCorrector::process (juce::AudioBuffer<float>& audio, float amount, float speedMs,
                                   int rootNote, uint16_t allowedNotes, float transpose) noexcept
{
    const int channels = std::min (2, audio.getNumChannels()), samples = audio.getNumSamples();
    if (channels <= 0 || delayLeft.empty() || ! std::isfinite (sampleRate) || sampleRate <= 0.0) return;
    amount = std::isfinite (amount) ? juce::jlimit (0.0f, 1.0f, amount) : 0.0f;
    speedMs = std::isfinite (speedMs) ? juce::jlimit (1.0f, 500.0f, speedMs) : 40.0f;
    const float trackingCoef = (float) (1.0 - std::exp (-1.0 / (speedMs * 0.001 * sampleRate)));
    const float analysisRate = (float) sampleRate / analysisDecimation;

    for (int i = 0; i < samples; ++i)
    {
        const float left = audio.getSample (0, i);
        const float right = channels > 1 ? audio.getSample (1, i) : left;
        const float mono = 0.5f * (left + right);
        if ((i % analysisDecimation) == 0)
        {
            analysisRing[(size_t) analysisWrite] = mono;
            analysisWrite = (analysisWrite + 1) % frameSize;
            analysisCount = std::min (frameSize, analysisCount + 1);
            if (++analysisHopCounter >= analysisHop) { analysisHopCounter = 0; analyseFrame(); }
        }

        const float midi = detectedMidiValue.load (std::memory_order_relaxed);
        if (midi >= 0.0f && confidenceValue.load (std::memory_order_relaxed) >= minConfidence && amount > 0.0f)
        {
            targetSemitones = chooseTargetSemitones (midi, rootNote, allowedNotes, transpose) * amount;
            centsValue.store ((midi - std::round (midi)) * 100.0f, std::memory_order_relaxed);
        }
        else targetSemitones = 0.0f;
        smoothedSemitones += (targetSemitones - smoothedSemitones) * trackingCoef;
        correctionValue.store (smoothedSemitones, std::memory_order_relaxed);

        // A dual-head delay shifter creates a bounded, continuously crossfaded pitch shift.
        // Its 12–36 ms delay window is a deliberate latency/quality compromise for live vocals.
        delayLeft[(size_t) delayWrite] = left;
        if (channels > 1) delayRight[(size_t) delayWrite] = right;
        const float ratio = std::pow (2.0f, smoothedSemitones / 12.0f);
        const float phaseRate = std::abs (1.0f - ratio) / std::max (1.0f, delaySpanSamples);
        shiftPhase += phaseRate;
        if (shiftPhase >= 1.0f) shiftPhase -= std::floor (shiftPhase);
        const float phaseA = shiftPhase, phaseB = std::fmod (shiftPhase + 0.5f, 1.0f);
        const float delayA = minDelaySamples + phaseA * delaySpanSamples;
        const float delayB = minDelaySamples + phaseB * delaySpanSamples;
        const float fadeA = 0.5f - 0.5f * std::cos (2.0f * pi * phaseA);
        const float fadeB = 0.5f - 0.5f * std::cos (2.0f * pi * phaseB);
        const float norm = std::max (1.0e-4f, fadeA + fadeB);
        const float outL = (readDelay (0, delayA) * fadeA + readDelay (0, delayB) * fadeB) / norm;
        const float outR = channels > 1 ? (readDelay (1, delayA) * fadeA + readDelay (1, delayB) * fadeB) / norm : outL;
        audio.setSample (0, i, outL);
        if (channels > 1) audio.setSample (1, i, outR);
        if (++delayWrite >= (int) delayLeft.size()) delayWrite = 0;
        (void) analysisRate;
    }
}
} // namespace mixaura::dsp
