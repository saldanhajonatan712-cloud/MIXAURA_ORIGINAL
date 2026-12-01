#pragma once
#include "Params.h"

namespace mixaura
{
/** Aparência do dragão (mesmas opções do painel APARÊNCIA DO DRAGÃO). Salva junto com o estado do plugin. */
enum class DragonColor { red, green, blue, ice, white, purple, black };
struct DragonLook
{
    DragonColor color = DragonColor::red;
    bool iceBreath = false;            // false = fogo, true = gelo
    int wings = 0;                     // 0 = suaves, 1 = bater asas, 2 = paradas
    bool tail = true;
};
juce::String colorName (DragonColor);
juce::String colorKey (DragonColor);
DragonColor colorFromKey (const juce::String&);

/**
 * Assistente MIX AURA — interpretador local de pedidos em texto (porta 1:1 de src/ai/assistant.ts).
 * Gera um plano; nada é aplicado sem o usuário clicar em "Aplicar".
 */
struct AssistantPlan
{
    juce::String reply;
    juce::StringArray steps;
    std::function<void (ParamSet&, DragonLook&, int& presetToLoad)> apply; // nulo = nada a fazer
};
AssistantPlan interpret (const juce::String& text, const ParamSet& current);
const juce::StringArray& assistantExamples();
} // namespace mixaura
