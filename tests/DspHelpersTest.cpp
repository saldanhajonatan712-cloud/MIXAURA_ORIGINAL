#include "../Source/dsp/DspHelpers.h"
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
    using namespace mixaura::dsp;
    constexpr double sr = 48000.0;
    const double nyquist = sr * 0.5;

    for (auto type : { FType::lowpass, FType::highpass, FType::bandpass, FType::peaking, FType::lowshelf, FType::highshelf })
    {
        const auto c = design (type, sr, 1000.0, 0.8, 6.0);
        check (std::isfinite (c.b0) && std::isfinite (c.b1) && std::isfinite (c.b2)
               && std::isfinite (c.a1) && std::isfinite (c.a2), "filter coefficients finite");
        for (double hz : { 0.0, 100.0, 1000.0, 10000.0, nyquist })
            check (std::isfinite (magnitudeDb (c, hz, sr)), "frequency response finite at DC, passband, and Nyquist");
    }

    const auto peak = design (FType::peaking, sr, 1000.0, 0.8, 6.0);
    check (std::abs (magnitudeDb (peak, 1000.0, sr) - 6.0) < 0.02, "peaking filter center gain matches requested dB");
    const auto lowShelf = design (FType::lowshelf, sr, 1000.0, 0.7, 6.0);
    const auto highShelf = design (FType::highshelf, sr, 1000.0, 0.7, 6.0);
    check (std::abs (magnitudeDb (lowShelf, 0.0, sr) - 6.0) < 0.02, "low shelf DC gain");
    check (std::abs (magnitudeDb (highShelf, nyquist, sr) - 6.0) < 0.02, "high shelf Nyquist gain");
    check (std::isfinite (design (FType::peaking, 0.0, 200.0, 1.0, 0.0).b0), "invalid sample rate fails safely");

    Biquad filter;
    filter.setSmoothingTime (0.004, sr);
    filter.setCoefficients (design (FType::lowpass, sr, 200.0, 0.707, 0));
    filter.snapCoefficients();
    double phase = 0;
    for (int i = 0; i < 250000; ++i)
    {
        if (i % 2048 == 0)
            filter.setCoefficients (design (FType::lowpass, sr, 80.0 + (i % 16000) * 0.8, 0.707, 0));
        phase += 2.0 * juce::MathConstants<double>::pi * 173.0 / sr;
        const float y = filter.process ((float) std::sin (phase));
        check (std::isfinite (y) && std::abs (y) < 10.0f, "biquad parameter sweep remains finite and bounded");
    }

    Smooth smooth; smooth.snap (0); smooth.set (1);
    const float coefficient = Smooth::coefFor (0.01f, sr);
    float value = 0;
    for (int i = 0; i < (int) sr; ++i) value = smooth.step (coefficient);
    check (std::abs (value - 1.0f) < 1.0e-4f, "smoothed parameter converges to target");

    DelayLine delay; delay.prepare (16); delay.push (1.0f);
    for (int i = 0; i < 15; ++i) delay.push (0.0f);
    check (std::isfinite (delay.read (1.0f)), "delay read is finite at minimum delay");
    check (delay.read (std::numeric_limits<float>::quiet_NaN()) == delay.read (1.0f), "non-finite delay request safely clamps");
    DelayLine empty;
    check (empty.read (1.0f) == 0.0f, "unprepared delay reads silence");

    Compressor compressor;
    compressor.thr = -20; compressor.ratio = 4; compressor.knee = 6;
    const float left = compressor.staticCurve (-23.001f), atLowEdge = compressor.staticCurve (-23.0f);
    const float atHighEdge = compressor.staticCurve (-17.0f), right = compressor.staticCurve (-16.999f);
    check (std::abs (left - atLowEdge) < 0.01f, "compressor lower soft-knee boundary is continuous");
    check (std::abs (atHighEdge - right) < 0.01f, "compressor upper soft-knee boundary is continuous");
    for (float x : { 0.0f, 0.25f, 1.0f, std::numeric_limits<float>::quiet_NaN() })
        check (std::isfinite (compressor.gainFor (x)), "compressor gain remains finite for silence and invalid input");

    std::cout << (failures == 0 ? "DSP helper tests passed" : "DSP helper test failures: " + std::to_string (failures)) << '\n';
    return failures == 0 ? 0 : 1;
}
