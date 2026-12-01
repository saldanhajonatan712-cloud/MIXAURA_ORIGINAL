// Teste offline do motor MIX AURA (sem DAW): processa voz sintética com todos os presets
// e verifica NaN/Inf, teto do limiter, latência e resposta ao bypass.
// Compilar: cmake -DMIXAURA_BUILD_TESTS=ON ... && cmake --build build --target MixAuraTests
#include "../Source/PluginProcessor.h"
#include <iostream>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    MixAuraProcessor p;
    const double sr = 48000; const int block = 256;
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);
    std::cout << "Latencia: " << p.getLatencySamples() << " amostras\n";

    juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
    juce::Random rnd (1);
    double phase = 0; int failures = 0;
    const auto& presets = mixaura::factoryPresets();
    for (float level : { 0.45f, 0.12f })
    for (int pi = 0; pi < (int) presets.size(); ++pi)
    {
        p.loadPreset (pi);
        auto* cl = p.state.getParameter ("clean"); cl->setValueNotifyingHost (pi % 2 ? 1.0f : 0.0f);
        float peak = 0; bool bad = false; long atCeil = 0, total = 0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int blocks = (int) (sr * 2 / block);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                // "voz": fundamental 180 Hz + harmônicos + sibilância em rajadas, nível alto (-3 dBFS)
                phase += 180.0 / sr;
                float v = 0;
                for (int h = 1; h <= 12; ++h) v += (float) std::sin (juce::MathConstants<double>::twoPi * phase * h) / (float) h;
                v *= level;
                if ((b / 40) % 3 == 0) v += (rnd.nextFloat() * 2 - 1) * 0.15f;
                buf.setSample (0, i, v); buf.setSample (1, i, v);
            }
            if (b % 50 == 0) p.engine.rebuildReverbIfNeeded();
            p.processBlock (buf, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                {
                    const float s = buf.getSample (ch, i);
                    if (! std::isfinite (s)) bad = true;
                    if (b > 20) { peak = std::max (peak, std::abs (s)); ++total; if (juce::Decibels::gainToDecibels (std::abs (s)) > p.state.getRawParameterValue ("limiterCeiling")->load() - 0.05f) ++atCeil; }
                }
        }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const float ceilDb = p.state.getRawParameterValue ("limiterCeiling")->load();
        const float peakDb = juce::Decibels::gainToDecibels (peak);
        const bool ok = ! bad && peakDb <= ceilDb + 0.3f && peakDb > -40;
        if (! ok) ++failures;
        std::cout << (ok ? "OK   " : "FALHA ") << presets[(size_t) pi].name << "  pico " << juce::String (peakDb, 2) << " dB (teto " << ceilDb
                  << ")  no teto: " << juce::String (100.0 * atCeil / std::max (1L, total), 2) << "%  entrada " << juce::String (juce::Decibels::gainToDecibels (level * 1.6f), 1) << " dBFS  CPU " << juce::String (ms / 2000.0 * 100.0, 2) << "% de tempo real\n";
    }
    // bypass deve devolver o sinal original (atrasado pela latência)
    p.state.getParameter ("bypass")->setValueNotifyingHost (1.0f);
    for (int b = 0; b < 100; ++b) { for (int i = 0; i < block; ++i) { buf.setSample (0, i, 0.25f); buf.setSample (1, i, 0.25f); } p.processBlock (buf, midi); }
    const bool bypassOk = std::abs (buf.getSample (0, block - 1) - 0.25f) < 0.01f;
    std::cout << (bypassOk ? "OK   " : "FALHA ") << "bypass\n";
    if (! bypassOk) ++failures;
    // estado salvo / restaurado
    juce::MemoryBlock mb; p.getStateInformation (mb); p.setStateInformation (mb.getData(), (int) mb.getSize());
    std::cout << "Estado: " << mb.getSize() << " bytes\n";
    std::cout << (failures ? "TESTES FALHARAM: " + juce::String (failures) : juce::String ("TODOS OS TESTES PASSARAM")) << "\n";
    return failures ? 1 : 0;
}
