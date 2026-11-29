#include "Params.h"

namespace mixaura
{
using APVTS = juce::AudioProcessorValueTreeState;

static juce::NormalisableRange<float> rangeFor (const Spec& s)
{
    juce::NormalisableRange<float> r (s.min, s.max, s.step);
    const juce::String u (s.unit), id (s.id);
    if (u == "Hz" || id == "delayMs" || id == "compRelease" || id == "compAttack" || id == "reverbDecay")
        r.setSkewForCentre (std::sqrt (std::max (0.001f, s.min) * s.max));
    return r;
}

static juce::String fmt (const Spec& s, float v)
{
    const juce::String u (s.unit), id (s.id);
    if (id == "delayDiv") return kDivs[juce::jlimit (0, 6, (int) std::round (v))];
    if (u == "%") return juce::String (juce::roundToInt (v)) + "%";
    if (u == "Hz") return v >= 1000 ? juce::String (v / 1000.0f, 2) + "k" : juce::String (juce::roundToInt (v)) + "Hz";
    if (u == "dB" && (id == "gain" || id == "output")) return (v > 0 ? "+" : "") + juce::String (v, 1) + "dB";
    return juce::String (v, s.step < 1 ? 1 : 0) + u;
}

APVTS::ParameterLayout createLayout()
{
    APVTS::ParameterLayout layout;
    int version = 1;
    for (auto& s : kSpecs)
    {
        auto attrs = juce::AudioParameterFloatAttributes()
                         .withStringFromValueFunction ([s] (float v, int) { return fmt (s, v); })
                         .withLabel (s.unit);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { s.id, version }, s.name, rangeFor (s), s.def, attrs));
    }
    const char* boolNames[] { "Tempo Sync", "BPM Auto (Host)", "Noise Gate", "Clean", "Bypass" };
    const bool boolDefs[] { true, false, false, false, false };
    for (size_t i = 0; i < kBools.size(); ++i)
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { kBools[i], version }, boolNames[i], boolDefs[i]));

    const auto defs = defaultParams();
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto n = "EQ " + juce::String (b + 1) + " ";
        juce::NormalisableRange<float> fr (kEqFMin, kEqFMax, 1.0f); fr.setSkewForCentre (632.0f);
        juce::NormalisableRange<float> qr (kEqQMin, kEqQMax, 0.01f); qr.setSkewForCentre (1.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { eqId (b, "Freq"), version }, n + "Freq", fr, defs.eq[(size_t) b].freq,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000 ? juce::String (v / 1000.0f, 2) + "kHz" : juce::String (juce::roundToInt (v)) + "Hz"; })));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { eqId (b, "Gain"), version }, n + "Gain",
            juce::NormalisableRange<float> (kEqGMin, kEqGMax, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + "dB"; })));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { eqId (b, "Q"), version }, n + "Q", qr, defs.eq[(size_t) b].q));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { eqId (b, "Type"), version }, n + "Type",
            juce::StringArray { "Low Shelf", "Peaking", "High Shelf" }, (int) defs.eq[(size_t) b].type));
    }
    return layout;
}

ParamRefs::ParamRefs (APVTS& s) : state (s)
{
    for (int b = 0; b < kNumBands; ++b)
    {
        bandFreq[b] = s.getRawParameterValue (eqId (b, "Freq"));
        bandGain[b] = s.getRawParameterValue (eqId (b, "Gain"));
        bandQ[b]    = s.getRawParameterValue (eqId (b, "Q"));
        bandType[b] = s.getRawParameterValue (eqId (b, "Type"));
    }
}

float ParamRefs::get (const char* id) const
{
    // getRawParameterValue faz busca em mapa; o motor guarda os ponteiros em cache (ver MixAuraEngine).
    if (auto* p = state.getRawParameterValue (id)) return p->load (std::memory_order_relaxed);
    return 0.0f;
}

ParamSet defaultParams()
{
    ParamSet p;
    for (auto& s : kSpecs) p.v[s.id] = s.def;
    p.v["delaySync"] = 1; p.v["bpmAuto"] = 0; p.v["gateOn"] = 0; p.v["clean"] = 0; p.v["bypass"] = 0;
    p.eq = {{ { BandType::lowshelf, 100, 0, 0.7f }, { BandType::peaking, 250, 0, 1 }, { BandType::peaking, 800, 0, 1 },
              { BandType::peaking, 2500, 0, 1 }, { BandType::peaking, 6000, 0, 1 }, { BandType::highshelf, 12000, 0, 0.7f } }};
    return p;
}

ParamSet readParams (APVTS& s)
{
    ParamSet p;
    for (auto& sp : kSpecs) p.v[sp.id] = s.getRawParameterValue (sp.id)->load();
    for (auto* b : kBools) p.v[b] = s.getRawParameterValue (b)->load();
    for (int b = 0; b < kNumBands; ++b)
        p.eq[(size_t) b] = { (BandType) juce::roundToInt (s.getRawParameterValue (eqId (b, "Type"))->load()),
                             s.getRawParameterValue (eqId (b, "Freq"))->load(), s.getRawParameterValue (eqId (b, "Gain"))->load(),
                             s.getRawParameterValue (eqId (b, "Q"))->load() };
    return p;
}

void setParam (APVTS& s, const juce::String& id, float value)
{
    if (auto* prm = s.getParameter (id))
    {
        const auto norm = prm->convertTo0to1 (value);
        if (std::abs (prm->getValue() - norm) > 1.0e-6f) prm->setValueNotifyingHost (norm);
    }
}

void writeParams (APVTS& s, const ParamSet& p, bool includeMagicIntensity)
{
    for (auto& [k, v] : p.v)
        if (includeMagicIntensity || k != "magicIntensity") setParam (s, k, v);
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& e = p.eq[(size_t) b];
        setParam (s, eqId (b, "Type"), (float) (int) e.type);
        setParam (s, eqId (b, "Freq"), e.freq);
        setParam (s, eqId (b, "Gain"), e.gain);
        setParam (s, eqId (b, "Q"), e.q);
    }
}
} // namespace mixaura
