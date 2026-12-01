#pragma once
#include "Params.h"
#include <juce_dsp/juce_dsp.h>
#include <optional>

namespace mixaura
{
/** Perfil tonal medido pela MÁGICA (dB relativos à faixa 500–1500 Hz) — igual a magic.ts. */
struct VoiceProfile { float low = 0, mud = 0, body = 0, presence = 0, sib = 0, air = 0, crest = 0, level = -90; };

/**
 * Acumula espectros do sinal de entrada (~3 s) e gera o VoiceProfile.
 * Roda na thread de mensagens (alimentada por um FIFO do áudio) — nunca bloqueia o áudio.
 */
class VoiceAnalyzer
{
public:
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder; // 2048, como o AnalyserNode
    void start (double sampleRate, double ms = 3000);
    bool isRunning() const { return running; }
    /** alimenta amostras; devolve true quando a análise terminou */
    bool push (const float* x, int n);
    std::optional<VoiceProfile> result() const;
private:
    void frame();
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::blackman, false };
    std::vector<float> ring = std::vector<float> ((size_t) fftSize, 0.0f), work = std::vector<float> ((size_t) fftSize * 2, 0.0f);
    std::vector<double> acc = std::vector<double> ((size_t) fftSize / 2, 0.0);
    int ringPos = 0, sinceFrame = 0, hop = 1920, total = 0, needed = 0, frames = 0;
    double sr = 48000, rmsSum = 0; float pkMax = 0; bool running = false;
};

/** MÁGICA: converte os desvios do perfil em ajustes de knob (mesma matemática da versão web). */
ParamSet applyMagic (const ParamSet& base, const VoiceProfile& v, float intensity);
} // namespace mixaura
