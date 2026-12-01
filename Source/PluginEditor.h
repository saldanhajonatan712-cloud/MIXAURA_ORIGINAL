#pragma once
#include "PluginProcessor.h"
#include "gui/Theme.h"
#include "gui/DragonHero.h"
#include "gui/Panels.h"
#include "gui/EqView.h"

/** Conteúdo completo do MIX AURA (mesma ordem da versão web), dentro de uma área rolável. */
class MixAuraContent : public juce::Component
{
public:
    explicit MixAuraContent (MixAuraProcessor&);
    int layoutFor (int width);
    void paint (juce::Graphics&) override;
    void resized() override { layoutFor (getWidth()); }

    MixAuraProcessor& proc;
    mixaura::ui::MixButton power { "ON", mixaura::ui::MixButton::power }, gear { "AJUSTES", mixaura::ui::MixButton::ghost },
        resetBtn { "ZERAR", mixaura::ui::MixButton::ghost }, info { "AJUDA", mixaura::ui::MixButton::ghost };
    mixaura::ui::MixButton magicBtn { juce::String::fromUTF8 ("MÁGICA"), mixaura::ui::MixButton::fire }, cleanBtn { "CLEAN", mixaura::ui::MixButton::clean };
    juce::TextButton licenseButton { "LICENÇA" };
    mixaura::ui::DragonHero hero;
    mixaura::ui::VocalPanel vocal;
    mixaura::ui::GlobalPanel global;
    mixaura::ui::EqPanel eq;
    mixaura::ui::AssistantPanel assistant;
    mixaura::ui::LookPanel lookPanel;
    mixaura::ui::DetailPanel detail;
    bool showInfo = false, showDetail = false;
    juce::Rectangle<int> header, infoArea, vocalBox, globalBox, eqBox, asstBox, lookBox, detailBox, footer;
};

class MixAuraEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MixAuraEditor (MixAuraProcessor&);
    ~MixAuraEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void lookChanged();
    void showLicenseActivation();
    MixAuraProcessor& proc;
    mixaura::ui::MixLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    MixAuraContent content;
    juce::Viewport viewport;
    std::unique_ptr<juce::ParameterAttachment> bypassAtt, cleanAtt;
    int lastToast = 0; double toastUntil = 0; juce::String toastText;
};
