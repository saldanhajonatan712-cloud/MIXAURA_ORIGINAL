#include "MixAuraEngine.h"
#include <cstring>

namespace mixaura
{
using namespace dsp;
static constexpr int kCtrl = 16;              // taxa de controle: a cada 16 amostras
static constexpr float kTau = 0.03f;          // SMOOTH da versão web (30 ms)

MixAuraEngine::MixAuraEngine (juce::AudioProcessorValueTreeState& s) : state (s)
{
    for (auto& sp : kSpecs) ptr.push_back ({ sp.id, s.getRawParameterValue (sp.id) });
    for (auto* b : kBools) ptr.push_back ({ b, s.getRawParameterValue (b) });
    pClean = s.getRawParameterValue ("clean"); pGateOn = s.getRawParameterValue ("gateOn"); pGateThr = s.getRawParameterValue ("gateThreshold");
    pCleanGate = s.getRawParameterValue ("cleanGate"); pDeesser = s.getRawParameterValue ("deesser"); pCleanLow = s.getRawParameterValue ("cleanLow");
    pCleanHigh = s.getRawParameterValue ("cleanHigh"); pCleanReso = s.getRawParameterValue ("cleanReso"); pCleanDepth = s.getRawParameterValue ("cleanDepth");
    for (int b = 0; b < kNumBands; ++b)
    {
        bandPtr[b][0] = s.getRawParameterValue (eqId (b, "Type"));
        bandPtr[b][1] = s.getRawParameterValue (eqId (b, "Freq"));
        bandPtr[b][2] = s.getRawParameterValue (eqId (b, "Gain"));
        bandPtr[b][3] = s.getRawParameterValue (eqId (b, "Q"));
    }
}

void MixAuraEngine::prepare (double sampleRate, int block)
{
    sr = sampleRate; maxBlock = std::max (1, block);
    mono.setSize (1, maxBlock); stereo.setSize (2, maxBlock); revBuf.setSize (2, maxBlock); dryBuf.setSize (2, maxBlock);

    osSat = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    osClip = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    osSat->initProcessing ((size_t) maxBlock); osClip->initProcessing ((size_t) maxBlock);
    limLook = std::max (1, (int) std::round (sr * 0.0015));   // 1,5 ms de lookahead: o limiter age ANTES do pico (sem clip)
    latency = juce::roundToInt (osSat->getLatencyInSamples() + osClip->getLatencyInSamples()) + limLook;
    limDlL.prepare (limLook + 4); limDlR.prepare (limLook + 4);

    sideDl.prepare ((int) (sr * 0.05) + 4);
    delayDl.prepare ((int) (sr * 3.0) + 4);
    chorusDl.prepare ((int) (sr * 0.06) + 4);
    preDl.prepare ((int) (sr * 0.5) + 4);
    dryDlL.prepare (latency + 4); dryDlR.prepare (latency + 4);

    reverb.prepare ({ sr, (juce::uint32) maxBlock, 2 });
    loadedDecay = -1;
    rebuildReverbIfNeeded();

    resoRing.assign ((size_t) resoSize, 0.0f); resoWork.assign ((size_t) resoSize * 2, 0.0f); resoSmooth.assign ((size_t) resoSize / 2, 0.0f);
    resoHop = std::max (256, (int) (sr / 60.0)); // ~60 análises por segundo, como o requestAnimationFrame

    limAtt = Smooth::coefFor (0.0015f / 5.0f, sr); limRel = Smooth::coefFor (0.08f, sr);
    sibBand.c = design (FType::bandpass, sr, 6800, 1.2, 0);
    delayLp.c = design (FType::lowpass, sr, 6000, 0.7071, 0);
    lastHpf = lastReso = lastDeess = lastRevTone = {};
    for (auto& d : lastEq) d = {};
    for (auto& d : lastTone) d = {};
    reset();
}

void MixAuraEngine::reset()
{
    hpf.reset(); reso.reset(); deess.reset(); sibBand.reset(); delayLp.reset(); revToneL.reset(); revToneR.reset();
    for (auto& f : eq) f.reset();
    for (auto& f : tone) f.reset();
    limDlL.reset(); limDlR.reset(); sideDl.reset(); delayDl.reset(); chorusDl.reset(); preDl.reset(); dryDlL.reset(); dryDlR.reset();
    if (osSat) osSat->reset();
    if (osClip) osClip->reset();
    reverb.reset();
    comp.grDb = masterComp.grDb = 0; limGr = 0; gateEnv = sibEnv = 0; gateGain = 1;
    readParams (120.0);
    // começa já nos valores-alvo (sem rampas na abertura)
    for (auto* s : { &hpfF, &resoF, &resoG, &resoQ, &deessG, &compMakeup, &masterMakeup, &cleanWet, &cleanDry, &cleanOut, &satWet, &satDry, &satK,
                     &sideGain, &delayTime, &delayFb, &delayWet, &preDelay, &revWet, &chorusWet, &lfoDepth, &masterGain, &outGain, &wetGain, &bypassGain, &ceiling, &revToneF })
        s->snap (s->target);
    for (int i = 0; i < kNumBands; ++i) { eqF[i].snap (eqF[i].target); eqG[i].snap (eqG[i].target); eqQ[i].snap (eqQ[i].target); }
    for (auto& t : toneG) t.snap (t.target);
    resoF.snap (6400); resoQ.snap (4); resoG.snap (0); deessG.snap (0);
    updateFilters (1.0f);
}

void MixAuraEngine::duck() { duckRequest = true; }

void MixAuraEngine::rebuildReverbIfNeeded()
{
    const float decay = wantedDecay.load();
    if (std::abs (decay - loadedDecay) <= 0.05f) return;
    loadedDecay = decay;
    // IR de ruído com decaimento exponencial — igual a impulse() da versão web (determinístico)
    const int len = (int) (sr * std::min (6.0, decay * 1.2));
    juce::AudioBuffer<float> ir (2, std::max (1, len));
    juce::Random rnd (0x4D49584155524121LL);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = ir.getWritePointer (ch);
        for (int i = 0; i < len; ++i) d[i] = (rnd.nextFloat() * 2 - 1) * (float) std::exp (-6.9 * i / (sr * decay));
    }
    // carregamento é feito em thread de fundo pelo próprio JUCE — sem cliques nem bloqueio do áudio
    reverb.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no,
                                juce::dsp::Convolution::Normalise::no);
}

void MixAuraEngine::readParams (double hostBpm)
{
    const bool clean = P ("clean") > 0.5f;
    hpfF.set (clean ? P ("cleanHpf") : 20.0f);
    for (int b = 0; b < kNumBands; ++b)
    {
        eqType[b] = juce::roundToInt (bandPtr[b][0]->load());
        eqF[b].set (bandPtr[b][1]->load()); eqG[b].set (bandPtr[b][2]->load()); eqQ[b].set (bandPtr[b][3]->load());
    }
    const float cl = P ("clarity") / 100;
    toneG[0].set (P ("weight") / 100 * 6); toneG[1].set (-cl * 4); toneG[2].set (cl * 3);
    toneG[3].set (P ("presence") / 100 * 5); toneG[4].set (P ("bright") / 100 * 5); toneG[5].set (P ("air") / 100 * 6);

    // DYNAMICS escala o compressor (0 = sem compressão)
    const float x = P ("dynamics") / 100, thr = P ("compThreshold") * x, ratio = 1 + (P ("compRatio") - 1) * x;
    comp.thr = thr; comp.ratio = ratio; comp.knee = 6; comp.setTimes (P ("compAttack") / 1000, P ("compRelease") / 1000, sr);
    compMakeup.set (db2g (-thr * (1 - 1 / ratio) * 0.35f + comp.makeupDb()));

    const float cw = clean ? P ("cleanSat") / 100 : 0;
    cleanWet.set (cw); cleanDry.set (1 - cw); cleanOut.set (db2g (clean ? P ("cleanSatGain") : 0));
    const float s = P ("saturation") / 100;
    satK.set (1 + s * 6); satWet.set (s * 0.6f); satDry.set (1 - s * 0.6f);
    sideGain.set (P ("width") / 100 * 0.35f);

    // BPM: AUTO usa o andamento do projeto (FL Studio informa pelo playhead)
    float bpm = P ("bpm");
    if (P ("bpmAuto") > 0.5f && hostBpm > 20) bpm = (float) hostBpm;
    bpmInUse = bpm;
    const double delaySec = P ("delaySync") > 0.5f ? (60.0 / bpm) * kDivBeats[(size_t) juce::jlimit (0, 6, juce::roundToInt (P ("delayDiv")))] : P ("delayMs") / 1000.0;
    delayTime.set ((float) (std::min (2.9, delaySec) * sr));
    delayFb.set (P ("delayFeedback") / 100); delayWet.set (P ("delayMix") / 100 * 0.5f);

    wantedDecay = P ("reverbDecay");
    preDelay.set (P ("reverbPredelay") / 1000 * (float) sr);
    revToneF.set (1500.0f * std::pow (12.0f, P ("reverbBright") / 100));
    revWet.set (P ("reverbMix") / 100 * 0.6f);

    const float m = P ("modulation") / 100;
    chorusWet.set (m * 0.4f); lfoDepth.set (m * 0.004f * (float) sr);

    const float mm = P ("master") / 100, mt = -18 * mm, mr = 1 + 2 * mm;
    masterComp.thr = mt; masterComp.ratio = mr; masterComp.knee = 8; masterComp.setTimes (0.015f, 0.2f, sr);
    masterMakeup.set (db2g (-mt * (1 - 1 / mr) * 0.3f + masterComp.makeupDb()));
    masterGain.set (db2g (P ("gain"))); outGain.set (db2g (P ("output")));
    ceiling.set (P ("limiterCeiling"));
    const bool byp = P ("bypass") > 0.5f;
    wetGain.set (byp ? 0.0f : 1.0f); bypassGain.set (byp ? 1.0f : 0.0f);
}

void MixAuraEngine::updateFilters (float c)
{
    { const float f = hpfF.step (c); if (changed (lastHpf, f, 0.7071, 0, 0)) hpf.c = design (FType::highpass, sr, f, 0.7071, 0); }
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto t = eqType[b] == 0 ? FType::lowshelf : eqType[b] == 2 ? FType::highshelf : FType::peaking;
        const float f = eqF[b].step (c), q = eqQ[b].step (c), gn = eqG[b].step (c);
        if (changed (lastEq[b], f, q, gn, eqType[b])) eq[b].c = design (t, sr, f, q, gn);
    }
    static const FType tt[] { FType::lowshelf, FType::peaking, FType::peaking, FType::peaking, FType::highshelf, FType::highshelf };
    static const double tf[] { 180, 350, 2500, 4500, 7000, 12000 }, tq[] { 0.7071, 1.2, 1.0, 1.1, 0.7071, 0.7071 };
    for (int i = 0; i < 6; ++i) { const float gn = toneG[i].step (c); if (changed (lastTone[i], tf[i], tq[i], gn, i)) tone[i].c = design (tt[i], sr, tf[i], tq[i], gn); }
    { const float f = revToneF.step (c); if (changed (lastRevTone, f, 0.7071, 0, 0)) revToneL.c = revToneR.c = design (FType::lowpass, sr, f, 0.7071, 0); }
}

/** Lógica que a versão web fazia em tick(): gate, de-esser e supressor de ressonâncias — aqui com precisão de amostra. */
void MixAuraEngine::controlTick (int n)
{
    const float dt = (float) n / (float) sr;
    const bool clean = pClean->load() > 0.5f, gateOn = pGateOn->load() > 0.5f;

    // NOISE GATE — expansor descendente, faixa -24 dB, hold 120 ms
    const float inDb = 10.0f * std::log10 (std::max (gateEnv, 1e-12f));
    const bool hasGate = gateOn || clean;
    const float gateThr = gateOn ? pGateThr->load() : pCleanGate->load();
    if (hasGate)
    {
        if (inDb > gateThr) gateHoldSamples = 0.120f * (float) sr;
        else gateHoldSamples = std::max (0.0f, gateHoldSamples - (float) n);
        gateOpenState = gateHoldSamples > 0;
    }
    else gateOpenState = true;
    const float gTarget = gateOpenState ? 1.0f : db2g (-24);
    const float gTau = ! hasGate ? 0.01f : gateOpenState ? 0.002f : 0.06f;
    gateGain += (gTarget - gateGain) * (1.0f - std::exp (-dt / gTau));

    // DE-ESSER — mede a banda de sibilância e reduz só quando passa do limiar
    const float d = pDeesser->load() / 100, sibDb = 10.0f * std::log10 (std::max (sibEnv, 1e-12f));
    const float red = juce::jlimit (0.0f, d * 12, (sibDb - (-30 + (1 - d) * 10)) * 0.8f);
    deessG.set (-red);
    deessG.step (1.0f - std::exp (-dt / (red > 0 ? 0.002f : 0.04f)));
    meters.deessDb = red;

    // CLEAN — supressor de ressonâncias (alvos atualizados em analyseReso)
    if (! clean) { resoG.set (0); resoDbNow = 0; }
    resoF.step (1.0f - std::exp (-dt / 0.02f));
    resoG.step (1.0f - std::exp (-dt / (resoDbNow > 0 ? 0.01f : 0.08f)));
    resoQ.step (1.0f - std::exp (-dt / 0.05f));
    if (changed (lastReso, resoF.cur, resoQ.cur, resoG.cur, 1)) reso.c = design (FType::peaking, sr, resoF.cur, resoQ.cur, resoG.cur);
    if (changed (lastDeess, 6800, 2.0, deessG.cur, 1)) deess.c = design (FType::peaking, sr, 6800, 2.0, deessG.cur);
    meters.gateOpen = gateOpenState;
}

void MixAuraEngine::analyseReso()
{
    if (pClean->load() < 0.5f) return;
    for (int i = 0; i < resoSize; ++i) resoWork[(size_t) i] = resoRing[(size_t) ((resoPos + i) % resoSize)];
    resoWin.multiplyWithWindowingTable (resoWork.data(), (size_t) resoSize);
    std::fill (resoWork.begin() + resoSize, resoWork.end(), 0.0f);
    resoFft.performFrequencyOnlyForwardTransform (resoWork.data(), true);
    const int bins = resoSize / 2;
    for (int i = 0; i < bins; ++i) resoSmooth[(size_t) i] = 0.7f * resoSmooth[(size_t) i] + 0.3f * (resoWork[(size_t) i] / resoSize); // smoothingTimeConstant 0.7
    const double bw = sr / resoSize;
    const int lo = (int) std::floor (pCleanLow->load() / bw), hi = std::min (bins - 1, (int) std::ceil (pCleanHigh->load() / bw));
    if (hi <= lo) return;
    float mx = -200, sum = 0; int mi = lo;
    for (int i = lo; i <= hi; ++i)
    {
        const float db = g2db (resoSmooth[(size_t) i]);
        sum += db; if (db > mx) { mx = db; mi = i; }
    }
    const float r = pCleanReso->load(), excess = mx - sum / (float) (hi - lo + 1) - (4 + (100 - r) * 0.12f);
    resoDbNow = 0;
    if (mx > -70 && excess > 0)
    {
        resoDbNow = std::min (10.0f, excess * (pCleanDepth->load() / 100));
        resoHzNow = (float) (mi * bw);
        resoF.set (resoHzNow);
    }
    resoG.set (-resoDbNow);
    resoQ.set (2 + r / 100 * 6);
    meters.resoDb = resoDbNow; meters.resoHz = resoHzNow;
}

void MixAuraEngine::process (juce::AudioBuffer<float>& io, double hostBpm)
{
    const int total = io.getNumSamples(), chans = io.getNumChannels();
    readParams (hostBpm);
    if (duckRequest.exchange (false)) { duckPhase = 1; duckPos = 0; }
    const float c = Smooth::coefFor (kTau, sr / kCtrl);
    const float envC = Smooth::coefFor (0.043f / 2, sr), sibC = Smooth::coefFor (0.021f / 2, sr);

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = std::min (maxBlock, total - start);
        auto* m = mono.getWritePointer (0);
        auto* L = stereo.getWritePointer (0); auto* R = stereo.getWritePointer (1);

        // entrada → mono (como o input da versão web, channelCount = 1) + cópia seca para bypass
        for (int i = 0; i < n; ++i)
        {
            float s = 0;
            for (int ch = 0; ch < chans; ++ch) s += io.getReadPointer (ch)[start + i];
            m[i] = chans > 0 ? s / (float) chans : 0.0f;
            dryDlL.push (io.getReadPointer (0)[start + i]);
            dryDlR.push (io.getReadPointer (chans > 1 ? 1 : 0)[start + i]);
            dryBuf.setSample (0, i, dryDlL.read ((float) latency + 1));
            dryBuf.setSample (1, i, dryDlR.read ((float) latency + 1));
        }
        preFifo.push (m, n);

        // ---- Estágio A: gate, filtros, ressonâncias, de-esser, compressor ----
        for (int i = 0; i < n; ++i)
        {
            if (++ctrlCounter >= kCtrl) { ctrlCounter = 0; controlTick (kCtrl); updateFilters (c); }
            float x = m[i];
            inPk = std::max (inPk, std::abs (x));
            gateEnv += (x * x - gateEnv) * envC;
            x *= gateGain;
            x = hpf.process (x);
            for (auto& f : eq) x = f.process (x);
            for (auto& f : tone) x = f.process (x);
            x = reso.process (x);
            const float sb = sibBand.process (x); sibEnv += (sb * sb - sibEnv) * sibC;
            x = deess.process (x);
            // análise pós-EQ (espectro da interface + ressonâncias)
            resoRing[(size_t) resoPos] = x; resoPos = (resoPos + 1) % resoSize;
            if (--resoHop <= 0) { resoHop = std::max (256, (int) (sr / 60.0)); analyseReso(); }
            m[i] = x;
        }
        postFifo.push (m, n);
        for (int i = 0; i < n; ++i)
        {
            const float g = comp.gainFor (std::abs (m[i])) * compMakeup.step (c / kCtrl);
            m[i] *= g;
        }

        // ---- Estágio B: saturação CLEAN + SATURATION com oversampling 4x ----
        {
            juce::dsp::AudioBlock<float> blk (mono.getArrayOfWritePointers(), 1, (size_t) n);
            auto up = osSat->processSamplesUp (blk);
            auto* u = up.getChannelPointer (0);
            const int un = (int) up.getNumSamples();
            const float cu = c / (kCtrl * 4.0f);
            static const float n16 = std::tanh (1.6f);
            for (int i = 0; i < un; ++i)
            {
                const float x = u[i];
                const float cwv = cleanWet.step (cu), cdv = cleanDry.step (cu);
                float y = (cwv > 1e-5f ? cdv * x + cwv * std::tanh (1.6f * juce::jlimit (-1.0f, 1.0f, x)) / n16 : cdv * x) * cleanOut.step (cu);
                const float k = satK.step (cu), sw = satWet.step (cu), sd = satDry.step (cu);
                if (sw > 1e-5f)
                {
                    if (std::abs (k - satNormK) > 1e-4f) { satNormK = k; satNorm = std::tanh (k); }
                    y = sd * y + sw * std::tanh (k * juce::jlimit (-1.0f, 1.0f, y)) / satNorm;
                }
                else y *= sd;
                u[i] = y;
            }
            osSat->processSamplesDown (blk);
        }

        // ---- Estágio C: Width, Delay, Modulation e envio do Reverb ----
        auto* rL = revBuf.getWritePointer (0); auto* rR = revBuf.getWritePointer (1);
        const double lfoInc = juce::MathConstants<double>::twoPi * 0.7 / sr;
        for (int i = 0; i < n; ++i)
        {
            const float cs = c / kCtrl, x = m[i];
            sideDl.push (x);
            const float side = sideDl.read ((float) (0.011 * sr)) * sideGain.step (cs);
            const float dOut = delayDl.read (delayTime.step (cs));
            delayDl.push (x + delayLp.process (dOut) * delayFb.step (cs));
            chorusDl.push (x);
            const float cd = (float) (0.016 * sr) + (float) std::sin (lfoPhase) * lfoDepth.step (cs);
            lfoPhase += lfoInc; if (lfoPhase > juce::MathConstants<double>::twoPi) lfoPhase -= juce::MathConstants<double>::twoPi;
            const float fx = dOut * delayWet.step (cs) + chorusDl.read (cd) * chorusWet.step (cs);
            L[i] = x + side + fx;
            R[i] = x - side + fx;
            preDl.push (x);
            rL[i] = rR[i] = preDl.read (std::max (1.0f, preDelay.step (cs)));
        }
        {
            juce::dsp::AudioBlock<float> rb (revBuf.getArrayOfWritePointers(), 2, (size_t) n);
            if (revWet.cur > 1e-4f || revWet.target > 1e-4f) reverb.process (juce::dsp::ProcessContextReplacing<float> (rb));
            else rb.clear();
        }
        for (int i = 0; i < n; ++i)
        {
            const float w = revWet.step (c / kCtrl);
            L[i] += revToneL.process (rL[i]) * w;
            R[i] += revToneR.process (rR[i]) * w;
        }

        // ---- Estágio D: Master → Gain → Output → segurança (duck) → Limiter ----
        for (int i = 0; i < n; ++i)
        {
            const float cs = c / kCtrl;
            const float mg = masterComp.gainFor (std::max (std::abs (L[i]), std::abs (R[i]))) * masterMakeup.step (cs);
            if (duckPhase == 1) { safety = std::max (0.0f, safety - 1.0f / (0.03f * (float) sr)); if (safety <= 0) { duckPhase = 2; duckPos = 0; } }
            else if (duckPhase == 2) { if ((duckPos += 1) > 0.03f * sr) duckPhase = 3; }
            else if (duckPhase == 3) { safety += (1 - safety) * Smooth::coefFor (0.12f, sr); if (safety > 0.999f) { safety = 1; duckPhase = 0; } }
            const float g = mg * masterGain.step (cs) * outGain.step (cs) * safety * wetGain.step (cs);
            float l = L[i] * g, r = R[i] * g;
            const float thr = db2g (ceiling.step (cs) - 0.5f);
            const float pk = std::max (std::abs (l), std::abs (r));
            const float target = pk > thr ? g2db (thr) - g2db (pk) : 0.0f;
            limGr += (target - limGr) * (target < limGr ? limAtt : limRel);
            const float lg = db2g (limGr);
            limDlL.push (l); limDlR.push (r);
            L[i] = limDlL.read ((float) limLook + 1) * lg; R[i] = limDlR.read ((float) limLook + 1) * lg;
        }
        meters.limiterDb = limGr;

        // ---- Clipper final com oversampling 4x (barreira de true-peak) ----
        {
            juce::dsp::AudioBlock<float> sb (stereo.getArrayOfWritePointers(), 2, (size_t) n);
            auto up = osClip->processSamplesUp (sb);
            const float cl = db2g (ceiling.cur);
            for (size_t ch = 0; ch < 2; ++ch)
            {
                auto* u = up.getChannelPointer (ch);
                for (size_t i = 0; i < up.getNumSamples(); ++i) u[i] = juce::jlimit (-cl, cl, u[i]);
            }
            osClip->processSamplesDown (sb);
            // barreira final: o filtro de downsampling pode criar overshoot — trava no teto
            for (int i = 0; i < n; ++i) { L[i] = juce::jlimit (-cl, cl, L[i]); R[i] = juce::jlimit (-cl, cl, R[i]); }
        }

        // ---- Saída + bypass suave (sinal original alinhado pela latência) ----
        for (int i = 0; i < n; ++i)
        {
            const float b = bypassGain.step (c / kCtrl);
            const float l = L[i] + dryBuf.getSample (0, i) * b, r = R[i] + dryBuf.getSample (1, i) * b;
            outPk = std::max (outPk, std::max (std::abs (l), std::abs (r)));
            outSq += 0.5 * (l * l + r * r);
            if (chans > 1) { io.setSample (0, start + i, l); io.setSample (1, start + i, r); for (int ch = 2; ch < chans; ++ch) io.setSample (ch, start + i, 0); }
            else if (chans == 1) io.setSample (0, start + i, 0.5f * (l + r));
        }
        meterN += n;
        for (auto& f : eq) f.snapDenormals();
        for (auto& f : tone) f.snapDenormals();
        hpf.snapDenormals(); reso.snapDenormals(); deess.snapDenormals(); sibBand.snapDenormals(); delayLp.snapDenormals(); revToneL.snapDenormals(); revToneR.snapDenormals();
    }

    // medidores ~ a cada 20 ms
    if (meterN >= (int) (sr * 0.02))
    {
        meters.inPeakDb = g2db (inPk);
        const float od = g2db (outPk);
        meters.outPeakDb = od; meters.outRms = (float) std::sqrt (outSq / meterN);
        meters.clipped = od > -0.05f;
        inPk = outPk = 0; outSq = 0; meterN = 0;
    }
}

void MixAuraEngine::responseDb (const std::vector<double>& freqs, std::vector<double>& out) const
{
    out.assign (freqs.size(), 0.0);
    std::vector<Coeffs> cs;
    cs.push_back (design (FType::highpass, sr, P ("clean") > 0.5f ? P ("cleanHpf") : 20.0f, 0.7071, 0));
    for (int b = 0; b < kNumBands; ++b)
    {
        const int t = juce::roundToInt (bandPtr[b][0]->load());
        cs.push_back (design (t == 0 ? FType::lowshelf : t == 2 ? FType::highshelf : FType::peaking, sr, bandPtr[b][1]->load(), bandPtr[b][3]->load(), bandPtr[b][2]->load()));
    }
    const float cl = P ("clarity") / 100;
    const double tg[] { P ("weight") / 100.0 * 6, -cl * 4.0, cl * 3.0, P ("presence") / 100.0 * 5, P ("bright") / 100.0 * 5, P ("air") / 100.0 * 6 };
    static const FType tt[] { FType::lowshelf, FType::peaking, FType::peaking, FType::peaking, FType::highshelf, FType::highshelf };
    static const double tf[] { 180, 350, 2500, 4500, 7000, 12000 }, tq[] { 0.7071, 1.2, 1.0, 1.1, 0.7071, 0.7071 };
    for (int i = 0; i < 6; ++i) cs.push_back (design (tt[i], sr, tf[i], tq[i], tg[i]));
    for (size_t i = 0; i < freqs.size(); ++i)
        for (auto& k : cs) out[i] += magnitudeDb (k, freqs[i], sr);
}
} // namespace mixaura
