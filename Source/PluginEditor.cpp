#include "PluginEditor.h"
#include "licensing/LicenseStore.h"

using namespace mixaura;
using namespace mixaura::ui;

MixAuraContent::MixAuraContent (MixAuraProcessor& p)
    : proc (p), hero ([&p] { return p.engine.meters.outRms.load(); }),
      vocal (p), global (p), eq (p), assistant (p), lookPanel (p), detail (p)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &power, &gear, &resetBtn, &info, &hero, &vocal, &global, &eq, &magicBtn, &cleanBtn, &assistant, &lookPanel, &licenseButton }) addAndMakeVisible (c);
    addChildComponent (detail);
    power.setTooltip ("Liga/desliga o processamento"); gear.setTooltip ("Ajustes detalhados (compressor, delay, reverb, CLEAN, gate, limiter)");
    resetBtn.setTooltip ("Zerar todo o processamento"); licenseButton.setTooltip ("Ativar ou consultar a licença do MIX AURA");
    power.onClick = [this] { auto* b = proc.state.getParameter ("bypass"); b->beginChangeGesture(); b->setValueNotifyingHost (b->getValue() > 0.5f ? 0.0f : 1.0f); b->endChangeGesture(); };
    gear.onClick = [this] { showDetail = ! showDetail; gear.on = showDetail; detail.setVisible (showDetail); if (auto* e = findParentComponentOfClass<MixAuraEditor>()) e->resized(); };
    info.onClick = [this] { showInfo = ! showInfo; info.on = showInfo; if (auto* e = findParentComponentOfClass<MixAuraEditor>()) e->resized(); };
    resetBtn.onClick = [this] { proc.resetAll(); }; magicBtn.onClick = [this] { proc.runMagic(); };
    cleanBtn.onClick = [this] { auto* c = proc.state.getParameter ("clean"); c->beginChangeGesture(); c->setValueNotifyingHost (c->getValue() > 0.5f ? 0.0f : 1.0f); c->endChangeGesture(); };
    licenseButton.onClick = [this] { if (auto* e = findParentComponentOfClass<MixAuraEditor>()) e->showLicenseActivation(); };
}

int MixAuraContent::layoutFor (int w)
{
    auto r = juce::Rectangle<int> (0, 0, w, 100000); header = r.removeFromTop (54);
    auto h = header.reduced (16, 12);
    for (auto* b : { &info, &resetBtn, &gear }) { h.removeFromRight (licenseButton.getWidth() > 0 ? 8 : 0); b->setBounds (h.removeFromRight (b == &gear ? 82 : 70)); h.removeFromRight (8); }
    licenseButton.setBounds (h.removeFromRight (78)); h.removeFromRight (8); power.setBounds (h.removeFromRight (72));
    infoArea = showInfo ? r.removeFromTop (54) : juce::Rectangle<int>();
    hero.setBounds (r.removeFromTop ((int) (w / DragonHero::aspect))); r.removeFromTop (8);
    auto pad = r.reduced (16, 0); auto row1 = pad.removeFromTop (386);
    globalBox = row1.removeFromRight (300); row1.removeFromRight (16); vocalBox = row1;
    vocal.setBounds (vocalBox.reduced (16).withTrimmedTop (40)); global.setBounds (globalBox.reduced (16).withTrimmedTop (40));
    pad.removeFromTop (16); eqBox = pad.removeFromTop (380);
    { auto e = eqBox.reduced (16).withTrimmedTop (40); auto btns = e.removeFromBottom (48);
      cleanBtn.setBounds (btns.removeFromRight (210).withSizeKeepingCentre (210, 44)); btns.removeFromRight (12);
      magicBtn.setBounds (btns.removeFromRight (230).withSizeKeepingCentre (230, 44)); e.removeFromBottom (12); eq.setBounds (e); }
    pad.removeFromTop (16); auto row3 = pad.removeFromTop (330);
    lookBox = row3.removeFromRight (340); row3.removeFromRight (16); asstBox = row3;
    assistant.setBounds (asstBox.reduced (16).withTrimmedTop (40)); lookPanel.setBounds (lookBox.reduced (16).withTrimmedTop (40));
    if (showDetail) { pad.removeFromTop (16); detailBox = pad.removeFromTop (330); detail.setBounds (detailBox.reduced (16).withTrimmedTop (40)); }
    pad.removeFromTop (12); footer = juce::Rectangle<int> (0, pad.getY(), w, 34); return footer.getBottom();
}

void MixAuraContent::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat(); g.setGradientFill (juce::ColourGradient (Theme::c (24,25,7),0,0,Theme::c (24,25,4),0,r.getBottom(),false)); g.fillAll();
    g.setGradientFill (juce::ColourGradient (Theme::c (24,25,9),0,0,Theme::c (22,25,5),0,(float)header.getBottom(),false)); g.fillRect (header);
    g.setColour (Theme::c (32,70,35,0.7f)); g.drawHorizontalLine (header.getBottom()-1,0,r.getRight());
    auto brand = header.reduced (18,0).toFloat(); g.setFont (Fonts::brand (28).withExtraKerningFactor (0.12f));
    g.setColour (Theme::c (30,100,50,0.4f)); g.drawText ("MIX AURA",brand.translated(0,2),juce::Justification::centredLeft);
    juce::ColourGradient bg (Theme::c (48,100,80),0,brand.getCentreY()-12,Theme::c (28,85,40),0,brand.getCentreY()+12,false);
    bg.addColour (0.5,Theme::c (40,90,58)); g.setGradientFill(bg); g.drawText("MIX AURA",brand,juce::Justification::centredLeft);
    if (showInfo) { g.setColour(Theme::c(24,30,3,0.7f)); g.fillRect(infoArea); g.setColour(Theme::fg().withAlpha(0.75f)); g.setFont(Fonts::sans(12));
        g.drawFittedText(juce::String::fromUTF8("Coloque o MIX AURA no canal da voz no FL Studio. Knobs: arraste para cima/baixo (Shift = fino), roda do mouse, setas; duplo clique volta ao valor inicial. Knob em zero = módulo desligado. AJUSTES abre os detalhes. A saída passa sempre por limiter com teto de -1 dBTP. Todos os knobs podem ser automatizados no FL Studio."),infoArea.reduced(16,6),juce::Justification::centredLeft,3); }
    drawPanel(g,vocalBox.toFloat(),"VOCAL PROCESSING",false); drawPanel(g,globalBox.toFloat(),"GLOBAL",true);
    drawPanel(g,eqBox.toFloat(),juce::String::fromUTF8("PARAMETRIC EQ • SPECTRUM ANALYZER"),false);
    drawPanel(g,asstBox.toFloat(),"ASSISTENTE MIX AURA",false); drawPanel(g,lookBox.toFloat(),juce::String::fromUTF8("APARÊNCIA DO DRAGÃO"),false);
    if(showDetail) drawPanel(g,detailBox.toFloat(),"AJUSTES DETALHADOS",false);
    g.setGradientFill(juce::ColourGradient(Theme::c(24,25,8),0,(float)footer.getY(),Theme::c(22,25,4),0,(float)footer.getBottom(),false)); g.fillRect(footer);
    g.setColour(Theme::c(32,70,35,0.5f)); g.drawHorizontalLine(footer.getY(),0,r.getRight());
    const double sr=proc.getSampleRate(); const double latMs=sr>0?proc.getLatencySamples()*1000.0/sr:0;
    g.setFont(Fonts::sans(11,true).withExtraKerningFactor(0.1f)); g.setColour(Theme::gold());
    g.drawText("SAMPLE RATE: "+(sr>0?juce::String(sr/1000.0,1)+"kHz":juce::String::fromUTF8("—"))+juce::String::fromUTF8("  |  LATÊNCIA: ")+juce::String(latMs,2)+"ms",footer.reduced(16,0),juce::Justification::centredLeft);
    g.setColour(Theme::fg().withAlpha(0.8f)); g.drawText(juce::String::fromUTF8("v1.4 • MIX AURA ENGINE • VST3"),footer.reduced(16,0),juce::Justification::centredRight);
}

MixAuraEditor::MixAuraEditor (MixAuraProcessor& p) : AudioProcessorEditor(&p), proc(p), content(p)
{
    setLookAndFeel(&lnf); juce::LookAndFeel::setDefaultLookAndFeel(&lnf); viewport.setViewedComponent(&content,false);
    viewport.setScrollBarsShown(true,false); viewport.setScrollBarThickness(10); addAndMakeVisible(viewport);
    bypassAtt=std::make_unique<juce::ParameterAttachment>(*p.state.getParameter("bypass"),[this](float v){content.power.on=v<0.5f;content.power.setButtonText(v>0.5f?"OFF":"ON");content.power.repaint();});
    cleanAtt=std::make_unique<juce::ParameterAttachment>(*p.state.getParameter("clean"),[this](float v){content.cleanBtn.on=v>0.5f;content.cleanBtn.repaint();});
    bypassAtt->sendInitialUpdate(); cleanAtt->sendInitialUpdate();
    proc.onLookChanged=[this]{juce::MessageManager::callAsync([sp=juce::Component::SafePointer<MixAuraEditor>(this)]{if(sp)sp->lookChanged();});};
    lookChanged(); setResizable(true,true); setResizeLimits(1000,620,1800,1400); setSize(1180,860); startTimerHz(10);
}
MixAuraEditor::~MixAuraEditor(){proc.onLookChanged=nullptr;juce::LookAndFeel::setDefaultLookAndFeel(nullptr);setLookAndFeel(nullptr);}
void MixAuraEditor::lookChanged(){Theme::current()=matrixFor(proc.look.color);content.hero.setLook(proc.look);content.lookPanel.refresh();content.repaint();for(auto*c:content.getChildren())c->repaint();}
void MixAuraEditor::timerCallback(){const auto&m=proc.getMagic();const juce::String mt=m.analyzing?juce::String::fromUTF8("ANALISANDO… CANTE"):m.on?juce::String::fromUTF8("MÁGICA ON"):juce::String::fromUTF8("MÁGICA");if(content.magicBtn.getButtonText()!=mt)content.magicBtn.setButtonText(mt);content.magicBtn.on=m.on||m.analyzing;content.magicBtn.repaint();if(proc.toastId!=lastToast){lastToast=proc.toastId;toastText=proc.toast;toastUntil=juce::Time::getMillisecondCounterHiRes()+3500;repaint();}else if(toastUntil>0&&juce::Time::getMillisecondCounterHiRes()>toastUntil){toastUntil=0;repaint();}}
void MixAuraEditor::paint(juce::Graphics&g){g.fillAll(Theme::c(24,30,3));}
void MixAuraEditor::paintOverChildren(juce::Graphics&g){if(toastUntil<=0)return;g.setFont(Fonts::sans(13,true));const int w=(int)g.getCurrentFont().getStringWidthFloat(toastText)+40;auto r=juce::Rectangle<int>(std::min(w,getWidth()-40),40).withCentre({getWidth()/2,getHeight()-50}).toFloat();g.setColour(juce::Colours::black.withAlpha(0.6f));g.fillRoundedRectangle(r.translated(0,4),10);g.setColour(Theme::c(22,22,8));g.fillRoundedRectangle(r,10);g.setColour(Theme::border());g.drawRoundedRectangle(r,10,1);g.setColour(Theme::fg());g.drawFittedText(toastText,r.toNearestInt().reduced(12,2),juce::Justification::centred,2);}

void MixAuraEditor::showLicenseActivation()
{
    auto* alert = new juce::AlertWindow("Ativar MIX AURA", "Cole a licença assinada recebida após a compra.", juce::MessageBoxIconType::NoIcon, this);
    alert->addTextEditor("license", mixaura::licensing::LicenseStore::load(), "Licença", false);
    alert->addButton("Ativar", 1); alert->addButton("Cancelar", 0);
    juce::Component::SafePointer<juce::AlertWindow> safeAlert(alert);
    alert->enterModalState(true, juce::ModalCallbackFunction::create([safeAlert](int result)
    {
        if (result != 1 || safeAlert == nullptr) return;
        juce::String message;
        const bool ok = mixaura::licensing::LicenseStore::activate(safeAlert->getTextEditorContents("license").trim(), message);
        juce::AlertWindow::showMessageBoxAsync(ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
            ok ? "Licença ativa" : "Falha na ativação", message);
    }), true);
}
void MixAuraEditor::resized(){viewport.setBounds(getLocalBounds());const int w=getWidth()-(viewport.getHeight()<2000?viewport.getScrollBarThickness():0);const int h=content.layoutFor(w);content.setSize(w,h);repaint();}
