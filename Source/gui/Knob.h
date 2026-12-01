#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace mixaura::ui
{
/**
 * Knob metálico dourado — mesmo comportamento da versão web:
 * arraste vertical (Shift = fino), roda do mouse, setas do teclado, duplo clique = valor inicial.
 * Ligado a um parâmetro do plugin (automação/gestos do host) ou livre (callback).
 */
class Knob : public juce::Component, public juce::SettableTooltipClient
{
public:
    Knob (const juce::String& label, int knobSize = 56);
    void bind (juce::RangedAudioParameter* p);                  // liga a um parâmetro (pode ser trocado em tempo real)
    void setFree (float min, float max, float def, float step, std::function<void (float)> onChange);
    void setValueFree (float v) { value = v; repaint(); }
    void setFormatter (std::function<juce::String (float)> f) { format = std::move (f); repaint(); }
    void setLabel (const juce::String& l) { label = l; repaint(); }
    float getValue() const { return value; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void set (float v, bool gesture);
    void begin(); void end();
    juce::String label;
    int size;
    float value = 0, min = 0, max = 1, def = 0, step = 0.01f;
    float dragStartValue = 0; int dragStartY = 0; bool dragging = false;
    std::function<juce::String (float)> format;
    std::function<void (float)> freeChange;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::RangedAudioParameter* param = nullptr;
};
} // namespace mixaura::ui
