#include "Assistant.h"
#include "Presets.h"
#include <regex>

namespace mixaura
{
juce::String colorName (DragonColor c)
{
    switch (c)
    {
        case DragonColor::red:    return juce::String::fromUTF8 ("Vermelho e dourado");
        case DragonColor::green:  return "Verde";
        case DragonColor::blue:   return "Azul";
        case DragonColor::ice:    return "Azul-gelo";
        case DragonColor::white:  return "Branco congelante";
        case DragonColor::purple: return "Roxo";
        case DragonColor::black:  return "Preto e dourado";
    }
    return {};
}
static const char* kColorKeys[] { "red", "green", "blue", "ice", "white", "purple", "black" };
juce::String colorKey (DragonColor c) { return kColorKeys[(int) c]; }
DragonColor colorFromKey (const juce::String& k)
{
    for (int i = 0; i < 7; ++i) if (k == kColorKeys[i]) return (DragonColor) i;
    return DragonColor::red;
}

const juce::StringArray& assistantExamples()
{
    static const juce::StringArray ex { juce::String::fromUTF8 ("Trap moderno estilo Matuê"), juce::String::fromUTF8 ("Funk Mandrake com presença"),
                                        "Voz mais encorpada", "Voz mais aberta e espacial", juce::String::fromUTF8 ("Quero meu dragão de gelo"), "Faça ele bater as asas" };
    return ex;
}

namespace
{
/** minúsculas sem acentos — como norm() da versão web */
std::string norm (const juce::String& s)
{
    static const juce::String from = juce::String::fromUTF8 ("áàâãäéèêëíìîïóòôõöúùûüçñÁÀÂÃÄÉÈÊËÍÌÎÏÓÒÔÕÖÚÙÛÜÇÑ");
    static const juce::String to = "aaaaaeeeeiiiiooooouuuucnaaaaaeeeeiiiiooooouuuucn";
    juce::String out;
    for (auto ch : s.toLowerCase())
    {
        const int i = from.indexOfChar (ch);
        out += i >= 0 ? to[i] : ch;
    }
    return out.toStdString();
}
bool has (const std::string& t, const char* re) { return std::regex_search (t, std::regex (re)); }

struct Delta { const char* k; float d; };
struct Intent { const char* re; const char* label; std::vector<Delta> deltas; std::vector<std::pair<int, float>> eq; bool clean = false; };

const std::vector<Intent>& intents()
{
    static const std::vector<Intent> list {
        { "encorpad|corpo|grave|gord|pesad", "Mais corpo: Weight +15, banda 1 +1.5 dB, banda 2 +0.5 dB", { { "weight", 15 } }, { { 0, 1.5f }, { 1, 0.5f } } },
        { "brilh|clara|cristal", "Mais brilho: Bright +15, Air +12, banda 5 +1 dB", { { "bright", 15 }, { "air", 12 } }, { { 4, 1 } } },
        { "abert|espacia|ambien|reverb", "Mais espaço: Reverb +12%, Width +15%, Delay +8%", { { "reverbMix", 12 }, { "width", 15 }, { "delayMix", 8 } }, {} },
        { "seca|sem reverb|na cara|frontal", "Voz mais seca: Reverb −15%, Delay −10%", { { "reverbMix", -15 }, { "delayMix", -10 } }, {} },
        { "limp|profission|ruido|chiado", "Mais limpa: CLEAN ligado, De-Esser +12%, banda 2 −1 dB (embolo)", { { "deesser", 12 } }, { { 1, -1 } }, true },
        { "presen|defin|intelig|frente", "Mais presença: Presence +15, Clarity +12, banda 4 +1 dB", { { "presence", 15 }, { "clarity", 12 } }, { { 3, 1 } } },
        { "comprim|control|estavel|pegada", "Mais controle: Dynamics +15, Threshold −4 dB", { { "dynamics", 15 }, { "compThreshold", -4 } }, {} },
        { "sibil|chiado de s|\\bss\\b|esse", "Menos sibilância: De-Esser +20%", { { "deesser", 20 } }, {} },
        { "quent|saturad|analog", "Mais calor: Saturation +15", { { "saturation", 15 } }, {} },
    };
    return list;
}

struct Artist { const char* re; const char* group; const char* hint; const char* why; };
const Artist kArtists[] {
    { "matue|30praum|trap moderno", "Trap", "melod|modern|auto|air|brilh", "trap moderno melódico: voz brilhante, delay rítmico e reverb curto" },
    { "teto", "Trap", "melod|wave|dark|ambient", "trap com voz suave, aérea e espacial" },
    { "mandrake|funk", "Funk", "mandrake|pesad|presen|rave", "funk com voz na frente, presença e definição" },
};

float clampSpec (const juce::String& k, float v)
{
    if (auto* s = findSpec (k)) return juce::jlimit (s->min, s->max, std::round (v / s->step) * s->step);
    return v;
}
} // namespace

AssistantPlan interpret (const juce::String& text, const ParamSet& p)
{
    const auto t = norm (text);
    AssistantPlan plan;
    std::vector<std::function<void (ParamSet&, DragonLook&, int&)>> ops;

    // ----- Dragão -----
    const std::pair<const char*, DragonColor> colors[] { { "branco|congelant|neve", DragonColor::white }, { "azul.?gelo|gelo|glaci", DragonColor::ice },
        { "verde", DragonColor::green }, { "azul", DragonColor::blue }, { "roxo|violeta|purpura", DragonColor::purple }, { "preto", DragonColor::black }, { "vermelh", DragonColor::red } };
    const bool dragonCtx = has (t, "dragao|aparencia|tema|cor|asa|rabo|cauda|sopr|solt|fogo|gelo");
    const bool breathIce = has (t, "(solt|sopr|cusp).{0,12}gelo|gelo em vez");
    if (dragonCtx)
    {
        std::optional<DragonColor> c;
        for (auto& [re, col] : colors) if (has (t, re)) { c = col; break; }
        const bool breathOnly = c == DragonColor::ice && breathIce && ! has (t, "aparencia|dragao.{0,6}(de )?gelo");
        if (c && ! breathOnly)
        {
            const auto col = *c;
            plan.steps.add (juce::String::fromUTF8 ("Dragão: ") + colorName (col));
            ops.push_back ([col] (ParamSet&, DragonLook& l, int&) { l.color = col; if (col == DragonColor::ice || col == DragonColor::white) l.iceBreath = true; });
        }
        if (breathIce) { plan.steps.add ("Sopro de gelo no lugar do fogo"); ops.push_back ([] (ParamSet&, DragonLook& l, int&) { l.iceBreath = true; }); }
        else if (has (t, "(solt|sopr|cusp).{0,12}fogo|volt.{0,10}fogo")) { plan.steps.add ("Sopro de fogo"); ops.push_back ([] (ParamSet&, DragonLook& l, int&) { l.iceBreath = false; }); }
        if (has (t, "(bat|mex|abr).{0,10}asa")) { plan.steps.add ("Asas batendo"); ops.push_back ([] (ParamSet&, DragonLook& l, int&) { l.wings = 1; }); }
        else if (has (t, "(par|sem).{0,10}asa")) { plan.steps.add ("Asas paradas"); ops.push_back ([] (ParamSet&, DragonLook& l, int&) { l.wings = 2; }); }
        if (has (t, "(movim|mex|balanc).{0,12}(rabo|cauda)")) { plan.steps.add ("Rabo em movimento"); ops.push_back ([] (ParamSet&, DragonLook& l, int&) { l.tail = true; }); }
        else if (has (t, "(par|sem).{0,10}(rabo|cauda)")) { plan.steps.add ("Rabo parado"); ops.push_back ([] (ParamSet&, DragonLook& l, int&) { l.tail = false; }); }
    }

    // ----- Preset por nome ou referência -----
    const auto& presets = factoryPresets();
    int presetIdx = -1; juce::String why;
    for (int i = 0; i < (int) presets.size(); ++i) if (t.find (norm (presets[(size_t) i].name)) != std::string::npos) { presetIdx = i; break; }
    if (presetIdx < 0)
        for (auto& a : kArtists)
            if (has (t, a.re))
            {
                int first = -1;
                for (int i = 0; i < (int) presets.size(); ++i)
                    if (presets[(size_t) i].group == a.group)
                    {
                        if (first < 0) first = i;
                        if (std::regex_search (norm (presets[(size_t) i].name), std::regex (a.hint))) { presetIdx = i; break; }
                    }
                if (presetIdx < 0) presetIdx = first;
                why = juce::String::fromUTF8 (a.why);
                break;
            }
    if (presetIdx >= 0)
    {
        plan.steps.add ("Carregar preset \"" + presets[(size_t) presetIdx].name + "\"" + (why.isNotEmpty() ? " (" + why + ")" : juce::String()));
        const int i = presetIdx;
        ops.push_back ([i] (ParamSet&, DragonLook&, int& load) { load = i; });
    }

    // ----- Ajustes de mixagem -----
    std::vector<const Intent*> hit;
    for (auto& it : intents())
        if (has (t, it.re) && ! (dragonCtx && has (t, "gelo|fogo") && juce::String (it.label).startsWith ("Mais brilho"))) hit.push_back (&it);
    if (! hit.empty())
    {
        const ParamSet base = presetIdx >= 0 ? presets[(size_t) presetIdx].params : p;
        std::map<juce::String, float> nums; std::map<int, float> eqD; bool clean = false;
        for (auto* it : hit)
        {
            plan.steps.add (juce::String::fromUTF8 (it->label));
            for (auto& d : it->deltas) { const juce::String k (d.k); nums[k] = clampSpec (k, (nums.count (k) ? nums[k] : base.at (k)) + d.d); }
            for (auto& [b, g] : it->eq) eqD[b] += g;
            clean = clean || it->clean;
        }
        ops.push_back ([nums, eqD, clean, base] (ParamSet& ps, DragonLook&, int&)
        {
            for (auto& [k, v] : nums) ps[k] = v;
            for (auto& [b, g] : eqD) ps.eq[(size_t) b].gain = juce::jlimit (kEqGMin, kEqGMax, std::round ((base.eq[(size_t) b].gain + g) * 10.0f) / 10.0f);
            if (clean) ps["clean"] = 1;
        });
    }

    if (ops.empty())
    {
        plan.reply = juce::String::fromUTF8 ("Não entendi um ajuste concreto. Posso: carregar presets (ex.: \"trap moderno\", \"funk com presença\"), deixar a voz mais encorpada, "
                                             "brilhante, limpa, espacial, seca, com mais presença, controle ou calor; e mudar o dragão (vermelho, verde, azul, gelo, branco, roxo, preto), "
                                             "sopro de fogo/gelo, asas e rabo.");
        return plan;
    }
    const juce::String ref = has (t, "matue|teto|mandrake")
        ? juce::String::fromUTF8 (" É uma aproximação das características de mixagem do estilo — não reproduz a voz nem a mix original do artista.") : juce::String();
    plan.reply = "Proposta para \"" + text.trim() + "\":" + ref + " Clique em Aplicar para executar no motor.";
    plan.apply = [ops] (ParamSet& ps, DragonLook& l, int& load) { for (auto& o : ops) o (ps, l, load); };
    return plan;
}
} // namespace mixaura
