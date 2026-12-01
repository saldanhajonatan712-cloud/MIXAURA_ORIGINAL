#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/MixAuraEngine.h"
#include "params/Params.h"
#include "params/Presets.h"
#include "params/Magic.h"
#include "params/Assistant.h"

class MixAuraProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    MixAuraProcessor();
    ~MixAuraProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }

    // Presets de fábrica expostos como "programas" (aparecem no navegador de presets do FL Studio)
    int getNumPrograms() override { return (int) mixaura::factoryPresets().size(); }
    int getCurrentProgram() override { return presetIdx; }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- API usada pela interface (thread de mensagens) ----
    void loadPreset (int index);
    void resetAll();
    void runMagic();
    void applyAssistant (const mixaura::AssistantPlan&);
    bool saveUserPreset (const juce::File&);
    bool loadUserPreset (const juce::File&);
    static juce::File userPresetFolder();

    struct MagicState { bool on = false, analyzing = false; std::optional<mixaura::ParamSet> base; std::optional<mixaura::VoiceProfile> profile; };
    const MagicState& getMagic() const { return magic; }
    const std::vector<float>& getSpectrumDb() const { return spectrumDb; }   // 2048 bins pós-EQ
    double getSampleRateSafe() const { return getSampleRate() > 0 ? getSampleRate() : 48000.0; }

    juce::AudioProcessorValueTreeState state;
    mixaura::MixAuraEngine engine;
    mixaura::DragonLook look;
    juce::String toast; int toastId = 0;            // mensagens rápidas (como os toasts da versão web)
    int presetIdx = 0;
    std::function<void()> onLookChanged;

private:
    void timerCallback() override;
    void notify (const juce::String& msg) { toast = msg; ++toastId; }
    void estimateBpm();

    MagicState magic;
    mixaura::VoiceAnalyzer analyzer;
    float lastIntensity = 60;
    std::atomic<double> hostBpm { 0 };

    // espectro para a interface
    static constexpr int specOrder = 12, specSize = 1 << specOrder;
    juce::dsp::FFT specFft { specOrder };
    juce::dsp::WindowingFunction<float> specWin { (size_t) specSize, juce::dsp::WindowingFunction<float>::blackman, false };
    std::vector<float> specRing = std::vector<float> ((size_t) specSize, 0.0f), specWork = std::vector<float> ((size_t) specSize * 2, 0.0f), spectrumDb = std::vector<float> ((size_t) specSize / 2, -140.0f);
    std::vector<float> specMag = std::vector<float> ((size_t) specSize / 2, 0.0f);
    int specPos = 0;

    // BPM AUTO sem andamento do host: envelope de ataques + autocorrelação (porta de estimateBpm)
    std::vector<float> env; float envAcc = 0; int envN = 0; float lastRms = 0; double lastBpmCalc = 0;
    std::vector<float> tmp = std::vector<float> (1 << 16);
    float recentInPeak = -90;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixAuraProcessor)
};
