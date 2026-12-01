// Gera capturas da interface do plugin (sem DAW) para conferência visual.
// Uso: MixAuraSnapshot <pasta-de-saida>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

namespace
{
bool hasVisibleUiPixels (const juce::Image& image, const juce::String& name)
{
    if (! image.isValid())
    {
        std::cerr << "FALHA: captura inválida: " << name << "\n";
        return false;
    }

    juce::Image::BitmapData pixels (image, juce::Image::BitmapData::readOnly);
    int litSamples = 0;
    for (int y = 0; y < pixels.height; y += 4)
        for (int x = 0; x < pixels.width; x += 4)
        {
            const auto c = pixels.getPixelColour (x, y);
            if (c.getFloatRed() + c.getFloatGreen() + c.getFloatBlue() > 0.24f)
                ++litSamples;
        }

    // Um componente vazio/preto não pode passar apenas por ter um PNG válido.
    if (litSamples < 100)
    {
        std::cerr << "FALHA: captura preta/vazia (" << litSamples << " amostras visíveis): " << name << "\n";
        return false;
    }
    std::cout << "OK: captura renderizada " << name << " (" << litSamples << " amostras visíveis)\n";
    return true;
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (argc > 1 ? argv[1] : juce::File::getSpecialLocation (juce::File::tempDirectory).getFullPathName());
    const auto directoryResult = out.createDirectory();
    if (! directoryResult.wasOk() && ! out.isDirectory())
    {
        std::cerr << "FALHA: não foi possível criar a pasta de capturas: " << out.getFullPathName() << "\n";
        return 1;
    }

    MixAuraProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 256);
    p.prepareToPlay (48000, 256);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    if (ed == nullptr)
    {
        std::cerr << "FALHA: createEditor() retornou nullptr\n";
        return 1;
    }
    ed->setVisible (true);

    juce::Viewport* vp = nullptr;
    for (auto* c : ed->getChildren())
        if (auto* v = dynamic_cast<juce::Viewport*> (c)) vp = v;
    auto* content = vp != nullptr ? vp->getViewedComponent() : nullptr;
    if (content == nullptr || content->getNumChildComponents() < 10)
    {
        std::cerr << "FALHA: editor/viewport sem o conteúdo e os componentes esperados\n";
        return 1;
    }

    // Verifica que a interface e o motor expõem os parâmetros que conduzem os controles.
    const char* requiredParameters[] { "clarity", "presence", "weight", "bright", "air", "dynamics", "deesser",
                                       "width", "delayMix", "delayDiv", "delayMs", "reverbMix", "reverbDecay",
                                       "magicIntensity", "output", "clean", "bypass" };
    for (const auto* id : requiredParameters)
        if (p.state.getParameter (id) == nullptr)
        {
            std::cerr << "FALHA: parâmetro necessário ausente: " << id << "\n";
            return 1;
        }
    if (mixaura::factoryPresets().size() != 30)
    {
        std::cerr << "FALHA: esperado 30 presets de fábrica; encontrados " << mixaura::factoryPresets().size() << "\n";
        return 1;
    }

    auto shoot = [&] (const juce::String& name, int frames)
    {
        // Processa áudio sintético para alimentar analisador/medidores e deixa as animações rodarem.
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        double phase = 0;
        for (int f = 0; f < frames; ++f)
        {
            for (int b = 0; b < 8; ++b)
            {
                for (int i = 0; i < 256; ++i)
                {
                    phase += 200.0 / 48000;
                    float v = 0;
                    for (int h = 1; h < 10; ++h)
                        v += (float) std::sin (6.2831853 * phase * h) / (float) h;
                    buf.setSample (0, i, v * 0.3f);
                    buf.setSample (1, i, v * 0.3f);
                }
                p.processBlock (buf, midi);
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }

        auto image = content->createComponentSnapshot (content->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream stream (out.getChildFile (name + ".png"));
        if (! stream.openedOk())
        {
            std::cerr << "FALHA: não foi possível gravar captura: " << name << "\n";
            return false;
        }
        stream.setPosition (0);
        stream.truncate();
        if (! png.writeImageToStream (image, stream))
        {
            std::cerr << "FALHA: erro ao gravar captura: " << name << "\n";
            return false;
        }
        return hasVisibleUiPixels (image, name);
    };

    bool ok = shoot ("ui-padrao", 60);
    p.look.color = mixaura::DragonColor::blue;
    p.look.iceBreath = true;
    p.look.wings = 1;
    if (p.onLookChanged) p.onLookChanged();
    ok = shoot ("ui-azul-gelo", 40) && ok;
    ed->setVisible (false);
    return ok ? 0 : 1;
}
