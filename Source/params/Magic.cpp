#include "Magic.h"

namespace mixaura
{
void VoiceAnalyzer::start (double sampleRate, double ms)
{
    sr = sampleRate; hop = std::max (256, (int) (sr * 0.040)); // um quadro a cada 40 ms
    needed = (int) (sr * ms / 1000.0); total = 0; frames = 0; rmsSum = 0; pkMax = 0; sinceFrame = 0;
    std::fill (acc.begin(), acc.end(), 0.0);
    running = true;
}

bool VoiceAnalyzer::push (const float* x, int n)
{
    if (! running) return false;
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) ringPos] = x[i]; ringPos = (ringPos + 1) % fftSize;
        if (++sinceFrame >= hop) { sinceFrame = 0; frame(); }
    }
    total += n;
    if (total >= needed) { running = false; return true; }
    return false;
}

void VoiceAnalyzer::frame()
{
    float pk = 0; double s = 0;
    for (int i = 0; i < fftSize; ++i)
    {
        const float v = ring[(size_t) ((ringPos + i) % fftSize)];
        work[(size_t) i] = v; pk = std::max (pk, std::abs (v)); s += (double) v * v;
    }
    const float rms = (float) std::sqrt (s / fftSize);
    if (rms < 0.003f) return; // ignora silêncio
    window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
    std::fill (work.begin() + fftSize, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);
    for (int i = 0; i < fftSize / 2; ++i)
    {
        const double mag = work[(size_t) i] / fftSize;
        acc[(size_t) i] += mag * mag; // potência (como 10^(dB/10))
    }
    pkMax = std::max (pkMax, pk); rmsSum += rms; ++frames;
}

std::optional<VoiceProfile> VoiceAnalyzer::result() const
{
    if (frames < 10) return std::nullopt;
    const double bw = sr / fftSize; const int bins = fftSize / 2;
    auto band = [&] (double lo, double hi)
    {
        double s = 0; int n = 0;
        for (int i = (int) std::floor (lo / bw); i <= std::min ((double) bins - 1, hi / bw); ++i) { s += acc[(size_t) i] / frames; ++n; }
        return (float) (10.0 * std::log10 (s / std::max (1, n) + 1e-12));
    };
    const float low = band (60, 150), mud = band (200, 500), body = band (500, 1500), pres = band (2000, 5000), sib = band (5000, 9000), air = band (10000, 16000);
    const double rmsAvg = rmsSum / frames;
    VoiceProfile p;
    p.low = low - body; p.mud = mud - body; p.body = 0; p.presence = pres - body; p.sib = sib - body; p.air = air - body;
    p.crest = (float) (20.0 * std::log10 (pkMax / rmsAvg)); p.level = (float) (20.0 * std::log10 (rmsAvg));
    return p;
}

static float clamp (float v, float lo = 0, float hi = 100) { return juce::jlimit (lo, hi, v); }

ParamSet applyMagic (const ParamSet& base, const VoiceProfile& v, float intensity)
{
    const float k = intensity / 100.0f;
    const float tLow = -6, tMud = -3, tPres = -8, tSib = -16, tAir = -26; // alvo tonal de voz mixada
    ParamSet p = base;
    auto b = [&] (const char* id) { return base.at (id); };

    const float low = v.low - tLow;           // graves: excesso → corta banda 1; falta → Weight
    p.eq[0].gain = clamp (p.eq[0].gain - std::max (0.0f, low) * 0.5f * k, -18, 18);
    p["weight"] = clamp (b ("weight") + std::max (0.0f, -low) * 4 * k);

    const float mud = v.mud - tMud;           // embolado → banda 2 em 320 Hz + Clarity
    p.eq[1].freq = 320;
    p.eq[1].gain = clamp (p.eq[1].gain - std::max (0.0f, mud) * 0.6f * k, -18, 18);
    p["clarity"] = clamp (b ("clarity") + std::max (0.0f, mud) * 5 * k);

    const float pres = v.presence - tPres;    // presença
    p["presence"] = clamp (b ("presence") - pres * 4 * k);

    const float sib = v.sib - tSib;           // sibilância → De-esser
    p["deesser"] = clamp (b ("deesser") + std::max (0.0f, sib) * 6 * k + 10 * k);
    if (sib < 0) p["bright"] = clamp (b ("bright") - sib * 3 * k);

    const float air = v.air - tAir;           // ar
    p["air"] = clamp (b ("air") - air * 2.5f * k);

    p["dynamics"] = clamp (b ("dynamics") + std::max (0.0f, v.crest - 12) * 4 * k);
    p["reverbMix"] = clamp (std::max (b ("reverbMix"), 14 * k), 0, 45);
    p["delayMix"] = clamp (std::max (b ("delayMix"), 8 * k), 0, 35);

    // Compensação de ganho: reforços tonais reduzem GAIN — a MÁGICA não aumenta o volume
    const float boostDb = (p["presence"] - b ("presence")) / 100 * 5 + (p["air"] - b ("air")) / 100 * 6 + (p["weight"] - b ("weight")) / 100 * 6
                        + (p["bright"] - b ("bright")) / 100 * 5 + (p["dynamics"] - b ("dynamics")) / 100 * 4;
    p["gain"] = std::max (-12.0f, b ("gain") - std::max (0.0f, boostDb) * 0.4f);
    p["output"] = std::min (b ("output"), -6.0f);
    return p;
}
} // namespace mixaura
