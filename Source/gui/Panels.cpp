#include "Panels.h"
#include "../PluginProcessor.h"

namespace mixaura::ui
{
static juce::RangedAudioParameter* rp (MixAuraProcessor& p, const juce::String& id) { return dynamic_cast<juce::RangedAudioParameter*> (p.state.getParameter (id)); }
static juce::String pct (float v) { return juce::String (juce::roundToInt (v)) + "%"; }
static juce::String dB (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + "dB"; }
static float pv (MixAuraProcessor& p, const char* id) { return p.state.getRawParameterValue (id)->load(); }
static void toggleParam (MixAuraProcessor& p, const char* id)
{
    auto* prm = p.state.getParameter (id);
    prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f); prm->endChangeGesture();
}

std::unique_ptr<Knob> makeKnob (MixAuraProcessor& p, const char* id, const juce::String& label, int size)
{
    auto k = std::make_unique<Knob> (label, size);
    k->bind (rp (p, id));
    const auto* s = findSpec (id);
    const juce::String unit = s ? s->unit : "";
    if (unit == "%") k->setFormatter (pct);
    else if (s) { const float st = s->step; k->setFormatter ([st, unit] (float v) { return juce::String (v, st < 1 ? (st < 0.1f ? 2 : 1) : 0) + unit; }); }
    return k;
}

// ================= Olho da MÁGICA =================
void MagicEye::paint (juce::Graphics& g)
{
    const auto& m = proc.getMagic();
    auto r = getLocalBounds().toFloat();
    auto eyeR = juce::Rectangle<float> (64, 36).withCentre ({ r.getCentreX(), r.getY() + 26 });
    juce::Path eye;
    eye.startNewSubPath (eyeR.getX() + 2, eyeR.getCentreY());
    eye.quadraticTo (eyeR.getCentreX(), eyeR.getY() - 8, eyeR.getRight() - 2, eyeR.getCentreY());
    eye.quadraticTo (eyeR.getCentreX(), eyeR.getBottom() + 8, eyeR.getX() + 2, eyeR.getCentreY());
    eye.closeSubPath();
    const bool on = m.on, busy = m.analyzing;
    g.setColour (Theme::c (22, 100, 50, on || busy ? 0.6f : 0.35f));
    g.fillEllipse (eyeR.expanded (6, 2));
    juce::ColourGradient bg (Theme::c (30, 100, 40), eyeR.getCentreX(), eyeR.getCentreY(), juce::Colours::black, eyeR.getRight(), eyeR.getCentreY(), true);
    bg.addColour (0.6, Theme::c (14, 90, 18));
    g.setGradientFill (bg); g.fillPath (eye);
    const float pulse = 0.9f + 0.45f * (0.5f - 0.5f * std::cos (phase * juce::MathConstants<float>::twoPi / (busy ? 0.5f : 2.4f)));
    auto iris = juce::Rectangle<float> (22, 22).withCentre (eyeR.getCentre());
    juce::ColourGradient ig (juce::Colours::black, iris.getCentreX(), iris.getCentreY(), Theme::c (10, 100, 30 * pulse), iris.getRight(), iris.getCentreY(), true);
    ig.addColour (0.18, juce::Colours::black); ig.addColour (0.22, Theme::c (45, 100, 60 * pulse)); ig.addColour (0.5, Theme::c (28, 100, 50 * pulse));
    g.setGradientFill (ig); g.fillEllipse (iris);
    g.setColour (Theme::gold()); g.setFont (Fonts::brand (12).withExtraKerningFactor (0.15f));
    g.drawText (busy ? "OUVINDO" : juce::String::fromUTF8 ("MÁGICA"), r.withTrimmedTop (50).withHeight (16), juce::Justification::centred);
}
void MagicEye::mouseUp (const juce::MouseEvent& e) { if (getLocalBounds().contains (e.getPosition())) proc.runMagic(); }

// ================= VOCAL PROCESSING =================
VocalPanel::VocalPanel (MixAuraProcessor& p) : proc (p), eye (p)
{
    const std::pair<const char*, const char*> ks[] { { "clarity", "CLARITY" }, { "presence", "PRESENCE" }, { "weight", "WEIGHT" }, { "bright", "BRIGHT" }, { "air", "AIR" },
        { "dynamics", "DYNAMICS" }, { "saturation", "SATURATION" }, { "deesser", "DE-ESSER" }, { "width", "WIDTH" }, { "delayMix", "DELAY" } };
    for (auto& [id, l] : ks) left.push_back (makeKnob (p, id, l));
    left[7]->setFormatter ([] (float v) { return "-" + juce::String (v / 100 * 12, 1) + "dB"; });
    timeSync = makeKnob (p, "delayDiv", "TIME"); timeSync->setFormatter ([] (float v) { return kDivs[juce::jlimit (0, 6, juce::roundToInt (v))]; });
    timeFree = makeKnob (p, "delayMs", "TIME");
    left.push_back (makeKnob (p, "reverbMix", "REVERB"));
    left.push_back (makeKnob (p, "modulation", "MODULATION"));
    right.push_back (makeKnob (p, "master", "MASTER")); right[0]->setFormatter ([] (float v) { return juce::String (-18 * v / 100, 1) + "dB"; });
    right.push_back (makeKnob (p, "gain", "GAIN")); right[1]->setFormatter (dB);
    right.push_back (makeKnob (p, "output", "OUTPUT")); right[2]->setFormatter (dB);
    for (auto& k : left) addAndMakeVisible (*k);
    for (auto& k : right) addAndMakeVisible (*k);
    addChildComponent (*timeSync); addChildComponent (*timeFree);
    addAndMakeVisible (eye);
    timerCallback();
    startTimerHz (10);
}

void VocalPanel::timerCallback()
{
    const bool sync = pv (proc, "delaySync") > 0.5f;
    timeSync->setVisible (sync); timeFree->setVisible (! sync);
    if (sync != lastSync) { lastSync = sync; resized(); }
}

void VocalPanel::resized()
{
    auto r = getLocalBounds();
    auto rr = r.removeFromRight (190); r.removeFromRight (16);
    // 7 colunas × 2 fileiras, na mesma ordem da versão web (TIME entre DELAY e REVERB)
    std::vector<Knob*> order;
    for (size_t i = 0; i < 10; ++i) order.push_back (left[i].get());
    order.push_back (lastSync ? timeSync.get() : timeFree.get());
    order.push_back (left[10].get()); order.push_back (left[11].get());
    const int cw = r.getWidth() / 7, rh = 96;
    for (size_t i = 0; i < order.size(); ++i)
        order[i]->setBounds (r.getX() + (int) (i % 7) * cw + (cw - 78) / 2, r.getY() + (int) (i / 7) * (rh + 8), 78, rh);
    (lastSync ? timeFree : timeSync)->setBounds (order[10]->getBounds());
    const int c2 = rr.getWidth() / 2;
    rr.removeFromLeft (16);
    right[0]->setBounds (rr.getX() + (c2 - 78) / 2 - 8, rr.getY(), 78, rh);
    right[1]->setBounds (rr.getX() + c2 + (c2 - 78) / 2 - 8, rr.getY(), 78, rh);
    right[2]->setBounds (rr.getX() + (c2 - 78) / 2 - 8, rr.getY() + rh + 8, 78, rh);
    eye.setBounds (rr.getX() + c2 + (c2 - 78) / 2 - 8, rr.getY() + rh + 14, 78, 72);
}

void VocalPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::c (28, 35, 18));
    g.drawVerticalLine (getWidth() - 190, 0, (float) getHeight());
}

// ================= GLOBAL =================
GlobalPanel::GlobalPanel (MixAuraProcessor& p) : proc (p)
{
    for (auto* b : { &down, &up, &autoBtn, &syncBtn, &saveBtn, &loadBtn }) addAndMakeVisible (b);
    auto bump = [this] (float d)
    {
        if (pv (proc, "bpmAuto") > 0.5f) return;
        auto* prm = rp (proc, "bpm");
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (60.0f, 200.0f, pv (proc, "bpm") + d))); prm->endChangeGesture();
    };
    down.onClick = [bump] { bump (-1); }; up.onClick = [bump] { bump (1); };
    down.setRepeatSpeed (400, 60); up.setRepeatSpeed (400, 60);
    autoBtn.setTooltip ("AUTO: segue o andamento do projeto no FL Studio (ou detecta pelo canto)");
    autoBtn.onClick = [this] { toggleParam (proc, "bpmAuto"); };
    syncBtn.onClick = [this] { toggleParam (proc, "delaySync"); };
    saveBtn.setTooltip ("Salvar preset do usuário (.mixaura)");
    loadBtn.setTooltip ("Carregar preset do usuário (.mixaura)");
    saveBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Salvar preset MIX AURA", MixAuraProcessor::userPresetFolder().getChildFile ("Meu preset.mixaura"), "*.mixaura");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) proc.saveUserPreset (fc.getResult()); });
    };
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Carregar preset MIX AURA", MixAuraProcessor::userPresetFolder(), "*.mixaura");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadUserPreset (fc.getResult()); });
    };
    // presets agrupados (Funk / Trap / Outras Vertentes)
    const auto& list = factoryPresets();
    for (auto& grp : kGroups)
    {
        presetBox.addSectionHeading (grp);
        for (int i = 0; i < (int) list.size(); ++i)
            if (list[(size_t) i].group == grp) presetBox.addItem (juce::String (i + 1) + ". " + list[(size_t) i].name, i + 1);
    }
    presetBox.onChange = [this] { const int id = presetBox.getSelectedId(); if (id > 0 && id - 1 != proc.presetIdx) proc.loadPreset (id - 1); };
    addAndMakeVisible (presetBox);
    refreshPresetBox();
    startTimerHz (30);
}

void GlobalPanel::refreshPresetBox() { presetBox.setSelectedId (proc.presetIdx + 1, juce::dontSendNotification); }

void GlobalPanel::timerCallback()
{
    const bool au = pv (proc, "bpmAuto") > 0.5f;
    autoBtn.on = au; down.setEnabled (! au); up.setEnabled (! au);
    syncBtn.on = pv (proc, "delaySync") > 0.5f; syncBtn.setButtonText (syncBtn.on ? "ON" : "OFF");
    for (auto* b : { &autoBtn, &syncBtn, &down, &up }) b->repaint();
    if (presetBox.getSelectedId() != proc.presetIdx + 1) refreshPresetBox();
    inDb = proc.engine.meters.inPeakDb.load();
    outDb = proc.engine.meters.outPeakDb.load();
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (outDb > hold || now - holdT > 1200) { hold = outDb; holdT = now; }
    repaint (bpmBox); repaint (segArea); repaint (outArea); repaint (statusArea); repaint (vibeArea);
}

void GlobalPanel::resized()
{
    auto r = getLocalBounds();
    bpmBox = r.removeFromTop (52);
    {
        auto b = bpmBox.reduced (12, 10);
        autoBtn.setBounds (b.removeFromRight (52).withSizeKeepingCentre (52, 24));
        b.removeFromRight (6);
        up.setBounds (b.removeFromRight (24).withSizeKeepingCentre (24, 24));
        b.removeFromRight (80);
        down.setBounds (b.removeFromRight (24).withSizeKeepingCentre (24, 24));
    }
    r.removeFromTop (10);
    syncArea = r.removeFromTop (22);
    syncBtn.setBounds (syncArea.withSizeKeepingCentre (46, 20).translated (52, 0));
    r.removeFromTop (8);
    r.removeFromTop (20); // rótulo PRESET
    presetBox.setBounds (r.removeFromTop (36));
    r.removeFromTop (6);
    auto io = r.removeFromTop (26);
    saveBtn.setBounds (io.removeFromLeft (io.getWidth() / 2 - 3)); io.removeFromLeft (6); loadBtn.setBounds (io);
    r.removeFromTop (8);
    vibeArea = r.removeFromTop (22);
    r.removeFromTop (6);
    segArea = r.removeFromTop (30);
    r.removeFromTop (8);
    auto box = r.removeFromTop (72);
    outArea = box.reduced (8).removeFromTop (16).translated (0, 0);
    statusArea = box.reduced (8).withTrimmedTop (22);
}

static juce::String vibe (MixAuraProcessor& p)
{
    const float hi = pv (p, "bright") + pv (p, "air"), lo = pv (p, "weight") * 2;
    if (pv (p, "reverbMix") + pv (p, "delayMix") > 55) return "ESPACIAL";
    if (hi > lo + 40) return "BRIGHT";
    if (lo > hi) return "DARK";
    return "WARM";
}

void GlobalPanel::paint (juce::Graphics& g)
{
    // BPM (LCD)
    drawInsetBox (g, bpmBox.toFloat());
    g.setColour (Theme::fg().withAlpha (0.85f)); g.setFont (Fonts::sans (12, true).withExtraKerningFactor (0.2f));
    g.drawText ("BPM", bpmBox.reduced (12, 0), juce::Justification::centredLeft);
    auto lcd = juce::Rectangle<int> (up.getX() - 80, bpmBox.getY(), 80, bpmBox.getHeight());
    const juce::String bpmTxt (juce::roundToInt (pv (proc, "bpmAuto") > 0.5f ? proc.engine.currentBpm() : pv (proc, "bpm")));
    g.setFont (Fonts::mono (30));
    g.setColour (Theme::c (26, 100, 50, 0.45f)); g.drawText (bpmTxt, lcd.translated (0, 1).expanded (1), juce::Justification::centred);
    g.setColour (Theme::c (30, 100, 58)); g.drawText (bpmTxt, lcd, juce::Justification::centred);

    g.setFont (Fonts::sans (11, true).withExtraKerningFactor (0.15f)); g.setColour (Theme::fg().withAlpha (0.85f));
    g.drawText ("TEMPO SYNC:", syncArea.withTrimmedRight (60), juce::Justification::centred);
    g.setFont (Fonts::brand (15).withExtraKerningFactor (0.15f)); g.setColour (Theme::c (36, 45, 92));
    g.drawText ("PRESET", presetBox.getBounds().translated (0, -22).withHeight (20), juce::Justification::centredLeft);

    g.setFont (Fonts::sans (14, true).withExtraKerningFactor (0.1f)); g.setColour (Theme::c (15, 90, 58));
    g.drawText ("VIBE: " + vibe (proc), vibeArea, juce::Justification::centredLeft);

    // INPUT — 24 segmentos
    auto seg = segArea;
    auto lab = seg.removeFromLeft (46);
    g.setFont (Fonts::sans (10, true)); g.setColour (Theme::fg().withAlpha (0.8f));
    g.drawText ("INPUT", lab.removeFromTop (14), juce::Justification::left);
    g.setColour (Theme::gold());
    g.drawText (inDb <= -89 ? juce::String::fromUTF8 ("-∞") : juce::String (juce::roundToInt (inDb)) + "dB", lab, juce::Justification::left);
    const int n = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (inDb + 60) / 60) * 24);
    const float sw = (seg.getWidth() - 23 * 2) / 24.0f;
    for (int i = 0; i < 24; ++i)
    {
        auto s = juce::Rectangle<float> (seg.getX() + i * (sw + 2), (float) seg.getY() + 3, sw, (float) seg.getHeight() - 6);
        if (i < n)
        {
            const bool hot = i >= 19;
            g.setColour ((hot ? Theme::c (20, 100, 55) : Theme::c (36, 100, 55)).withAlpha (0.45f)); g.fillRoundedRectangle (s.expanded (1.5f), 2);
            g.setGradientFill (juce::ColourGradient (hot ? Theme::c (20, 100, 60) : Theme::c (48, 100, 65), 0, s.getY(), hot ? Theme::c (8, 100, 45) : Theme::c (32, 100, 48), 0, s.getBottom(), false));
        }
        else g.setColour (Theme::c (30, 30, 12));
        g.fillRoundedRectangle (s, 1);
    }

    // OUT + status
    auto box = juce::Rectangle<int> (outArea.getX() - 8, outArea.getY() - 8, outArea.getWidth() + 16, statusArea.getBottom() - outArea.getY() + 16);
    drawInsetBox (g, box.toFloat());
    auto o = outArea;
    g.setFont (Fonts::sans (10, true)); g.setColour (Theme::muted());
    g.drawText ("OUT", o.removeFromLeft (40), juce::Justification::centredLeft);
    auto val = o.removeFromRight (40);
    g.setFont (Fonts::mono (10)); g.setColour (Theme::gold());
    g.drawText (hold <= -89 ? juce::String::fromUTF8 ("-∞") : juce::String (hold, 1), val, juce::Justification::centredRight);
    auto bar = o.reduced (4, 3).toFloat();
    g.setColour (Theme::c (30, 15, 15)); g.fillRoundedRectangle (bar, 2);
    const float fw = juce::jlimit (0.0f, 1.0f, (outDb + 60) / 60) * bar.getWidth();
    juce::ColourGradient mg (Theme::c (40, 90, 45), bar.getX(), 0, Theme::c (0, 90, 55), bar.getRight(), 0, false);
    mg.addColour (0.7, Theme::c (45, 100, 60)); mg.addColour (0.9, Theme::c (20, 100, 55));
    g.setGradientFill (mg); g.fillRoundedRectangle (bar.withWidth (fw), 2);

    auto& m = proc.engine.meters;
    juce::AttributedString as; as.setWordWrap (juce::AttributedString::byWord);
    const auto f = Fonts::mono (9.5f); const auto mut = Theme::muted(), gold = Theme::gold();
    auto add = [&] (const juce::String& k, const juce::String& v, juce::Colour vc) { as.append (k, f, mut); as.append (v, f, vc); };
    add ("LIM ", juce::String (m.limiterDb.load(), 1), gold);
    add (juce::String::fromUTF8 (" · GATE "), m.gateOpen.load() ? "ABERTO" : "FECHADO", gold);
    add (juce::String::fromUTF8 (" · DE-ESS "), "-" + juce::String (m.deessDb.load(), 1), gold);
    add (juce::String::fromUTF8 (" · RESS "), m.resoDb.load() > 0.2f ? "-" + juce::String (m.resoDb.load(), 1) + "@" + juce::String (m.resoHz.load() / 1000, 2) + "k" : juce::String::fromUTF8 ("—"), gold);
    as.append (juce::String::fromUTF8 (" · "), f, mut);
    as.append (m.clipped.load() ? "CLIP" : "SEM CLIP", f, m.clipped.load() ? hsl (0, 90, 60) : hsl (120, 60, 50));
    as.draw (g, statusArea.toFloat());
}

// ================= AJUSTES DETALHADOS =================
DetailPanel::DetailPanel (MixAuraProcessor& p) : proc (p)
{
    auto k = [&] (const char* id, const char* label) { knobs.push_back (makeKnob (p, id, label, 44)); addAndMakeVisible (*knobs.back()); return knobs.back().get(); };
    boxes.push_back ({ "COMPRESSOR (DYNAMICS)", { k ("compThreshold", "THRESH"), k ("compRatio", "RATIO"), k ("compAttack", "ATTACK"), k ("compRelease", "RELEASE") } });
    boxes.push_back ({ "DELAY", { k ("delayMix", "MIX"), k ("delayFeedback", "FEEDBACK"), k ("delayMs", "FREE TIME") } });
    boxes.push_back ({ "REVERB", { k ("reverbMix", "MIX"), k ("reverbDecay", "DECAY"), k ("reverbPredelay", "PRE-DELAY"), k ("reverbBright", "BRIGHT") } });
    auto* lo = k ("cleanLow", "FAIXA DE"); auto* hi = k ("cleanHigh", juce::String::fromUTF8 ("FAIXA ATÉ").toRawUTF8());
    for (auto* x : { lo, hi }) x->setFormatter ([] (float v) { return juce::String (v / 1000, 2) + "k"; });
    auto* sg = k ("cleanSatGain", "SAT GAIN"); sg->setFormatter ([] (float v) { return "+" + juce::String (v, 1) + "dB"; });
    boxes.push_back ({ "CLEAN", { k ("cleanGate", "GATE"), k ("cleanHpf", "HPF"), k ("cleanDepth", "DEPTH"), k ("cleanReso", "RESON."), lo, hi, k ("cleanSat", "SAT"), sg }, &cleanToggle });
    boxes.push_back ({ "NOISE GATE", { k ("gateThreshold", "THRESH") }, &gateToggle });
    intensity = makeKnob (p, "magicIntensity", "INTENSIDADE", 44); addAndMakeVisible (*intensity);
    auto* ceil = k ("limiterCeiling", "CEILING"); ceil->setFormatter ([] (float v) { return juce::String (v, 1) + "dBTP"; });
    boxes.push_back ({ juce::String::fromUTF8 ("MÁGICA • SAÍDA"), { intensity.get(), ceil } });

    for (auto* t : { &cleanToggle, &gateToggle }) addAndMakeVisible (t);
    cleanToggle.onClick = [this] { toggleParam (proc, "clean"); };
    gateToggle.onClick = [this] { toggleParam (proc, "gateOn"); };
    cleanAtt = std::make_unique<juce::ParameterAttachment> (*p.state.getParameter ("clean"), [this] (float v) { cleanToggle.on = v > 0.5f; cleanToggle.setButtonText (v > 0.5f ? "ON" : "OFF"); cleanToggle.repaint(); });
    gateAtt = std::make_unique<juce::ParameterAttachment> (*p.state.getParameter ("gateOn"), [this] (float v) { gateToggle.on = v > 0.5f; gateToggle.setButtonText (v > 0.5f ? "ON" : "OFF"); gateToggle.repaint(); });
    cleanAtt->sendInitialUpdate(); gateAtt->sendInitialUpdate();
}

void DetailPanel::resized()
{
    auto r = getLocalBounds();
    const int cols = 3, gap = 12, bw = (r.getWidth() - gap * (cols - 1)) / cols;
    int y = r.getY();
    for (size_t row = 0; row < 2; ++row)
    {
        int rowH = 0;
        for (size_t c = 0; c < 3; ++c)
        {
            auto& b = boxes[row * 3 + c];
            const int perRow = std::max (1, (bw - 16) / 82), rows = ((int) b.knobs.size() + perRow - 1) / perRow;
            rowH = std::max (rowH, 40 + rows * 92);
        }
        for (size_t c = 0; c < 3; ++c)
        {
            auto& b = boxes[row * 3 + c];
            b.area = { r.getX() + (int) c * (bw + gap), y, bw, rowH };
            if (b.toggle) b.toggle->setBounds (b.area.getRight() - 52, b.area.getY() + 9, 42, 20);
            const int perRow = std::max (1, (bw - 16) / 82);
            const int inRow = std::min ((int) b.knobs.size(), perRow), sp = (bw - 16) / inRow;
            for (size_t i = 0; i < b.knobs.size(); ++i)
                b.knobs[i]->setBounds (b.area.getX() + 8 + (int) (i % (size_t) perRow) * sp + (sp - 78) / 2, b.area.getY() + 36 + (int) (i / (size_t) perRow) * 92, 78, 86);
        }
        y += rowH + gap;
    }
}

void DetailPanel::paint (juce::Graphics& g)
{
    for (auto& b : boxes)
    {
        g.setColour (Theme::c (24, 30, 3, 0.4f)); g.fillRoundedRectangle (b.area.toFloat(), 6);
        g.setColour (Theme::c (28, 35, 18)); g.drawRoundedRectangle (b.area.toFloat().reduced (0.5f), 6, 1);
        g.setColour (Theme::gold()); g.setFont (Fonts::sans (11, true).withExtraKerningFactor (0.2f));
        g.drawText (b.title, b.area.reduced (12, 0).withHeight (36), juce::Justification::centredLeft);
    }
}

// ================= ASSISTENTE =================
namespace
{
struct Bubble : juce::Component
{
    Bubble (bool a, juce::String t, juce::StringArray s) : ai (a), text (std::move (t)), steps (std::move (s)) {}
    int heightFor (int w) const
    {
        juce::AttributedString as = make(); juce::TextLayout tl; tl.createLayout (as, (float) w - 20);
        return (int) tl.getHeight() + 16;
    }
    juce::AttributedString make() const
    {
        juce::AttributedString as; as.setWordWrap (juce::AttributedString::byWord);
        as.append (text, Fonts::sans (12.5f), ai ? Theme::fg() : Theme::c (30, 100, 6));
        for (auto& s : steps) as.append (juce::String::fromUTF8 ("\n• ") + s, Fonts::sans (11.5f), Theme::gold());
        return as;
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (ai) { g.setColour (Theme::c (22, 25, 10)); g.fillRoundedRectangle (r, 8); g.setColour (Theme::c (28, 35, 18)); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1); }
        else { g.setGradientFill (juce::ColourGradient (Theme::c (40, 90, 55), 0, 0, Theme::c (26, 90, 42), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 8); }
        juce::TextLayout tl; tl.createLayout (make(), r.getWidth() - 20); tl.draw (g, r.reduced (10, 8));
    }
    bool ai; juce::String text; juce::StringArray steps;
};
}

AssistantPanel::AssistantPanel (MixAuraProcessor& p) : proc (p)
{
    msgs.push_back ({ true, juce::String::fromUTF8 ("Olá! Sou o assistente do MIX AURA. Diga como quer a voz ou o dragão — eu proponho os ajustes e só aplico quando você autorizar."), {}, nullptr });
    view.setViewedComponent (&log, false); view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    for (auto& e : assistantExamples())
    {
        auto* b = examples.add (new MixButton (e, MixButton::chip));
        b->onClick = [this, e] { send (e); };
        addAndMakeVisible (b);
    }
    input.setTextToShowWhenEmpty (juce::String::fromUTF8 ("Ex.: deixa a voz mais brilhante e com dragão azul…"), Theme::muted());
    input.setFont (Fonts::sans (13));
    input.onReturnKey = [this] { send (input.getText()); };
    sendBtn.onClick = [this] { send (input.getText()); };
    addAndMakeVisible (input); addAndMakeVisible (sendBtn);
    rebuild();
}

void AssistantPanel::send (const juce::String& text)
{
    if (text.trim().isEmpty()) return;
    input.clear();
    msgs.push_back ({ false, text.trim(), {}, nullptr });
    auto plan = std::make_shared<AssistantPlan> (interpret (text, readParams (proc.state)));
    msgs.push_back ({ true, plan->reply, plan->steps, plan->apply ? plan : nullptr });
    rebuild();
}

void AssistantPanel::rebuild()
{
    logItems.clear();
    const int w = std::max (100, view.getWidth() - 12);
    int y = 0;
    for (size_t i = 0; i < msgs.size(); ++i)
    {
        auto& m = msgs[i];
        auto* b = logItems.add (new Bubble (m.ai, m.text, m.steps));
        const int bw = m.ai ? w : std::min (w, (int) Fonts::sans (12.5f).getStringWidthFloat (m.text) + 30);
        const int h = static_cast<Bubble*> (b)->heightFor (bw);
        b->setBounds (m.ai ? 0 : w - bw, y, bw, h); log.addAndMakeVisible (b);
        y += h + 6;
        if (m.plan && ! m.resolved)
        {
            auto* ok = static_cast<MixButton*> (logItems.add (new MixButton ("APLICAR", MixButton::ghost)));
            auto* no = static_cast<MixButton*> (logItems.add (new MixButton ("DESCARTAR", MixButton::ghost)));
            ok->setBounds (0, y, 90, 26); no->setBounds (96, y, 96, 26);
            ok->onClick = [this, i] { proc.applyAssistant (*msgs[i].plan); msgs[i].resolved = true; msgs.push_back ({ true, "Aplicado.", {}, nullptr }); juce::MessageManager::callAsync ([this] { rebuild(); }); };
            no->onClick = [this, i] { msgs[i].resolved = true; msgs.push_back ({ true, "Ok, descartado.", {}, nullptr }); juce::MessageManager::callAsync ([this] { rebuild(); }); };
            log.addAndMakeVisible (ok); log.addAndMakeVisible (no);
            y += 32;
        }
    }
    log.setSize (w, y);
    view.setViewPosition (0, std::max (0, y - view.getHeight()));
}

void AssistantPanel::resized()
{
    auto r = getLocalBounds();
    auto bottom = r.removeFromBottom (34);
    sendBtn.setBounds (bottom.removeFromRight (80)); bottom.removeFromRight (8); input.setBounds (bottom);
    r.removeFromBottom (8);
    // chips de exemplo (quebra de linha automática)
    juce::Rectangle<int> chipArea = r.removeFromBottom (60);
    int x = chipArea.getX(), y = chipArea.getY();
    for (auto* b : examples)
    {
        const int w = (int) Fonts::sans (11, true).getStringWidthFloat (b->getButtonText()) + 18;
        if (x + w > chipArea.getRight()) { x = chipArea.getX(); y += 28; }
        b->setBounds (x, y, w, 24); x += w + 6;
    }
    r.removeFromBottom (8);
    view.setBounds (r);
    rebuild();
}

void AssistantPanel::paint (juce::Graphics& g) { drawInsetBox (g, view.getBounds().toFloat().expanded (4)); }

// ================= APARÊNCIA DO DRAGÃO =================
LookPanel::LookPanel (MixAuraProcessor& p) : proc (p)
{
    for (int i = 0; i < 7; ++i)
    {
        auto* b = colors.add (new MixButton (colorName ((DragonColor) i), MixButton::tab));
        b->onClick = [this, i] { auto& l = proc.look; l.color = (DragonColor) i; if (l.color == DragonColor::ice || l.color == DragonColor::white) l.iceBreath = true; if (proc.onLookChanged) proc.onLookChanged(); };
        addAndMakeVisible (b);
    }
    auto set = [this] (std::function<void (DragonLook&)> f) { f (proc.look); if (proc.onLookChanged) proc.onLookChanged(); };
    fireBtn.onClick = [set] { set ([] (DragonLook& l) { l.iceBreath = false; }); };
    iceBtn.onClick = [set] { set ([] (DragonLook& l) { l.iceBreath = true; }); };
    calm.onClick = [set] { set ([] (DragonLook& l) { l.wings = 0; }); };
    flap.onClick = [set] { set ([] (DragonLook& l) { l.wings = 1; }); };
    still.onClick = [set] { set ([] (DragonLook& l) { l.wings = 2; }); };
    tail.onClick = [set] { set ([] (DragonLook& l) { l.tail = ! l.tail; }); };
    for (auto* b : { &fireBtn, &iceBtn, &calm, &flap, &still, &tail }) addAndMakeVisible (b);
    refresh();
}

void LookPanel::refresh()
{
    const auto& l = proc.look;
    for (int i = 0; i < colors.size(); ++i) colors[i]->on = (int) l.color == i;
    fireBtn.on = ! l.iceBreath; iceBtn.on = l.iceBreath;
    calm.on = l.wings == 0; flap.on = l.wings == 1; still.on = l.wings == 2;
    tail.on = l.tail; tail.setButtonText (l.tail ? "Rabo ON" : "Rabo OFF");
    repaint();
    for (auto* c : getChildren()) c->repaint();
}

void LookPanel::resized()
{
    auto r = getLocalBounds();
    lbl1 = r.removeFromTop (18);
    const int cw = (r.getWidth() - 6) / 2;
    for (int i = 0; i < colors.size(); ++i)
        colors[i]->setBounds (r.getX() + (i % 2) * (cw + 6), r.getY() + (i / 2) * 30, i == 6 ? cw : cw, 26);
    r.removeFromTop (4 * 30 + 6);
    lbl2 = r.removeFromTop (18);
    auto row = r.removeFromTop (26);
    fireBtn.setBounds (row.removeFromLeft (cw)); row.removeFromLeft (6); iceBtn.setBounds (row);
    r.removeFromTop (10);
    lbl3 = r.removeFromTop (18);
    row = r.removeFromTop (26);
    const int w4 = (row.getWidth() - 18) / 4;
    for (auto* b : { &calm, &flap, &still, &tail }) { b->setBounds (row.removeFromLeft (w4)); row.removeFromLeft (6); }
}

void LookPanel::paint (juce::Graphics& g)
{
    g.setFont (Fonts::sans (10, true).withExtraKerningFactor (0.2f)); g.setColour (Theme::muted());
    g.drawText ("COR", lbl1, juce::Justification::centredLeft);
    g.drawText ("SOPRO", lbl2, juce::Justification::centredLeft);
    g.drawText ("MOVIMENTO", lbl3, juce::Justification::centredLeft);
}

void LookPanel::paintOverChildren (juce::Graphics& g)
{
    // amostras de cor ao lado de cada opção
    const juce::Colour sw[] { hsl (8, 85, 45), hsl (130, 60, 40), hsl (215, 80, 50), hsl (195, 80, 75), hsl (200, 30, 92), hsl (275, 60, 50), hsl (30, 10, 12) };
    for (int i = 0; i < colors.size(); ++i)
    {
        auto b = colors[i]->getBounds().toFloat();
        auto s = juce::Rectangle<float> (10, 10).withCentre ({ b.getX() - 0.0f + 12, b.getCentreY() });
        g.setColour (sw[i]); g.fillEllipse (s); g.setColour (Theme::gold().withAlpha (0.6f)); g.drawEllipse (s, 1);
    }
}
} // namespace mixaura::ui
