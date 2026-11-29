// Gera capturas da interface do plugin (sem DAW) para conferência visual.
// Uso: MixAuraSnapshot <pasta-de-saida>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (argc > 1 ? argv[1] : "/tmp");
    MixAuraProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 256);
    p.prepareToPlay (48000, 256);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setVisible (true);
    auto shoot = [&] (const juce::String& name, int frames)
    {
        // processa áudio e deixa as animações rodarem alguns quadros
        juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi; double ph = 0;
        for (int f = 0; f < frames; ++f)
        {
            for (int b = 0; b < 8; ++b)
            {
                for (int i = 0; i < 256; ++i) { ph += 200.0 / 48000; float v = 0; for (int h = 1; h < 10; ++h) v += (float) std::sin (6.2831853 * ph * h) / h; buf.setSample (0, i, v * 0.3f); buf.setSample (1, i, v * 0.3f); }
                p.processBlock (buf, midi);
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }
        juce::Viewport* vp = nullptr; for (auto* c : ed->getChildren()) if (auto* v = dynamic_cast<juce::Viewport*> (c)) vp = v;
        juce::Component* content = vp ? vp->getViewedComponent() : ed.get();
        auto img = content->createComponentSnapshot (content->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png"));
        os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
    };
    shoot ("ui-padrao", 60);
    p.look.color = mixaura::DragonColor::blue; p.look.iceBreath = true; p.look.wings = 1;
    if (p.onLookChanged) p.onLookChanged();
    shoot ("ui-azul-gelo", 40);
    return 0;
}
