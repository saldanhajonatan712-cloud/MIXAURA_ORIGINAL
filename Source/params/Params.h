#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

/**
 * MIX AURA — definição de parâmetros.
 * Os IDs são os MESMOS nomes usados na versão web (src/audio/types.ts),
 * assim presets e documentação continuam valendo 1:1.
 */
namespace mixaura
{
struct Spec { const char* id; const char* name; float min, max, def, step; const char* unit; };

// Limites e valores iniciais — idênticos a SPECS da versão web.
inline constexpr std::array<Spec, 37> kSpecs {{
    { "clarity",        "Clarity",          0,    100,   0,    1,    "%" },
    { "presence",       "Presence",         0,    100,   0,    1,    "%" },
    { "weight",         "Weight",           0,    100,   0,    1,    "%" },
    { "bright",         "Bright",           0,    100,   0,    1,    "%" },
    { "air",            "Air",              0,    100,   0,    1,    "%" },
    { "dynamics",       "Dynamics",         0,    100,   0,    1,    "%" },
    { "compThreshold",  "Comp Threshold",  -40,   0,   -20,    0.5f, "dB" },
    { "compRatio",      "Comp Ratio",       1,    10,    3,    0.1f, ":1" },
    { "compAttack",     "Comp Attack",      1,    100,  10,    1,    "ms" },
    { "compRelease",    "Comp Release",     30,   500, 120,    5,    "ms" },
    { "deesser",        "De-Esser",         0,    100,   0,    1,    "%" },
    { "saturation",     "Saturation",       0,    100,   0,    1,    "%" },
    { "width",          "Width",            0,    100,   0,    1,    "%" },
    { "delayMix",       "Delay Mix",        0,    100,   0,    1,    "%" },
    { "delayFeedback",  "Delay Feedback",   0,    85,   25,    1,    "%" },
    { "delayDiv",       "Delay Time (Sync)",0,    6,     4,    1,    "" },
    { "delayMs",        "Delay Time (Free)",20,   1500, 250,   1,    "ms" },
    { "reverbMix",      "Reverb Mix",       0,    100,   0,    1,    "%" },
    { "reverbDecay",    "Reverb Decay",     0.3f, 6,     1.8f, 0.1f, "s" },
    { "reverbPredelay", "Reverb Pre-Delay", 0,    150,  25,    1,    "ms" },
    { "reverbBright",   "Reverb Bright",    0,    100,  55,    1,    "%" },
    { "modulation",     "Modulation",       0,    100,   0,    1,    "%" },
    { "master",         "Master",           0,    100,   0,    1,    "%" },
    { "gain",           "Gain",            -12,   12,    0,    0.1f, "dB" },
    { "output",         "Output",          -24,   6,    -6,    0.1f, "dB" },
    { "gateThreshold",  "Gate Threshold",  -80,  -20,  -50,    0.5f, "dB" },
    { "cleanGate",      "Clean Gate",      -60,  -15,  -30,    0.5f, "dB" },
    { "cleanHpf",       "Clean HPF",        40,   250, 112,    1,    "Hz" },
    { "cleanDepth",     "Clean Depth",      0,    100,  75,    1,    "%" },
    { "cleanReso",      "Clean Resonance",  0,    100,  70,    1,    "%" },
    { "cleanLow",       "Clean Range Low",  3000, 8000, 5080,  10,   "Hz" },
    { "cleanHigh",      "Clean Range High", 5000, 12000,8110,  10,   "Hz" },
    { "cleanSat",       "Clean Sat",        0,    30,    8,    1,    "%" },
    { "cleanSatGain",   "Clean Sat Gain",   0,    3,     0.9f, 0.1f, "dB" },
    { "limiterCeiling", "Limiter Ceiling", -6,   -0.1f, -1,    0.1f, "dBTP" },
    { "bpm",            "BPM",              60,   200, 120,    1,    "BPM" },
    { "magicIntensity", "Magic Intensity",  0,    100,  60,    1,    "%" },
}};

inline const Spec* findSpec (const juce::String& id)
{
    for (auto& s : kSpecs) if (id == s.id) return &s;
    return nullptr;
}

// Parâmetros liga/desliga
inline constexpr std::array<const char*, 5> kBools { "delaySync", "bpmAuto", "gateOn", "clean", "bypass" };

enum class BandType { lowshelf = 0, peaking = 1, highshelf = 2 };
inline constexpr int kNumBands = 6;
inline juce::String eqId (int band, const char* what) { return "eq" + juce::String (band + 1) + what; }

inline const juce::StringArray kDivs { "1/2", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16" };
inline constexpr std::array<double, 7> kDivBeats { 2.0, 1.0, 2.0 / 3.0, 0.75, 0.5, 1.0 / 3.0, 0.25 };

// EQ — limites (EQ_LIMITS)
inline constexpr float kEqFMin = 20, kEqFMax = 20000, kEqGMin = -18, kEqGMax = 18, kEqQMin = 0.1f, kEqQMax = 10;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/** Leitura em tempo real (ponteiros atômicos para cada parâmetro) — sem alocação no áudio. */
struct ParamRefs
{
    explicit ParamRefs (juce::AudioProcessorValueTreeState&);
    float get (const char* id) const;
    bool on (const char* id) const { return get (id) > 0.5f; }
    std::atomic<float>* bandFreq[kNumBands] {}, *bandGain[kNumBands] {}, *bandQ[kNumBands] {}, *bandType[kNumBands] {};
private:
    juce::AudioProcessorValueTreeState& state;
};

/** Valores "planos" dos parâmetros (para presets, MÁGICA e assistente). */
struct EqBand { BandType type; float freq, gain, q; };
struct ParamSet
{
    std::map<juce::String, float> v;   // todos os numéricos + booleanos (0/1)
    std::array<EqBand, kNumBands> eq {};
    float& operator[] (const juce::String& k) { return v[k]; }
    float at (const juce::String& k) const { auto it = v.find (k); return it == v.end() ? 0.0f : it->second; }
};

ParamSet defaultParams();
ParamSet readParams (juce::AudioProcessorValueTreeState&);
void writeParams (juce::AudioProcessorValueTreeState&, const ParamSet&, bool includeMagicIntensity = false);
void setParam (juce::AudioProcessorValueTreeState&, const juce::String& id, float value);
} // namespace mixaura
