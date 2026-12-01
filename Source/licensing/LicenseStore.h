#pragma once
#include <juce_core/juce_core.h>

namespace mixaura::licensing
{
class LicenseStore
{
public:
    static juce::File file();
    static juce::String load();
    static bool activate (const juce::String& token, juce::String& status);
};
}
