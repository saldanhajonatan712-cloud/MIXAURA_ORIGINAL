#pragma once
#include "DspHelpers.h"
#include "../params/Params.h"
#include <atomic>

namespace mixaura
{
/** Medidores publicados pelo áudio para a interface (atômicos, sem locks). */
struct Meters
{
    std::atomic<float> inPeakDb { -90 }, outPeakDb { -90 }, outRms { 0 }, deessDb { 0 }, resoDb { 0 }, resoHz { 0 }, limiterDb { 0 };
    std::atomic<bool> gateOpen { false }, clipped { false };
};

/** FIFO lock-free de amostras (áudio → thread de mensagens) para espectro, MÁGICA e BPM. */
struct SampleFifo
{
    explicit SampleFifo (int size) : fifo (size), data ((size_t) size, 0.0f) {}
    void push (const float* x, int n)
    {
        const auto scope = fifo.write (std::min (n, fifo.getFreeSpace()));
        if (scope.blockSize1 > 0) std::copy (x, x + scope.blockSize1, data.begin() + scope.startIndex1);
        if (scope.blockSize2 > 0) std::copy (x + scope.blockSize1, x + scope.blockSize1 + scope.blockSize2, data.begin() + scope.startIndex2);
    }
    int pop (float* dst, int max)
    {
        const auto scope = fifo.read (std::min (max, fifo.getNumReady()));
        if (scope.blockSize1 > 0) std::copy (data.begin() + scope.startIndex1, data.begin() + scope.startIndex1 + scope.blockSize1, dst);
        if (scope.blockSize2 > 0) std::copy (data.begin() + scope.startIndex2, data.begin() + scope.startIndex2 + scope.blockSize2, dst + scope.blockSize1);
        return scope.blockSize1 + scope.blockSize2;
    }
    juce::AbstractFifo fifo; std::vector<float> data;
};

/**
 * MIX AURA ENGINE — porta da cadeia Web Audio (src/audio/engine.ts) para C++ em tempo real.
 * Ordem: Gate → HPF(CLEAN) → EQ 6 bandas → Tom (Weight/Mud/Clarity/Presence/Bright/Air) →
 * Supressor de ressonâncias (CLEAN) → De-esser dinâmico → Compressor (DYNAMICS) →
 * Saturação CLEAN + SATURATION (oversampling 4x) → Width (M/S) + Delay + Reverb + Modulation →
 * Master → Gain → Output → Limiter → Clipper (oversampling 4x, teto em dBTP).
 */
class MixAuraEngine
{
public:
    explicit MixAuraEngine (juce::AudioProcessorValueTreeState&);
    void prepare (double sampleRate, int maxBlock);
    void reset();
    /** buffer estéreo (ou mono) de entrada → saída processada no mesmo buffer */
    void process (juce::AudioBuffer<float>&, double hostBpm);
    int getLatency() const { return latency; }
    void duck();                                  // abaixa e volta suave (troca de preset)
    void rebuildReverbIfNeeded();                 // chamado na thread de mensagens
    /** curva combinada HPF + EQ + Tom (para o desenho) — thread de mensagens */
    void responseDb (const std::vector<double>& freqs, std::vector<double>& out) const;
    double getSampleRate() const { return sr; }
    float currentBpm() const { return bpmInUse.load(); }

    Meters meters;
    SampleFifo preFifo { 1 << 17 }, postFifo { 1 << 16 };

private:
    void readParams (double hostBpm);
    void updateFilters (float ctrlCoef);
    void controlTick (int n);
    void analyseReso();

    juce::AudioProcessorValueTreeState& state;
    std::vector<std::pair<const char*, std::atomic<float>*>> ptr;   // busca sem alocação
    float P (const char* id) const
    {
        for (auto& [k, v] : ptr) if (std::strcmp (k, id) == 0) return v->load (std::memory_order_relaxed);
        return 0.0f;
    }
    // parâmetros lidos na taxa de controle (ponteiros diretos)
    std::atomic<float> *pClean = nullptr, *pGateOn = nullptr, *pGateThr = nullptr, *pCleanGate = nullptr, *pDeesser = nullptr,
                       *pCleanLow = nullptr, *pCleanHigh = nullptr, *pCleanReso = nullptr, *pCleanDepth = nullptr;
    struct Designed { double f = -1, q = -1, g = -1e9; int type = -1; };
    Designed lastHpf, lastEq[kNumBands], lastTone[6], lastReso, lastDeess, lastRevTone;
    static bool changed (Designed& d, double f, double q, double g, int t)
    {
        if (std::abs (d.f - f) < 1e-3 * std::max (1.0, f) && std::abs (d.q - q) < 1e-4 && std::abs (d.g - g) < 1e-3 && d.type == t) return false;
        d = { f, q, g, t }; return true;
    }
    float satNorm = 1, satNormK = -1;
    std::atomic<float>* bandPtr[kNumBands][4] {};

    double sr = 48000; int maxBlock = 512, latency = 0;
    std::atomic<float> bpmInUse { 120 };

    // filtros (mono)
    dsp::Biquad hpf, eq[kNumBands], tone[6], reso, deess, sibBand, delayLp, revToneL, revToneR;
    dsp::Smooth hpfF, eqF[kNumBands], eqG[kNumBands], eqQ[kNumBands], toneG[6];
    dsp::Smooth resoF, resoG, resoQ, deessG;
    int eqType[kNumBands] {};

    // dinâmica
    dsp::Compressor comp, masterComp;
    dsp::Smooth compMakeup, masterMakeup;
    float gateEnv = 0, sibEnv = 0, gateGain = 1, gateHoldSamples = 0; bool gateOpenState = true;
    float limGr = 0, limAtt = 0, limRel = 0; int limLook = 0; dsp::DelayLine limDlL, limDlR;

    // saturações
    dsp::Smooth cleanWet, cleanDry, cleanOut, satWet, satDry, satK;
    std::unique_ptr<juce::dsp::Oversampling<float>> osSat, osClip;

    // espaço
    dsp::DelayLine sideDl, delayDl, chorusDl, preDl, dryDlL, dryDlR;
    dsp::Smooth sideGain, delayTime, delayFb, delayWet, preDelay, revWet, chorusWet, lfoDepth;
    double lfoPhase = 0;
    juce::dsp::Convolution reverb { juce::dsp::Convolution::NonUniform { 256 } };
    std::atomic<float> wantedDecay { 1.8f }; float loadedDecay = -1;

    // saída
    dsp::Smooth masterGain, outGain, wetGain, bypassGain, ceiling, revToneF;
    float safety = 1; int duckPhase = 0; float duckPos = 0; std::atomic<bool> duckRequest { false };

    // análise de ressonâncias (CLEAN)
    static constexpr int resoOrder = 12, resoSize = 1 << resoOrder;
    juce::dsp::FFT resoFft { resoOrder };
    juce::dsp::WindowingFunction<float> resoWin { (size_t) resoSize, juce::dsp::WindowingFunction<float>::blackman, false };
    std::vector<float> resoRing, resoWork, resoSmooth; int resoPos = 0, resoHop = 0;
    float resoDbNow = 0, resoHzNow = 0;

    // buffers de trabalho
    juce::AudioBuffer<float> mono, stereo, revBuf, dryBuf;
    int ctrlCounter = 0;
    float inPk = 0, outPk = 0; double outSq = 0; int meterN = 0;
};
} // namespace mixaura
