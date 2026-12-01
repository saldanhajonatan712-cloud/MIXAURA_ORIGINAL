#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../params/Assistant.h"

namespace mixaura::ui
{
/** hsl(h s% l% / a) — mesma notação usada no CSS da versão web */
juce::Colour hsl (float h, float s, float l, float a = 1.0f);

/**
 * Filtros de cor dos temas do dragão (equivalentes a hue-rotate/saturate/brightness/contrast do CSS).
 * Aplicados ao plugin inteiro, como o filtro em .plugin[data-theme=...].
 */
struct ColorMatrix
{
    float m[3][3] { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    float bright = 1, contrast = 1;
    bool identity = true;
    juce::Colour apply (juce::Colour) const;
    void applyTo (juce::Image&) const;
};
ColorMatrix matrixFor (DragonColor);

/** Tema ativo (global da interface) */
struct Theme
{
    static ColorMatrix& current();
    static juce::Colour c (juce::Colour raw) { return current().apply (raw); }
    static juce::Colour c (float h, float s, float l, float a = 1.0f) { return current().apply (hsl (h, s, l, a)); }
    static juce::Colour gold() { return c (42, 85, 60); }
    static juce::Colour primary() { return c (26, 100, 52); }
    static juce::Colour fg() { return c (36, 45, 92); }
    static juce::Colour muted() { return c (30, 15, 55); }
    static juce::Colour border() { return c (32, 70, 36, 0.85f); }
};

/** Fontes da identidade visual (Cinzel / Manrope / JetBrains Mono), embutidas no plugin. */
struct Fonts
{
    static juce::Font brand (float h);
    static juce::Font sans (float h, bool extraBold = false);
    static juce::Font mono (float h);
};

/** Painel com título (equivalente a .panel + .panel-title). */
void drawPanel (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title, bool centerTitle, bool flame = true);
void drawInsetBox (juce::Graphics&, juce::Rectangle<float> r);

/** Botões no estilo do Mix Aura: ghost, chip, fire (MÁGICA), clean, power pill. */
class MixButton : public juce::Button
{
public:
    enum Style { ghost, chip, fire, clean, power, icon, tab };
    MixButton (const juce::String& text, Style s) : juce::Button (text), style (s) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    Style style;
    bool on = false;
};

class MixLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MixLookAndFeel();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::sans (14); }
    juce::Font getPopupMenuFont() override { return Fonts::sans (14); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
};
} // namespace mixaura::ui
