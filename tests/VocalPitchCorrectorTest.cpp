#include "../Source/dsp/VocalPitchCorrector.h"
#include <cmath>
#include <iostream>

namespace
{
int failures = 0;
void check (bool ok, const char* message)
{
    if (! ok) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
}

int main()
{
    constexpr double sr = 48000.0;
    mixaura::dsp::VocalPitchCorrector tuner;
    tuner.prepare (sr, 512);
    juce::AudioBuffer<float> audio (1, 512);
    double phase = 0.0;
    constexpr double inputHz = 220.0;
    for (int block = 0; block < 500; ++block)
    {
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            phase += juce::MathConstants<double>::twoPi * inputHz / sr;
            audio.setSample (0, i, 0.35f * (float) std::sin (phase));
        }
        tuner.process (audio, 0.0f, 30.0f, 0, 0x0ab5, 0.0f);
    }
    check (std::abs (tuner.detectedHz() - (float) inputHz) < 4.0f, "YIN F0 tracking for sustained A3 tone");
    check (tuner.confidence() > 0.35f, "voiced frame confidence");

    for (int block = 0; block < 500; ++block)
    {
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            phase += juce::MathConstants<double>::twoPi * inputHz / sr;
            audio.setSample (0, i, 0.35f * (float) std::sin (phase));
        }
        tuner.process (audio, 1.0f, 15.0f, 0, 0x0ab5, 0.0f);
        for (int i = 0; i < audio.getNumSamples(); ++i)
            check (std::isfinite (audio.getSample (0, i)), "corrected audio remains finite");
    }
    check (std::abs (tuner.correctionSemitones()) > 0.1f, "active correction requests a non-zero pitch shift");

    juce::AudioBuffer<float> silence (1, 512);
    silence.clear();
    tuner.process (silence, 1.0f, 25.0f, 0, 0x0ab5, 0.0f);
    for (int i = 0; i < silence.getNumSamples(); ++i)
        check (std::isfinite (silence.getSample (0, i)), "silence does not produce invalid output");

    std::cout << (failures == 0 ? "Pitch correction tests passed" : "Pitch correction test failures: " + std::to_string (failures)) << '\n';
    return failures == 0 ? 0 : 1;
}
