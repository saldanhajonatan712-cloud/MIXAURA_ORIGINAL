#pragma once
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <complex>
#include <vector>

namespace mixaura::dsp
{
inline float db2g (float db) { return std::pow (10.0f, db / 20.0f); }
inline float g2db (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-6f)); }

/**
 * Biquad com as MESMAS fórmulas do BiquadFilterNode da Web Audio API (RBJ cookbook,
 * shelves com S = 1 — como no navegador, o Q não altera as shelves).
 * Assim as curvas do EQ ficam idênticas às da versão web.
 */
struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
enum class FType { lowpass, highpass, bandpass, peaking, lowshelf, highshelf };

inline Coeffs design (FType t, double sr, double f, double q, double gainDb)
{
    f = juce::jlimit (1.0, sr * 0.499, f);
    q = std::max (q, 1.0e-4);
    const double w0 = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w0), sw = std::sin (w0);
    const double A = std::pow (10.0, gainDb / 40.0);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch (t)
    {
        case FType::lowpass:  { const double al = sw / (2 * q); b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break; }
        case FType::highpass: { const double al = sw / (2 * q); b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break; }
        case FType::bandpass: { const double al = sw / (2 * q); b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break; }
        case FType::peaking:  { const double al = sw / (2 * q); b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; break; }
        case FType::lowshelf:
        {
            const double al = sw / 2 * std::sqrt (2.0), k = 2 * std::sqrt (A) * al;
            b0 = A * ((A + 1) - (A - 1) * cw + k); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - k);
            a0 = (A + 1) + (A - 1) * cw + k; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - k; break;
        }
        case FType::highshelf:
        {
            const double al = sw / 2 * std::sqrt (2.0), k = 2 * std::sqrt (A) * al;
            b0 = A * ((A + 1) + (A - 1) * cw + k); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - k);
            a0 = (A + 1) - (A - 1) * cw + k; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - k; break;
        }
    }
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

/** Resposta em magnitude (dB) — usada para desenhar a curva dourada do EQ. */
inline double magnitudeDb (const Coeffs& c, double f, double sr)
{
    const std::complex<double> z = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / sr);
    const auto num = c.b0 + c.b1 * z + c.b2 * z * z, den = 1.0 + c.a1 * z + c.a2 * z * z;
    return 20.0 * std::log10 (std::max (1.0e-9, std::abs (num / den)));
}

struct Biquad
{
    Coeffs c;
    double z1 = 0, z2 = 0;
    inline float process (float x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
    void snapDenormals() { if (std::abs (z1) < 1e-20) z1 = 0; if (std::abs (z2) < 1e-20) z2 = 0; }
};

/** Equivalente ao setTargetAtTime da Web Audio: aproximação exponencial com constante de tempo tau. */
struct Smooth
{
    float cur = 0, target = 0;
    void set (float v) { target = v; }
    void snap (float v) { cur = target = v; }
    inline float step (float coef) noexcept { cur += (target - cur) * coef; return cur; }
    static float coefFor (float tauSec, double rate) { return tauSec <= 0 ? 1.0f : (float) (1.0 - std::exp (-1.0 / (tauSec * rate))); }
};

/** Linha de atraso circular com leitura fracionária (interpolação linear). */
struct DelayLine
{
    std::vector<float> buf; int w = 0;
    void prepare (int size) { buf.assign ((size_t) std::max (4, size), 0.0f); w = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) noexcept { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    /** leitura d amostras atrás da última escrita (d >= 1) */
    inline float read (float d) const noexcept
    {
        const int n = (int) buf.size();
        d = juce::jlimit (1.0f, (float) (n - 2), d);
        float pos = (float) w - d; while (pos < 0) pos += (float) n;
        const int i0 = (int) pos; const int i1 = (i0 + 1) % n; const float fr = pos - (float) i0;
        return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * fr;
    }
};

/**
 * Compressor feed-forward com joelho suave e ganho de compensação automático
 * no estilo do DynamicsCompressorNode (makeup = 0,6 × redução no 0 dBFS).
 */
struct Compressor
{
    float thr = -24, ratio = 1, knee = 6, attCoef = 0.1f, relCoef = 0.01f;
    float grDb = 0;  // redução atual (<= 0)
    bool autoMakeup = true;

    void setTimes (float attackSec, float releaseSec, double sr)
    {
        attCoef = Smooth::coefFor (std::max (0.0001f, attackSec), sr);
        relCoef = Smooth::coefFor (std::max (0.001f, releaseSec), sr);
    }
    float staticCurve (float inDb) const
    {
        const float over = inDb - thr;
        if (knee > 0 && 2 * std::abs (over) <= knee)
            return inDb + (1.0f / ratio - 1.0f) * (over + knee / 2) * (over + knee / 2) / (2 * knee);
        return over > knee / 2 ? thr + over / ratio : inDb;
    }
    float makeupDb() const { return autoMakeup ? -0.6f * (staticCurve (0.0f) - 0.0f) * 1.0f : 0.0f; }
    /** devolve o ganho linear a aplicar dado o nível de pico do detector */
    inline float gainFor (float peak) noexcept
    {
        const float inDb = g2db (peak);
        const float target = std::min (0.0f, staticCurve (inDb) - inDb);
        grDb += (target - grDb) * (target < grDb ? attCoef : relCoef);
        return db2g (grDb);
    }
};
} // namespace mixaura::dsp
