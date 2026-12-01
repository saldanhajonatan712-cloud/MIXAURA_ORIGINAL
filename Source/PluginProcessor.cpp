#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mixaura;

MixAuraProcessor::MixAuraProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "MIXAURA", createLayout()),
      engine (state)
{
    // Abre como a versão web: preset 1 (Funk Melódico)
    writeParams (state, factoryPresets()[0].params);
    startTimerHz (30);
}

MixAuraProcessor::~MixAuraProcessor() { stopTimer(); }

bool MixAuraProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet(), in = l.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void MixAuraProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.getLatency());
}

void MixAuraProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) hostBpm = *bpm;
    // canais de entrada extras (mono → estéreo) já chegam no buffer; o motor faz a soma mono
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    engine.process (buffer, hostBpm.load());
}

const juce::String MixAuraProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return juce::isPositiveAndBelow (index, (int) p.size()) ? juce::String (index + 1) + ". " + p[(size_t) index].name : juce::String();
}

void MixAuraProcessor::loadPreset (int i)
{
    const auto& list = factoryPresets();
    if (! juce::isPositiveAndBelow (i, (int) list.size())) return;
    engine.duck();
    auto cur = readParams (state);
    auto p = list[(size_t) i].params;
    // como na versão web: CLEAN, GATE e BPM AUTO continuam como estavam
    p["clean"] = cur["clean"]; p["gateOn"] = cur["gateOn"]; p["bpmAuto"] = cur["bpmAuto"]; p["bypass"] = cur["bypass"];
    if (cur["bpmAuto"] > 0.5f) p["bpm"] = cur["bpm"];
    presetIdx = i;
    magic.on = false; magic.base.reset();
    writeParams (state, p);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void MixAuraProcessor::resetAll()
{
    engine.duck();
    auto d = defaultParams();
    d["magicIntensity"] = state.getRawParameterValue ("magicIntensity")->load();
    writeParams (state, d);
    magic.on = false; magic.base.reset();
}

void MixAuraProcessor::runMagic()
{
    if (magic.analyzing) return;
    if (magic.on && magic.base) { writeParams (state, *magic.base); magic.on = false; magic.base.reset(); notify ("Voltou ao original."); return; }
    if (recentInPeak < -60) { notify (juce::String::fromUTF8 ("Toque a voz no FL Studio (play) e cante para a MÁGICA analisar.")); return; }
    magic.analyzing = true;
    analyzer.start (getSampleRateSafe());
    notify (juce::String::fromUTF8 ("Analisando… cante por 3 segundos."));
}

void MixAuraProcessor::applyAssistant (const AssistantPlan& plan)
{
    if (! plan.apply) return;
    auto ps = readParams (state); int load = -1;
    auto l = look;
    plan.apply (ps, l, load);
    if (load >= 0)
    {
        // o preset entra primeiro; os ajustes do assistente são aplicados sobre ele
        loadPreset (load);
        auto after = readParams (state); auto l2 = look; int dummy = -1;
        plan.apply (after, l2, dummy);
        writeParams (state, after);
    }
    else writeParams (state, ps);
    look = l;
    if (onLookChanged) onLookChanged();
}

void MixAuraProcessor::timerCallback()
{
    engine.rebuildReverbIfNeeded();
    recentInPeak = std::max (recentInPeak - 1.5f, engine.meters.inPeakDb.load());

    // ---- entrada (MÁGICA + BPM) ----
    int got;
    while ((got = engine.preFifo.pop (tmp.data(), (int) tmp.size())) > 0)
    {
        if (magic.analyzing && analyzer.push (tmp.data(), got))
        {
            magic.analyzing = false;
            if (auto prof = analyzer.result())
            {
                const auto base = readParams (state);
                magic.base = base; magic.profile = prof; magic.on = true;
                lastIntensity = state.getRawParameterValue ("magicIntensity")->load();
                writeParams (state, applyMagic (base, *prof, lastIntensity));
                notify (juce::String::fromUTF8 ("MÁGICA aplicada. Clique de novo para voltar ao original."));
            }
            else notify (juce::String::fromUTF8 ("Sinal fraco demais. Cante durante a análise (3 s)."));
        }
        // envelope de ataques a 50 Hz para o BPM
        const int hop = (int) (getSampleRateSafe() / 50.0);
        for (int i = 0; i < got; ++i)
        {
            envAcc += tmp[(size_t) i] * tmp[(size_t) i];
            if (++envN >= hop)
            {
                const float rms = std::sqrt (envAcc / (float) envN);
                env.push_back (std::max (0.0f, rms - lastRms)); lastRms = rms; envAcc = 0; envN = 0;
                if (env.size() > 400) env.erase (env.begin()); // 8 s
            }
        }
    }
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (state.getRawParameterValue ("bpmAuto")->load() > 0.5f)
    {
        if (hostBpm.load() > 20) setParam (state, "bpm", (float) juce::jlimit (60.0, 200.0, std::round (hostBpm.load())));
        else if (now - lastBpmCalc > 2000) { lastBpmCalc = now; estimateBpm(); }
    }

    // MÁGICA: mudar a intensidade reaplica sobre o original
    const float inten = state.getRawParameterValue ("magicIntensity")->load();
    if (magic.on && magic.base && magic.profile && std::abs (inten - lastIntensity) > 0.01f)
    {
        lastIntensity = inten;
        writeParams (state, applyMagic (*magic.base, *magic.profile, inten));
    }

    // ---- espectro pós-EQ para o analisador (mesmo suavizado 0,7 do AnalyserNode) ----
    while ((got = engine.postFifo.pop (tmp.data(), (int) tmp.size())) > 0)
        for (int i = 0; i < got; ++i) { specRing[(size_t) specPos] = tmp[(size_t) i]; specPos = (specPos + 1) % specSize; }
    for (int i = 0; i < specSize; ++i) specWork[(size_t) i] = specRing[(size_t) ((specPos + i) % specSize)];
    specWin.multiplyWithWindowingTable (specWork.data(), (size_t) specSize);
    std::fill (specWork.begin() + specSize, specWork.end(), 0.0f);
    specFft.performFrequencyOnlyForwardTransform (specWork.data(), true);
    for (int i = 0; i < specSize / 2; ++i)
    {
        specMag[(size_t) i] = 0.7f * specMag[(size_t) i] + 0.3f * specWork[(size_t) i] / specSize;
        spectrumDb[(size_t) i] = dsp::g2db (specMag[(size_t) i]);
    }
}

void MixAuraProcessor::estimateBpm()
{
    const int n = (int) env.size(); const double rate = 50;
    if (n < 100) return;
    double mean = 0; for (auto v : env) mean += v; mean /= n;
    if (mean < 1e-4) return;
    double best = 0; int bestLag = 0;
    for (int lag = (int) std::round (60.0 / 180 * rate); lag <= (int) std::round (60.0 / 70 * rate); ++lag)
    {
        double c = 0; for (int i = 0; i + lag < n; ++i) c += (env[(size_t) i] - mean) * (env[(size_t) (i + lag)] - mean);
        if (c > best) { best = c; bestLag = lag; }
    }
    if (bestLag) setParam (state, "bpm", (float) juce::jlimit (60, 200, (int) std::round (60 * rate / bestLag)));
}

// ---------------- estado / presets do usuário ----------------
static juce::ValueTree lookToTree (const DragonLook& l)
{
    juce::ValueTree t ("LOOK");
    t.setProperty ("color", colorKey (l.color), nullptr); t.setProperty ("breath", l.iceBreath ? "ice" : "fire", nullptr);
    t.setProperty ("wings", l.wings, nullptr); t.setProperty ("tail", l.tail, nullptr);
    return t;
}
static DragonLook lookFromTree (const juce::ValueTree& t)
{
    DragonLook l;
    if (! t.isValid()) return l;
    l.color = colorFromKey (t.getProperty ("color", "red").toString()); l.iceBreath = t.getProperty ("breath", "fire").toString() == "ice";
    l.wings = (int) t.getProperty ("wings", 0); l.tail = (bool) t.getProperty ("tail", true);
    return l;
}

void MixAuraProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto s = state.copyState();
    s.removeChild (s.getChildWithName ("LOOK"), nullptr);
    s.appendChild (lookToTree (look), nullptr);
    s.setProperty ("presetIdx", presetIdx, nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, dest);
}

void MixAuraProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto t = juce::ValueTree::fromXml (*xml);
        if (! t.hasType (state.state.getType())) return;
        look = lookFromTree (t.getChildWithName ("LOOK"));
        presetIdx = (int) t.getProperty ("presetIdx", 0);
        state.replaceState (t);
        if (onLookChanged) onLookChanged();
    }
}

juce::File MixAuraProcessor::userPresetFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("MIX AURA").getChildFile ("Presets");
    f.createDirectory();
    return f;
}

bool MixAuraProcessor::saveUserPreset (const juce::File& file)
{
    auto s = state.copyState();
    s.removeChild (s.getChildWithName ("LOOK"), nullptr);
    s.appendChild (lookToTree (look), nullptr);
    if (auto xml = s.createXml()) return xml->writeTo (file.withFileExtension ("mixaura"));
    return false;
}

bool MixAuraProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (! xml) return false;
    auto t = juce::ValueTree::fromXml (*xml);
    if (! t.hasType (state.state.getType())) return false;
    engine.duck();
    // aplica parâmetro a parâmetro (notifica o host → automação continua coerente)
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            auto child = t.getChildWithProperty ("id", rp->paramID);
            if (child.isValid()) rp->setValueNotifyingHost (rp->convertTo0to1 ((float) child.getProperty ("value")));
        }
    look = lookFromTree (t.getChildWithName ("LOOK"));
    magic.on = false; magic.base.reset();
    if (onLookChanged) onLookChanged();
    return true;
}

juce::AudioProcessorEditor* MixAuraProcessor::createEditor() { return new MixAuraEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MixAuraProcessor(); }
