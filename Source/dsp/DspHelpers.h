#pragma once
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <complex>
#include <vector>

namespace mixaura::dsp
{
inline float db2g (float db) noexcept
{
    if (! std::isfinite (db)) return 0.0f;
    return std::pow (10.0f, juce::jlimit (-160.0f, 60.0f, db) / 20.0f);
}
inline float g2db (float g) noexcept
{
    if (! std::isfinite (g) || g <= 0.0f) return -120.0f;
    return 20.0f * std::log10 (std::max (g, 1.0e-6f));
}

struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
enum class FType { lowpass, highpass, bandpass, peaking, lowshelf, highshelf };

/** RBJ cookbook biquad designs. Shelf equations use S=1 (constant-slope definition). */
inline Coeffs design (FType t, double sr, double f, double q, double gainDb)
{
    if (! std::isfinite (sr) || sr <= 0.0) return {};
    f = juce::jlimit (1.0, sr * 0.499, std::isfinite (f) ? f : 1.0);
    q = std::max (1.0e-4, std::isfinite (q) ? q : 0.7071067811865476);
    gainDb = juce::jlimit (-48.0, 48.0, std::isfinite (gainDb) ? gainDb : 0.0);
    const double w0 = juce::MathConstants<double>::twoPi * f / sr;
    const double cw = std::cos (w0), sw = std::sin (w0), A = std::pow (10.0, gainDb / 40.0);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch (t)
    {
        case FType::lowpass:  { const double alpha = sw / (2 * q); b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break; }
        case FType::highpass: { const double alpha = sw / (2 * q); b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break; }
        case FType::bandpass: { const double alpha = sw / (2 * q); b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break; }
        case FType::peaking:  { const double alpha = sw / (2 * q); b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break; }
        case FType::lowshelf:
        {
            const double alpha = sw / 2 * std::sqrt (2.0), beta = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + beta);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - beta);
            a0 = (A + 1) + (A - 1) * cw + beta;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - beta;
            break;
        }
        case FType::highshelf:
        {
            const double alpha = sw / 2 * std::sqrt (2.0), beta = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + beta);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - beta);
            a0 = (A + 1) - (A - 1) * cw + beta;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - beta;
            break;
        }
    }
    if (! std::isfinite (a0) || std::abs (a0) < 1.0e-20) return {};
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

inline double magnitudeDb (const Coeffs& c, double f, double sr)
{
    if (! std::isfinite (sr) || sr <= 0 || ! std::isfinite (f)) return -120.0;
    const std::complex<double> z = std::polar (1.0, -juce::MathConstants<double>::twoPi * juce::jlimit (0.0, sr * 0.5, f) / sr);
    const auto num = c.b0 + c.b1 * z + c.b2 * z * z, den = 1.0 + c.a1 * z + c.a2 * z * z;
    const double magnitude = std::abs (num / den);
    return std::isfinite (magnitude) ? 20.0 * std::log10 (std::max (1.0e-9, magnitude)) : -120.0;
}

/**
 * Direct-form-II-transposed biquad. Target coefficient changes are interpolated per
 * sample. Callers must smooth the musical controls as well: coefficient interpolation
 * alone is not a proof of stability for arbitrary high-Q pole movements.
 */
struct Biquad
{
    Coeffs c, target;
    double z1 = 0, z2 = 0;
    double coefficientSmoothing = 1.0;

    void setSmoothingTime (double seconds, double sampleRate) noexcept
    {
        coefficientSmoothing = (! std::isfinite (seconds) || ! std::isfinite (sampleRate) || seconds <= 0 || sampleRate <= 0)
            ? 1.0 : 1.0 - std::exp (-1.0 / (seconds * sampleRate));
    }
    void setCoefficients (const Coeffs& next) noexcept
    {
        if (std::isfinite (next.b0) && std::isfinite (next.b1) && std::isfinite (next.b2)
            && std::isfinite (next.a1) && std::isfinite (next.a2)) target = next;
    }
    void snapCoefficients() noexcept { c = target; }

    inline float process (float x) noexcept
    {
        c.b0 += (target.b0 - c.b0) * coefficientSmoothing;
        c.b1 += (target.b1 - c.b1) * coefficientSmoothing;
        c.b2 += (target.b2 - c.b2) * coefficientSmoothing;
        c.a1 += (target.a1 - c.a1) * coefficientSmoothing;
        c.a2 += (target.a2 - c.a2) * coefficientSmoothing;
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return std::isfinite (y) ? (float) y : 0.0f;
    }
    void reset() noexcept { z1 = z2 = 0; }
    void snapDenormals() noexcept
    {
        if (std::abs (z1) < 1e-20) z1 = 0;
        if (std::abs (z2) < 1e-20) z2 = 0;
    }
};

struct Smooth
{
    float cur = 0, target = 0;
    void set (float v) noexcept { if (std::isfinite (v)) target = v; }
    void snap (float v) noexcept { if (std::isfinite (v)) cur = target = v; }
    inline float step (float coef) noexcept
    {
        coef = std::isfinite (coef) ? juce::jlimit (0.0f, 1.0f, coef) : 1.0f;
        cur += (target - cur) * coef;
        return cur;
    }
    static float coefFor (float tauSec, double rate) noexcept
    {
        if (! std::isfinite (tauSec) || ! std::isfinite (rate) || tauSec <= 0 || rate <= 0) return 1.0f;
        return (float) (1.0 - std::exp (-1.0 / (tauSec * rate)));
    }
};

struct DelayLine
{
    std::vector<float> buf; int w = 0;
    void prepare (int size) { buf.assign ((size_t) std::max (4, size), 0.0f); w = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) noexcept { if (buf.empty()) return; buf[(size_t) w] = std::isfinite (x) ? x : 0.0f; if (++w >= (int) buf.size()) w = 0; }
    inline float read (float d) const noexcept
    {
        const int n = (int) buf.size();
        if (n < 3) return 0.0f;
        d = std::isfinite (d) ? juce::jlimit (1.0f, (float) (n - 2), d) : 1.0f;
        float pos = (float) w - d;
        while (pos < 0) pos += (float) n;
        const int i0 = juce::jlimit (0, n - 1, (int) pos), i1 = (i0 + 1) % n;
        const float fr = pos - (float) i0;
        return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * fr;
    }
};

struct Compressor
{
    float thr = -24, ratio = 1, knee = 6, attCoef = 0.1f, relCoef = 0.01f;
    float grDb = 0;
    bool autoMakeup = true;
    void setTimes (float attackSec, float releaseSec, double sr) noexcept
    {
        attCoef = Smooth::coefFor (std::max (0.0001f, std::isfinite (attackSec) ? attackSec : 0.0001f), sr);
        relCoef = Smooth::coefFor (std::max (0.001f, std::isfinite (releaseSec) ? releaseSec : 0.001f), sr);
    }
    float staticCurve (float inDb) const noexcept
    {
        if (! std::isfinite (inDb)) return inDb < 0 ? inDb : 0.0f;
        const float safeRatio = std::max (1.0f, std::isfinite (ratio) ? ratio : 1.0f);
        const float safeKnee = std::max (0.0f, std::isfinite (knee) ? knee : 0.0f);
        const float over = inDb - (std::isfinite (thr) ? thr : -24.0f);
        if (safeKnee > 0 && 2 * std::abs (over) <= safeKnee)
            return inDb + (1.0f / safeRatio - 1.0f) * (over + safeKnee / 2) * (over + safeKnee / 2) / (2 * safeKnee);
        return over > safeKnee / 2 ? (std::isfinite (thr) ? thr : -24.0f) + over / safeRatio : inDb;
    }
    float makeupDb() const noexcept { return autoMakeup ? -0.6f * staticCurve (0.0f) : 0.0f; }
    inline float gainFor (float peak) noexcept
    {
        const float inDb = g2db (std::isfinite (peak) ? std::max (0.0f, peak) : 0.0f);
        const float target = std::min (0.0f, staticCurve (inDb) - inDb);
        const float coef = target < grDb ? attCoef : relCoef;
        grDb += (target - grDb) * (std::isfinite (coef) ? juce::jlimit (0.0f, 1.0f, coef) : 1.0f);
        return db2g (grDb);
    }
};
} // namespace mixaura::dsp
