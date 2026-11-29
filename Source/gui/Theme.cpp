#include "Theme.h"
#include "BinaryData.h"

namespace mixaura::ui
{
juce::Colour hsl (float h, float s, float l, float a)
{
    return juce::Colour::fromHSL (std::fmod (h, 360.0f) / 360.0f, s / 100.0f, l / 100.0f, a);
}

// ---- matrizes do CSS (Filter Effects spec) ----
static void hueRotate (float deg, float out[3][3])
{
    const float a = juce::degreesToRadians (deg), c = std::cos (a), s = std::sin (a);
    const float m[3][3] {
        { 0.213f + c * 0.787f - s * 0.213f, 0.715f - c * 0.715f - s * 0.715f, 0.072f - c * 0.072f + s * 0.928f },
        { 0.213f - c * 0.213f + s * 0.143f, 0.715f + c * 0.285f + s * 0.140f, 0.072f - c * 0.072f - s * 0.283f },
        { 0.213f - c * 0.213f - s * 0.787f, 0.715f - c * 0.715f + s * 0.715f, 0.072f + c * 0.928f + s * 0.072f } };
    std::memcpy (out, m, sizeof (m));
}
static void saturate (float v, float out[3][3])
{
    const float m[3][3] {
        { 0.213f + 0.787f * v, 0.715f - 0.715f * v, 0.072f - 0.072f * v },
        { 0.213f - 0.213f * v, 0.715f + 0.285f * v, 0.072f - 0.072f * v },
        { 0.213f - 0.213f * v, 0.715f - 0.715f * v, 0.072f + 0.928f * v } };
    std::memcpy (out, m, sizeof (m));
}
static void mul (const float a[3][3], const float b[3][3], float out[3][3])
{
    float r[3][3];
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    std::memcpy (out, r, sizeof (r));
}

ColorMatrix matrixFor (DragonColor c)
{
    ColorMatrix cm;
    float hue = 0, sat = 1;
    switch (c)
    {
        case DragonColor::red:    return cm;
        case DragonColor::green:  hue = 75;  sat = 1.05f; break;
        case DragonColor::blue:   hue = 185; sat = 1.15f; break;
        case DragonColor::ice:    hue = 170; sat = 0.7f;  cm.bright = 1.08f; break;
        case DragonColor::white:  hue = 170; sat = 0.25f; cm.bright = 1.2f; cm.contrast = 1.05f; break;
        case DragonColor::purple: hue = 245; sat = 1.1f;  break;
        case DragonColor::black:  hue = 0;   sat = 0.45f; cm.bright = 0.92f; cm.contrast = 1.12f; break;
    }
    float h[3][3], s[3][3];
    hueRotate (hue, h); saturate (sat, s);
    mul (s, h, cm.m);     // ordem do CSS: hue-rotate primeiro, depois saturate
    cm.identity = false;
    return cm;
}

juce::Colour ColorMatrix::apply (juce::Colour col) const
{
    if (identity) return col;
    const float r = col.getFloatRed(), g = col.getFloatGreen(), b = col.getFloatBlue();
    float o[3];
    for (int i = 0; i < 3; ++i)
    {
        float v = m[i][0] * r + m[i][1] * g + m[i][2] * b;
        v *= bright;
        v = (v - 0.5f) * contrast + 0.5f;
        o[i] = juce::jlimit (0.0f, 1.0f, v);
    }
    return juce::Colour::fromFloatRGBA (o[0], o[1], o[2], col.getFloatAlpha());
}

void ColorMatrix::applyTo (juce::Image& img) const
{
    if (identity) return;
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < bd.height; ++y)
        for (int x = 0; x < bd.width; ++x)
            bd.setPixelColour (x, y, apply (bd.getPixelColour (x, y)));
}

ColorMatrix& Theme::current() { static ColorMatrix m; return m; }

// ---------------- fontes ----------------
static juce::Typeface::Ptr tf (const void* d, int n) { return juce::Typeface::createSystemTypefaceFor (d, (size_t) n); }
static juce::Typeface::Ptr cinzel() { static auto t = tf (BinaryData::CinzelBold_ttf, BinaryData::CinzelBold_ttfSize); return t; }
static juce::Typeface::Ptr manrope() { static auto t = tf (BinaryData::ManropeSemiBold_ttf, BinaryData::ManropeSemiBold_ttfSize); return t; }
static juce::Typeface::Ptr manropeXB() { static auto t = tf (BinaryData::ManropeExtraBold_ttf, BinaryData::ManropeExtraBold_ttfSize); return t; }
static juce::Typeface::Ptr jbmono() { static auto t = tf (BinaryData::JetBrainsMono_ttf, BinaryData::JetBrainsMono_ttfSize); return t; }

juce::Font Fonts::brand (float h) { return juce::Font (juce::FontOptions (cinzel()).withHeight (h)); }
juce::Font Fonts::sans (float h, bool xb) { return juce::Font (juce::FontOptions (xb ? manropeXB() : manrope()).withHeight (h)); }
juce::Font Fonts::mono (float h) { return juce::Font (juce::FontOptions (jbmono()).withHeight (h)); }

// ---------------- desenho de painéis ----------------
static void flameIcon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    juce::Path p;
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    p.startNewSubPath (x + w * 0.5f, y);
    p.cubicTo (x + w * 0.9f, y + h * 0.35f, x + w, y + h * 0.6f, x + w * 0.5f, y + h);
    p.cubicTo (x, y + h * 0.6f, x + w * 0.15f, y + h * 0.4f, x + w * 0.35f, y + h * 0.25f);
    p.cubicTo (x + w * 0.35f, y + h * 0.45f, x + w * 0.5f, y + h * 0.5f, x + w * 0.5f, y + h * 0.5f);
    p.cubicTo (x + w * 0.45f, y + h * 0.3f, x + w * 0.5f, y + h * 0.1f, x + w * 0.5f, y);
    g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, bool center, bool flame)
{
    juce::ColourGradient bg (Theme::c (22, 20, 8, 0.96f), 0, r.getY(), Theme::c (20, 20, 4, 0.96f), 0, r.getBottom(), false);
    g.setGradientFill (bg); g.fillRoundedRectangle (r, 10);
    g.setColour (Theme::c (22, 100, 45, 0.10f)); g.drawRoundedRectangle (r.expanded (1.5f), 11, 3);
    g.setColour (Theme::border()); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
    g.setColour (Theme::c (42, 80, 60, 0.18f)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 10, r.getRight() - 10);
    if (title.isEmpty()) return;
    auto t = r.withHeight (40);
    juce::ColourGradient tg (Theme::c (20, 60, 12, 0.6f), t.getX(), 0, juce::Colours::transparentBlack, t.getX() + t.getWidth() * 0.6f, 0, false);
    g.setGradientFill (tg); g.fillRoundedRectangle (t.reduced (1), 9);
    g.setColour (Theme::c (32, 60, 30, 0.6f)); g.drawHorizontalLine ((int) t.getBottom(), r.getX() + 1, r.getRight() - 1);
    auto tr = t.reduced (16, 0);
    if (! center && flame) { flameIcon (g, tr.removeFromLeft (16).withSizeKeepingCentre (14, 18), Theme::primary()); tr.removeFromLeft (8); }
    g.setFont (Fonts::brand (17).withExtraKerningFactor (0.14f));
    g.setColour (Theme::c (30, 100, 50, 0.35f));
    g.drawText (title, tr.translated (0, 1), center ? juce::Justification::centred : juce::Justification::centredLeft);
    g.setColour (Theme::c (42, 90, 62));
    g.drawText (title, tr, center ? juce::Justification::centred : juce::Justification::centredLeft);
}

void drawInsetBox (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::ColourGradient bg (Theme::c (20, 25, 3), 0, r.getY(), Theme::c (20, 20, 6), 0, r.getBottom(), false);
    g.setGradientFill (bg); g.fillRoundedRectangle (r, 8);
    g.setColour (juce::Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (r.reduced (1.5f).translated (0, 1), 7, 2);
    g.setColour (Theme::c (32, 50, 24)); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
}

// ---------------- botões ----------------
void MixButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const auto gold = Theme::gold();
    const bool lit = on || getToggleState();
    g.setFont (Fonts::sans (12, true));
    switch (style)
    {
        case ghost:
        case icon:
            g.setColour (over ? Theme::primary() : Theme::c (28, 35, 18));
            g.drawRoundedRectangle (r, 6, 1);
            g.setColour (lit ? Theme::primary() : over ? gold : Theme::fg().withAlpha (0.85f));
            g.setFont (style == icon ? Fonts::sans (16, true) : Fonts::sans (12, true));
            g.drawText (getButtonText(), r, juce::Justification::centred);
            break;
        case chip:
        case tab:
            if (lit)
            {
                if (style == tab) { g.setColour (Theme::c (32, 60, 16)); g.fillRoundedRectangle (r, 5); g.setColour (gold); g.drawRoundedRectangle (r, 5, 1); }
                else
                {
                    g.setColour (Theme::c (30, 100, 50, 0.45f)); g.fillRoundedRectangle (r.expanded (2), 7);
                    juce::ColourGradient cg (Theme::c (40, 90, 55), 0, r.getY(), Theme::c (26, 90, 42), 0, r.getBottom(), false);
                    g.setGradientFill (cg); g.fillRoundedRectangle (r, 5);
                }
            }
            else { g.setColour (over ? gold.withAlpha (0.6f) : Theme::c (32, 50, 28)); g.drawRoundedRectangle (r, 5, 1); }
            g.setColour (lit && style == chip ? Theme::c (20, 80, 8) : gold);
            g.setFont (Fonts::sans (11, true));
            g.drawFittedText (getButtonText(), r.toNearestInt().reduced (4, 0), juce::Justification::centred, 2);
            break;
        case fire:
        {
            if (lit) { g.setColour (Theme::c (24, 100, 50, 0.6f)); g.fillRoundedRectangle (r.expanded (3), 9); }
            juce::ColourGradient fg (lit ? Theme::c (24, 90, 45) : Theme::c (20, 60, 18), 0, r.getY(), lit ? Theme::c (12, 85, 25) : Theme::c (15, 50, 9), 0, r.getBottom(), false);
            g.setGradientFill (fg); g.fillRoundedRectangle (r, 7);
            g.setColour (Theme::c (26, 80, over ? 55 : 40)); g.drawRoundedRectangle (r, 7, 1);
            g.setColour (lit ? Theme::c (48, 100, 85) : gold);
            g.setFont (Fonts::brand (16).withExtraKerningFactor (0.2f));
            g.drawText (getButtonText(), r, juce::Justification::centred);
            break;
        }
        case clean:
            if (lit) { juce::ColourGradient cg (Theme::c (42, 80, 50), 0, r.getY(), Theme::c (30, 80, 35), 0, r.getBottom(), false); g.setGradientFill (cg); }
            else g.setColour (Theme::c (24, 25, 6));
            g.fillRoundedRectangle (r, 7);
            g.setColour (gold.withAlpha (over ? 0.9f : 0.6f)); g.drawRoundedRectangle (r, 7, 1);
            g.setColour (lit ? Theme::c (20, 80, 8) : gold);
            g.setFont (Fonts::brand (16).withExtraKerningFactor (0.2f));
            g.drawText (getButtonText(), r, juce::Justification::centred);
            break;
        case power:
        {
            g.setColour (Theme::c (20, 25, 5)); g.fillRoundedRectangle (r, r.getHeight() / 2);
            g.setColour (Theme::c (32, 50, 26)); g.drawRoundedRectangle (r, r.getHeight() / 2, 1);
            auto led = juce::Rectangle<float> (9, 9).withCentre ({ r.getX() + 16, r.getCentreY() });
            if (lit) { g.setColour (Theme::c (45, 100, 55, 0.5f)); g.fillEllipse (led.expanded (4)); }
            g.setColour (lit ? Theme::c (45, 100, 55) : Theme::c (30, 20, 25)); g.fillEllipse (led);
            g.setColour (gold); g.setFont (Fonts::sans (13, true));
            g.drawText (getButtonText(), r.withTrimmedLeft (24), juce::Justification::centred);
            break;
        }
    }
    if (down) { g.setColour (juce::Colours::black.withAlpha (0.15f)); g.fillRoundedRectangle (r, 6); }
}

// ---------------- LookAndFeel ----------------
MixLookAndFeel::MixLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, hsl (22, 22, 8));
    setColour (juce::PopupMenu::textColourId, hsl (36, 45, 92));
    setColour (juce::PopupMenu::headerTextColourId, hsl (42, 85, 60));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, hsl (26, 100, 40));
    setColour (juce::PopupMenu::highlightedTextColourId, hsl (30, 100, 6));
    setColour (juce::ComboBox::textColourId, hsl (36, 45, 92));
    setColour (juce::ComboBox::arrowColourId, hsl (42, 85, 60));
    setColour (juce::TextEditor::textColourId, hsl (36, 45, 92));
    setColour (juce::TextEditor::highlightColourId, hsl (26, 100, 52, 0.4f));
    setColour (juce::CaretComponent::caretColourId, hsl (42, 85, 60));
    setColour (juce::TooltipWindow::backgroundColourId, hsl (22, 22, 8));
    setColour (juce::TooltipWindow::textColourId, hsl (36, 45, 92));
    setColour (juce::TooltipWindow::outlineColourId, hsl (32, 70, 36));
    setColour (juce::ScrollBar::thumbColourId, hsl (32, 50, 30));
    setColour (juce::AlertWindow::backgroundColourId, hsl (22, 22, 8));
    setColour (juce::AlertWindow::textColourId, hsl (36, 45, 92));
}

juce::Typeface::Ptr MixLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return manrope();
    return juce::LookAndFeel_V4::getTypefaceForFont (f);
}

void MixLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    juce::ColourGradient bg (Theme::c (22, 22, 10), 0, 0, Theme::c (20, 22, 5), 0, (float) h, false);
    g.setGradientFill (bg); g.fillRoundedRectangle (r, 6);
    g.setColour (box.hasKeyboardFocus (true) ? Theme::primary() : Theme::c (32, 65, 38)); g.drawRoundedRectangle (r, 6, 1);
    juce::Path arrow; const float cx = (float) w - 16, cy = (float) h / 2;
    arrow.addTriangle (cx - 5, cy - 2.5f, cx + 5, cy - 2.5f, cx, cy + 3.5f);
    g.setColour (Theme::gold()); g.fillPath (arrow);
}

void MixLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (Theme::c (22, 22, 8));
    g.setColour (Theme::c (32, 70, 36)); g.drawRect (0, 0, w, h);
}

void MixLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (Theme::c (20, 25, 4)); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6);
}
void MixLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& t)
{
    g.setColour (t.hasKeyboardFocus (true) ? Theme::primary() : Theme::c (28, 35, 18));
    g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 6, 1);
}
} // namespace mixaura::ui
