#pragma once
#include "Knob.h"

class MixAuraProcessor;

namespace mixaura::ui
{
/** PARAMETRIC EQ • SPECTRUM ANALYZER — curva dourada real + espectro pós-EQ + 6 pontos arrastáveis. */
class EqGraph : public juce::Component
{
public:
    explicit EqGraph (MixAuraProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::function<void (int)> onSelect;
    int selected = 3;
private:
    juce::Rectangle<float> plot() const;
    juce::Point<float> bandPos (int b) const;
    MixAuraProcessor& proc;
    int dragging = -1;
    std::array<float, 96> bars {};
};

class EqPanel : public juce::Component, private juce::Timer
{
public:
    explicit EqPanel (MixAuraProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void select (int b);
private:
    void timerCallback() override { graph.repaint(); typeLabel.repaint(); }
    MixAuraProcessor& proc;
    EqGraph graph;
    juce::OwnedArray<MixButton> bandBtns;
    juce::Label typeLabel;
    MixButton typeBtn { "TIPO", MixButton::chip };
    Knob freq { "FREQ", 48 }, gain { "GAIN", 48 }, q { "Q", 48 };
};
} // namespace mixaura::ui
