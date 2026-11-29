#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

namespace mixaura::ui
{
/**
 * Painel superior: dragão vivo (respiração, cabeça, asas, rabo, piscada e brilho dos olhos),
 * fumaça escura orbitando e fogo de partículas que reage à voz — porta de Hero.tsx + fire.ts.
 * Renderizado por software com mistura aditiva (equivalente ao 'lighter' do Canvas).
 */
class DragonHero : public juce::Component, private juce::Timer
{
public:
    explicit DragonHero (std::function<float()> level);
    void setLook (const DragonLook&);
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr float aspect = 1400.0f / 390.0f;

private:
    struct Sprite { int n = 0; std::vector<float> rgba; };   // RGBA pré-multiplicado
    struct Particle { float x, y, vx, vy, age, life, size, seed; bool spark; };
    struct Ember { float x, y, v, s, ph, a; };
    struct SpriteSet { Sprite core, yellow, orange, red, smoke, spark; };

    void timerCallback() override;
    void rebuildImages();
    void buildSprites();
    void renderFrame();
    void spawn (int n);
    void stamp (juce::Image::BitmapData&, const Sprite&, float x, float y, float w, float h, float alpha, bool additive);
    static Sprite makeSprite (std::initializer_list<std::pair<float, juce::Colour>> stops, int r, const ColorMatrix* cm);

    std::function<float()> level;
    DragonLook look;
    juce::Image source, base, partHead, partWingL, partWingR, partTail, smokeImg, frame;
    SpriteSet fire, ice;
    std::vector<Particle> ps;
    std::vector<Ember> embers;
    juce::Random rnd;
    float lvl = 0, t = 0, carry = 0; double last = 0, clock = 0;
    int W = 0, H = 0;
};
} // namespace mixaura::ui
