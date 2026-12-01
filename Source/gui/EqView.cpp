#include "EqView.h"
#include "../PluginProcessor.h"

namespace mixaura::ui
{
static constexpr float kRange = 18;
static float xOf (float f) { return std::log (f / 20.0f) / std::log (1000.0f); }
static float fOf (float x) { return 20.0f * std::pow (1000.0f, x); }

EqGraph::EqGraph (MixAuraProcessor& p) : proc (p) {}

juce::Rectangle<float> EqGraph::plot() const { return getLocalBounds().toFloat().reduced (1).withTrimmedBottom (16); }

juce::Point<float> EqGraph::bandPos (int b) const
{
    auto r = plot();
    const float f = proc.state.getRawParameterValue (eqId (b, "Freq"))->load(), g = proc.state.getRawParameterValue (eqId (b, "Gain"))->load();
    return { r.getX() + xOf (f) * r.getWidth(), r.getCentreY() - (g / kRange) * r.getHeight() / 2 };
}

void EqGraph::paint (juce::Graphics& g)
{
    auto r = plot();
    g.setColour (Theme::c (24, 30, 4)); g.fillRoundedRectangle (r, 6);
    g.setColour (Theme::c (28, 35, 18)); g.drawRoundedRectangle (r, 6, 1);
    g.setColour (Theme::c (38, 60, 50, 0.08f));
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f }) g.drawVerticalLine ((int) (r.getX() + xOf (f) * r.getWidth()), r.getY(), r.getBottom());
    for (float d : { -12.f, -6.f, 0.f, 6.f, 12.f }) g.drawHorizontalLine ((int) (r.getCentreY() - d / kRange * r.getHeight() / 2), r.getX(), r.getRight());

    // espectro real pós-EQ (barras)
    const auto& spec = proc.getSpectrumDb();
    const double bw = proc.getSampleRateSafe() / (double) (spec.size() * 2);
    const float bwPx = r.getWidth() / (float) bars.size();
    juce::ColourGradient grad (Theme::c (30, 100, 45, 0.9f), 0, r.getBottom(), Theme::c (45, 100, 70, 0.6f), 0, r.getY(), false);
    g.setGradientFill (grad);
    for (size_t i = 0; i < bars.size(); ++i)
    {
        const float f0 = fOf ((float) i / bars.size()), f1 = fOf ((float) (i + 1) / bars.size());
        float m = -140;
        for (int k = (int) std::floor (f0 / bw); k <= (int) std::ceil (f1 / bw) && k < (int) spec.size(); ++k) m = std::max (m, spec[(size_t) k]);
        const float v = juce::jlimit (0.0f, 1.0f, (m + 90) / 80);
        bars[i] = v > bars[i] ? v : bars[i] * 0.9f;
        if (bars[i] > 0.01f) g.fillRect (r.getX() + i * bwPx + 1, r.getBottom() - bars[i] * r.getHeight(), bwPx - 2, bars[i] * r.getHeight());
    }

    // curva dourada (HPF + EQ + tom) — vem dos coeficientes reais do motor
    static std::vector<double> freqs;
    if (freqs.empty()) for (int i = 0; i < 256; ++i) freqs.push_back (20.0 * std::pow (1000.0, i / 255.0));
    std::vector<double> resp;
    proc.engine.responseDb (freqs, resp);
    juce::Path curve;
    for (int i = 0; i < 256; ++i)
    {
        const float x = r.getX() + (float) i / 255 * r.getWidth();
        const float y = r.getCentreY() - (float) (juce::jlimit (-18.0, 18.0, resp[(size_t) i]) / kRange) * r.getHeight() / 2;
        i ? curve.lineTo (x, y) : curve.startNewSubPath (x, y);
    }
    g.setColour (Theme::c (35, 100, 55, 0.35f)); g.strokePath (curve, juce::PathStrokeType (7));
    g.setColour (Theme::c (42, 95, 62)); g.strokePath (curve, juce::PathStrokeType (2.2f));

    // escala
    g.setFont (Fonts::sans (10, true)); g.setColour (Theme::fg().withAlpha (0.7f));
    const char* dbs[] { "+18", "+12", "+6", "0", "-6", "-12", "-18" };
    for (int i = 0; i < 7; ++i) g.drawText (dbs[i], juce::Rectangle<float> (r.getX() + 4, r.getY() + 2 + i * (r.getHeight() - 16) / 6, 30, 12), juce::Justification::left);
    g.setFont (Fonts::mono (10)); g.setColour (Theme::muted());
    const char* fl[] { "20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k" };
    for (int i = 0; i < 10; ++i)
        g.drawText (fl[i], juce::Rectangle<float> (r.getX() + 4 + i * (r.getWidth() - 30) / 9, r.getBottom() + 2, 26, 13), juce::Justification::centred);

    // pontos das bandas
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto c = bandPos (b);
        const bool sel = b == selected;
        g.setColour (sel ? Theme::c (40, 100, 60, 0.6f) : Theme::c (35, 100, 50, 0.4f)); g.fillEllipse (juce::Rectangle<float> (sel ? 30.f : 24.f, sel ? 30.f : 24.f).withCentre (c));
        g.setColour (sel ? Theme::c (45, 100, 70) : Theme::gold()); g.fillEllipse (juce::Rectangle<float> (20, 20).withCentre (c));
        g.setColour (Theme::c (30, 100, 5)); g.setFont (Fonts::sans (11, true));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (20, 20).withCentre (c), juce::Justification::centred);
    }
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    dragging = -1;
    for (int b = 0; b < kNumBands; ++b)
        if (bandPos (b).getDistanceFrom (e.position) < 13) dragging = b;
    if (dragging < 0) return;
    selected = dragging; if (onSelect) onSelect (dragging);
    proc.state.getParameter (eqId (dragging, "Freq"))->beginChangeGesture();
    proc.state.getParameter (eqId (dragging, "Gain"))->beginChangeGesture();
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    auto r = plot();
    const float x = juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth()), y = juce::jlimit (0.0f, 1.0f, (e.position.y - r.getY()) / r.getHeight());
    auto* fp = proc.state.getParameter (eqId (dragging, "Freq")); auto* gp = proc.state.getParameter (eqId (dragging, "Gain"));
    fp->setValueNotifyingHost (fp->convertTo0to1 ((float) juce::roundToInt (fOf (x))));
    gp->setValueNotifyingHost (gp->convertTo0to1 (std::round ((0.5f - y) * 2 * kRange * 10) / 10));
    repaint();
}

void EqGraph::mouseUp (const juce::MouseEvent&)
{
    if (dragging < 0) return;
    proc.state.getParameter (eqId (dragging, "Freq"))->endChangeGesture();
    proc.state.getParameter (eqId (dragging, "Gain"))->endChangeGesture();
    dragging = -1;
}

void EqGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    for (int b = 0; b < kNumBands; ++b)
        if (bandPos (b).getDistanceFrom (e.position) < 13)
        {
            auto* qp = proc.state.getParameter (eqId (b, "Q"));
            const float cur = qp->convertFrom0to1 (qp->getValue());
            qp->setValueNotifyingHost (qp->convertTo0to1 (juce::jlimit (kEqQMin, kEqQMax, cur * (w.deltaY < 0 ? 0.9f : 1.1f))));
            return;
        }
}

// ---------------- painel ----------------
EqPanel::EqPanel (MixAuraProcessor& p) : proc (p), graph (p)
{
    addAndMakeVisible (graph);
    graph.onSelect = [this] (int b) { select (b); };
    for (int b = 0; b < kNumBands; ++b)
    {
        auto* btn = bandBtns.add (new MixButton (juce::String (b + 1), MixButton::tab));
        btn->onClick = [this, b] { select (b); };
        addAndMakeVisible (btn);
    }
    typeBtn.setTooltip ("Clique para trocar o tipo da banda (Low Shelf / Peaking / High Shelf)");
    typeBtn.onClick = [this]
    {
        auto* tp = proc.state.getParameter (eqId (graph.selected, "Type"));
        const int cur = juce::roundToInt (tp->convertFrom0to1 (tp->getValue()));
        tp->beginChangeGesture(); tp->setValueNotifyingHost (tp->convertTo0to1 ((float) ((cur + 1) % 3))); tp->endChangeGesture();
        select (graph.selected);
    };
    addAndMakeVisible (typeBtn);
    for (auto* k : { &freq, &gain, &q }) addAndMakeVisible (k);
    select (3);
    startTimerHz (30);
}

void EqPanel::select (int b)
{
    graph.selected = b;
    for (int i = 0; i < bandBtns.size(); ++i) bandBtns[i]->on = i == b, bandBtns[i]->repaint();
    freq.bind (dynamic_cast<juce::RangedAudioParameter*> (proc.state.getParameter (eqId (b, "Freq"))));
    gain.bind (dynamic_cast<juce::RangedAudioParameter*> (proc.state.getParameter (eqId (b, "Gain"))));
    q.bind (dynamic_cast<juce::RangedAudioParameter*> (proc.state.getParameter (eqId (b, "Q"))));
    freq.setFormatter ([] (float v) { return (v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + "k" : juce::String (juce::roundToInt (v))) + "Hz"; });
    gain.setFormatter ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + "dB"; });
    q.setFormatter ([] (float v) { return juce::String (v, 2); });
    const int t = juce::roundToInt (proc.state.getRawParameterValue (eqId (b, "Type"))->load());
    typeBtn.setButtonText (t == 0 ? "LOW SHELF" : t == 2 ? "HIGH SHELF" : "PEAKING");
    graph.repaint(); repaint();
}

void EqPanel::resized()
{
    auto r = getLocalBounds();
    auto side = r.removeFromRight (260); r.removeFromRight (16);
    graph.setBounds (r);
    side.reduce (12, 12);
    auto row = side.removeFromTop (28);
    const int bw = row.getWidth() / kNumBands;
    for (auto* b : bandBtns) b->setBounds (row.removeFromLeft (bw).reduced (2, 0));
    side.removeFromTop (8);
    typeBtn.setBounds (side.removeFromTop (22).withSizeKeepingCentre (120, 22));
    side.removeFromTop (8);
    auto kr = side.removeFromTop (86);
    const int kw = kr.getWidth() / 3;
    freq.setBounds (kr.removeFromLeft (kw)); gain.setBounds (kr.removeFromLeft (kw)); q.setBounds (kr);
}

void EqPanel::paint (juce::Graphics& g)
{
    auto side = getLocalBounds().removeFromRight (260).toFloat();
    g.setColour (Theme::c (24, 30, 3, 0.4f)); g.fillRoundedRectangle (side, 6);
    g.setColour (Theme::c (28, 35, 18)); g.drawRoundedRectangle (side.reduced (0.5f), 6, 1);
    g.setColour (Theme::muted()); g.setFont (Fonts::sans (10));
    g.drawFittedText (juce::String::fromUTF8 ("Arraste os pontos • Roda = Q • Duplo clique no knob = reset"),
                      side.toNearestInt().removeFromBottom (34).reduced (8, 2), juce::Justification::centred, 2);
}
} // namespace mixaura::ui
