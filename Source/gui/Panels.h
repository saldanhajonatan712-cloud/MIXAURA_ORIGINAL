#pragma once
#include "Knob.h"
#include "EqView.h"

class MixAuraProcessor;

namespace mixaura::ui
{
/** Knob ligado a um parâmetro pelo ID (com formatação igual à da versão web). */
std::unique_ptr<Knob> makeKnob (MixAuraProcessor&, const char* id, const juce::String& label, int size = 56);

/** Olho do dragão: mesmo comando do botão MÁGICA. */
class MagicEye : public juce::Component, private juce::Timer
{
public:
    explicit MagicEye (MixAuraProcessor& p) : proc (p) { startTimerHz (30); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    void timerCallback() override { phase += 1.0f / 30.0f; repaint(); }
    MixAuraProcessor& proc; float phase = 0;
};

class VocalPanel : public juce::Component, private juce::Timer
{
public:
    explicit VocalPanel (MixAuraProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    MixAuraProcessor& proc;
    std::vector<std::unique_ptr<Knob>> left, right;
    std::unique_ptr<Knob> timeSync, timeFree;
    MagicEye eye;
    bool lastSync = true;
};

class GlobalPanel : public juce::Component, private juce::Timer
{
public:
    explicit GlobalPanel (MixAuraProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    void refreshPresetBox();
    MixAuraProcessor& proc;
    MixButton down { "-", MixButton::icon }, up { "+", MixButton::icon }, autoBtn { "AUTO", MixButton::chip };
    MixButton syncBtn { "ON", MixButton::chip }, saveBtn { "SALVAR", MixButton::ghost }, loadBtn { "CARREGAR", MixButton::ghost };
    juce::ComboBox presetBox;
    std::unique_ptr<juce::FileChooser> chooser;
    float inDb = -90, outDb = -90, hold = -90; double holdT = 0;
    juce::Rectangle<int> bpmBox, segArea, outArea, statusArea, vibeArea, syncArea;
};

class DetailPanel : public juce::Component
{
public:
    explicit DetailPanel (MixAuraProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    struct Box { juce::String title; std::vector<Knob*> knobs; MixButton* toggle = nullptr; juce::Rectangle<int> area; };
    MixAuraProcessor& proc;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::unique_ptr<Knob> intensity;
    MixButton cleanToggle { "OFF", MixButton::chip }, gateToggle { "OFF", MixButton::chip };
    std::vector<Box> boxes;
    std::unique_ptr<juce::ParameterAttachment> cleanAtt, gateAtt;
};

class AssistantPanel : public juce::Component
{
public:
    explicit AssistantPanel (MixAuraProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void send (const juce::String&);
    struct Msg { bool ai; juce::String text; juce::StringArray steps; std::shared_ptr<AssistantPlan> plan; bool resolved = false; };
    void rebuild();
    MixAuraProcessor& proc;
    std::vector<Msg> msgs;
    juce::Viewport view; juce::Component log;
    juce::OwnedArray<juce::Component> logItems;
    juce::OwnedArray<MixButton> examples;
    juce::TextEditor input; MixButton sendBtn { "ENVIAR", MixButton::ghost };
};

class LookPanel : public juce::Component
{
public:
    explicit LookPanel (MixAuraProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void refresh();
private:
    MixAuraProcessor& proc;
    juce::OwnedArray<MixButton> colors;
    MixButton fireBtn { "FOGO", MixButton::tab }, iceBtn { "GELO", MixButton::tab };
    MixButton calm { "Asas suaves", MixButton::tab }, flap { "Bater asas", MixButton::tab }, still { "Asas paradas", MixButton::tab }, tail { "Rabo ON", MixButton::tab };
    juce::Rectangle<int> lbl1, lbl2, lbl3;
};
} // namespace mixaura::ui
