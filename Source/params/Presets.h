#pragma once
#include "Params.h"

namespace mixaura
{
struct Preset { juce::String name, group; ParamSet params; };

/** Os 30 presets de fábrica — mesmos valores da versão web (src/audio/presets.ts). OUTPUT sempre -6 dB. */
const std::vector<Preset>& factoryPresets();
inline const juce::StringArray kGroups { "Funk", "Trap", juce::String::fromUTF8 ("Outras Vertentes") };
}
