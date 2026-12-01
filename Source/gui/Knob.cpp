#include "Knob.h"

namespace mixaura::ui
{
Knob::Knob (const juce::String& l, int s) : label (l), size (s)
{
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    format = [] (float v) { return juce::String (v, 2); };
}

void Knob::bind (juce::RangedAudioParameter* p)
{
    attachment.reset();
    param = p; freeChange = nullptr;
    if (! p) return;
    const auto& r = p->getNormalisableRange();
    min = r.start; max = r.end; step = r.interval > 0 ? r.interval : 0.01f;
    def = r.convertFrom0to1 (p->getDefaultValue());
    if (! format || true) format = [p] (float v) { return p->getText (p->convertTo0to1 (v), 16); };
    attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { value = v; repaint(); });
    attachment->sendInitialUpdate();
}

void Knob::setFree (float mn, float mx, float d, float st, std::function<void (float)> cb)
{
    attachment.reset(); param = nullptr;
    min = mn; max = mx; def = d; step = st; freeChange = std::move (cb);
}

void Knob::begin() { if (attachment) attachment->beginGesture(); }
void Knob::end()   { if (attachment) attachment->endGesture(); }

void Knob::set (float v, bool gesture)
{
    v = juce::jlimit (min, max, std::round (juce::jlimit (min, max, v) / step) * step);
    if (attachment) { if (gesture) attachment->setValueAsPartOfGesture (v); else attachment->setValueAsCompleteGesture (v); }
    else { value = v; if (freeChange) freeChange (v); }
    repaint();
}

void Knob::mouseDown (const juce::MouseEvent& e) { grabKeyboardFocus(); dragStartValue = value; dragStartY = e.getScreenY(); dragging = true; begin(); }
void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float px = e.mods.isShiftDown() ? 800.0f : 160.0f;
    // parâmetros com faixa assimétrica (Hz/ms) arrastam na escala normalizada — mais natural
    if (param)
    {
        const float n0 = param->convertTo0to1 (dragStartValue);
        set (param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n0 + (float) (dragStartY - e.getScreenY()) / px)), true);
    }
    else set (dragStartValue + (float) (dragStartY - e.getScreenY()) / px * (max - min), true);
}
void Knob::mouseUp (const juce::MouseEvent&) { if (dragging) end(); dragging = false; }
void Knob::mouseDoubleClick (const juce::MouseEvent&) { set (def, false); }
void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float dir = (w.deltaY > 0 ? 1.0f : w.deltaY < 0 ? -1.0f : 0.0f) * (w.isReversed ? -1.0f : 1.0f);
    if (dir == 0) return;
    const float inc = step * (e.mods.isShiftDown() ? 1.0f : std::max (1.0f, std::round ((max - min) / step / 100.0f)));
    set (value + dir * inc, false);
}
bool Knob::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::upKey || k == juce::KeyPress::rightKey) { set (value + step, false); return true; }
    if (k == juce::KeyPress::downKey || k == juce::KeyPress::leftKey) { set (value - step, false); return true; }
    return false;
}

void Knob::paint (juce::Graphics& g)
{
    const float s = (float) size, cx = (float) getWidth() / 2, top = 2;
    const auto kb = juce::Rectangle<float> (cx - s / 2, top, s, s);
    const float norm = max > min ? (value - min) / (max - min) : 0;
    const float a0 = juce::degreesToRadians (-135.0f), a1 = juce::degreesToRadians (-135.0f + norm * 270.0f);
    const bool lit = isEnabled() && value != min;
    const float r = s / 2 - 2;

    // trilho e arco dourado
    juce::Path track; track.addCentredArc (kb.getCentreX(), kb.getCentreY(), r, r, 0, a0, juce::degreesToRadians (135.0f), true);
    g.setColour (Theme::c (20, 30, 10)); g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (norm > 0.003f)
    {
        juce::Path arc; arc.addCentredArc (kb.getCentreX(), kb.getCentreY(), r, r, 0, a0, a1, true);
        if (lit)
        {
            g.setColour (Theme::c (28, 100, 55, 0.35f));
            g.strokePath (arc, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setGradientFill (juce::ColourGradient (Theme::c (22, 100, 48), kb.getX(), 0, Theme::c (45, 100, 65), kb.getRight(), 0, false));
        g.strokePath (arc, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // corpo metálico (gradiente cônico aproximado por fatias)
    auto metal = kb.reduced (6);
    g.setColour (juce::Colours::black.withAlpha (0.8f)); g.fillEllipse (metal.translated (0, 4).expanded (1));
    if (lit) { g.setColour (Theme::c (26, 100, 50, 0.3f)); g.fillEllipse (metal.expanded (5)); }
    static const float stops[][3] { { 36, 60, 25 }, { 45, 80, 70 }, { 32, 60, 30 }, { 40, 70, 55 }, { 28, 50, 20 }, { 44, 80, 65 }, { 36, 60, 25 } };
    const int slices = 72;
    for (int i = 0; i < slices; ++i)
    {
        const float t = (float) i / slices * 6.0f; const int k = (int) t; const float f = t - (float) k;
        const auto c0 = Theme::c (stops[k][0], stops[k][1], stops[k][2]), c1 = Theme::c (stops[k + 1][0], stops[k + 1][1], stops[k + 1][2]);
        juce::Path wedge;
        const float st = juce::degreesToRadians (200.0f) + juce::MathConstants<float>::twoPi * (float) i / slices;
        wedge.addPieSegment (metal, st, st + juce::MathConstants<float>::twoPi / slices + 0.02f, 0);
        g.setColour (c0.interpolatedWith (c1, f)); g.fillPath (wedge);
    }
    g.setColour (juce::Colours::black); g.drawEllipse (metal, 1);
    g.setColour (Theme::c (48, 100, 85, 0.5f)); g.drawEllipse (metal.reduced (1).translated (0, 0.5f), 0.8f);

    // face escura com ponteiro
    auto face = metal.reduced (3);
    juce::ColourGradient fg (Theme::c (30, 40, 30), face.getX() + face.getWidth() * 0.38f, face.getY() + face.getHeight() * 0.3f,
                             Theme::c (18, 30, 4), face.getRight(), face.getBottom(), true);
    fg.addColour (0.55, Theme::c (20, 30, 10));
    g.setGradientFill (fg); g.fillEllipse (face);
    g.setColour (Theme::c (26, 100, 50, lit ? 0.5f : 0.3f));
    g.drawEllipse (face.reduced (1).translated (0, 1.5f), lit ? 2.5f : 1.5f);
    const float pl = face.getHeight() * 0.34f;
    auto pointer = juce::Rectangle<float> (-1.5f, -face.getHeight() / 2 + 3, 3, pl);
    const auto xf = juce::AffineTransform::rotation (a1).translated (face.getCentreX(), face.getCentreY());
    juce::Path pp; pp.addRoundedRectangle (pointer, 1.5f);
    g.setColour (Theme::c (36, 100, 55, 0.6f)); g.strokePath (pp, juce::PathStrokeType (2.5f), xf);
    g.setGradientFill (juce::ColourGradient (Theme::c (50, 100, 80), face.getCentreX(), face.getY(), Theme::c (32, 100, 55), face.getCentreX(), face.getCentreY(), false));
    g.fillPath (pp, xf);

    // rótulo e valor
    auto txt = getLocalBounds().toFloat().withTrimmedTop (top + s + 3);
    g.setColour (Theme::c (36, 45, 92)); g.setFont (Fonts::sans (11, true).withExtraKerningFactor (0.08f));
    g.drawText (label, txt.removeFromTop (14), juce::Justification::centred);
    g.setColour (Theme::gold()); g.setFont (Fonts::sans (11.5f, true));
    g.drawText (format ? format (value) : juce::String (value), txt.removeFromTop (14), juce::Justification::centred);
    if (hasKeyboardFocus (false)) { g.setColour (Theme::primary().withAlpha (0.7f)); g.drawEllipse (kb.reduced (1), 1.5f); }
}
} // namespace mixaura::ui
