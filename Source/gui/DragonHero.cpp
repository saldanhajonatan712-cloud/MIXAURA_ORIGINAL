#include "DragonHero.h"
#include "BinaryData.h"

namespace mixaura::ui
{
static constexpr float kMouthX = 0.578f, kMouthY = 0.215f, kDir = 0.18f;
static constexpr int kMax = 520;

DragonHero::DragonHero (std::function<float()> lv) : level (std::move (lv))
{
    source = juce::ImageCache::getFromMemory (BinaryData::dragon_jpg, BinaryData::dragon_jpgSize);
    setOpaque (false);
    buildSprites();
    last = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (50);
}

void DragonHero::setLook (const DragonLook& l)
{
    const bool colorChanged = l.color != look.color;
    look = l;
    if (colorChanged) { buildSprites(); rebuildImages(); }
}

DragonHero::Sprite DragonHero::makeSprite (std::initializer_list<std::pair<float, juce::Colour>> stops, int r, const ColorMatrix* cm)
{
    Sprite s; s.n = r * 2; s.rgba.assign ((size_t) (s.n * s.n * 4), 0.0f);
    std::vector<std::pair<float, juce::Colour>> st (stops);
    if (cm) for (auto& p : st) p.second = cm->apply (p.second);
    for (int y = 0; y < s.n; ++y)
        for (int x = 0; x < s.n; ++x)
        {
            const float d = std::sqrt ((x + 0.5f - r) * (x + 0.5f - r) + (y + 0.5f - r) * (y + 0.5f - r)) / (float) r;
            if (d >= 1) continue;
            juce::Colour c = st.back().second;
            for (size_t i = 0; i + 1 < st.size(); ++i)
                if (d >= st[i].first && d <= st[i + 1].first)
                {
                    const float f = (d - st[i].first) / std::max (1e-4f, st[i + 1].first - st[i].first);
                    c = st[i].second.interpolatedWith (st[i + 1].second, f); break;
                }
            const float a = c.getFloatAlpha();
            float* p = &s.rgba[(size_t) ((y * s.n + x) * 4)];
            p[0] = c.getFloatRed() * a; p[1] = c.getFloatGreen() * a; p[2] = c.getFloatBlue() * a; p[3] = a;
        }
    return s;
}

void DragonHero::buildSprites()
{
    using C = juce::Colour;
    auto rgba = [] (int r, int g, int b, float a) { return C ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); };
    const auto cm = matrixFor (look.color);
    const ColorMatrix* m = cm.identity ? nullptr : &cm;    // o filtro do tema também tinge o fogo (como no CSS)
    fire.core   = makeSprite ({ { 0, rgba (255, 255, 230, 1) }, { 0.3f, rgba (255, 230, 120, .8f) }, { 1, rgba (255, 200, 60, 0) } }, 64, m);
    fire.yellow = makeSprite ({ { 0, rgba (255, 220, 90, .9f) }, { 0.5f, rgba (255, 170, 30, .45f) }, { 1, rgba (255, 140, 0, 0) } }, 64, m);
    fire.orange = makeSprite ({ { 0, rgba (255, 130, 20, .8f) }, { 0.5f, rgba (240, 80, 10, .35f) }, { 1, rgba (200, 40, 0, 0) } }, 64, m);
    fire.red    = makeSprite ({ { 0, rgba (200, 40, 10, .55f) }, { 0.6f, rgba (120, 15, 5, .2f) }, { 1, rgba (60, 0, 0, 0) } }, 64, m);
    fire.smoke  = makeSprite ({ { 0, rgba (10, 6, 4, .35f) }, { 1, rgba (0, 0, 0, 0) } }, 64, m);
    fire.spark  = makeSprite ({ { 0, rgba (255, 240, 180, 1) }, { 0.4f, rgba (255, 170, 40, .6f) }, { 1, rgba (255, 120, 0, 0) } }, 8, m);
    // sopro de gelo: o CSS desfaz o filtro do tema no canvas, então as cores do gelo ficam puras
    ice.core   = makeSprite ({ { 0, rgba (245, 252, 255, 1) }, { 0.3f, rgba (200, 240, 255, .8f) }, { 1, rgba (160, 220, 255, 0) } }, 64, nullptr);
    ice.yellow = makeSprite ({ { 0, rgba (190, 235, 255, .85f) }, { 0.5f, rgba (120, 200, 255, .4f) }, { 1, rgba (80, 170, 255, 0) } }, 64, nullptr);
    ice.orange = makeSprite ({ { 0, rgba (110, 190, 255, .7f) }, { 0.5f, rgba (60, 140, 240, .3f) }, { 1, rgba (30, 90, 200, 0) } }, 64, nullptr);
    ice.red    = makeSprite ({ { 0, rgba (60, 110, 200, .45f) }, { 0.6f, rgba (30, 60, 140, .18f) }, { 1, rgba (10, 20, 60, 0) } }, 64, nullptr);
    ice.smoke  = makeSprite ({ { 0, rgba (220, 240, 255, .18f) }, { 1, rgba (200, 230, 255, 0) } }, 64, nullptr);
    ice.spark  = makeSprite ({ { 0, rgba (255, 255, 255, 1) }, { 0.4f, rgba (190, 235, 255, .6f) }, { 1, rgba (120, 200, 255, 0) } }, 8, nullptr);
}

void DragonHero::resized()
{
    W = std::max (1, getWidth()); H = std::max (1, getHeight());
    rebuildImages();
}

/** Recorta as partes animadas com as mesmas máscaras radiais do CSS (.part-head, .part-wing-l, ...). */
void DragonHero::rebuildImages()
{
    if (W < 2 || H < 2 || ! source.isValid()) return;
    base = juce::Image (juce::Image::ARGB, W, H, true);
    {
        juce::Graphics g (base);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        const float iw = W * 1.143f, ih = iw * (float) source.getHeight() / (float) source.getWidth();
        g.drawImage (source, juce::Rectangle<float> (-W * 0.0715f, -ih * 0.066f, iw, ih));
    }
    matrixFor (look.color).applyTo (base);

    auto masked = [this] (float rx, float ry, float cx, float cy, float solid)
    {
        juce::Image img = base.createCopy();
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const float dx = (x - cx * W) / (rx * W), dy = (y - cy * H) / (ry * H), d = std::sqrt (dx * dx + dy * dy);
                const float a = d <= solid ? 1.0f : d >= 1 ? 0.0f : 1.0f - (d - solid) / (1 - solid);
                auto* p = (juce::PixelARGB*) bd.getPixelPointer (x, y);
                p->multiplyAlpha (a);
            }
        return img;
    };
    partHead  = masked (0.09f, 0.22f, 0.564f, 0.17f, 0.55f);
    partWingL = masked (0.20f, 0.42f, 0.24f, 0.30f, 0.60f);
    partWingR = masked (0.20f, 0.42f, 0.76f, 0.30f, 0.60f);
    partTail  = masked (0.14f, 0.22f, 0.66f, 0.80f, 0.50f);
    frame = juce::Image (juce::Image::ARGB, W, H, true);
    smokeImg = juce::Image (juce::Image::ARGB, std::max (2, W / 4), std::max (2, H / 4), true);
    ps.clear(); embers.clear();
}

void DragonHero::spawn (int n)
{
    const float mx = kMouthX * W, my = kMouthY * H, unit = W / 1000.0f;
    for (int i = 0; i < n && (int) ps.size() < kMax; ++i)
    {
        const bool spark = rnd.nextFloat() < 0.06f + lvl * 0.08f;
        const float a = kDir + (rnd.nextFloat() - 0.5f) * (spark ? 0.9f : 0.35f);
        const float sp = (3.2f + rnd.nextFloat() * 2.2f) * (1.05f + lvl * 0.9f) * unit;
        ps.push_back ({ mx + (rnd.nextFloat() - 0.5f) * 3 * unit, my + (rnd.nextFloat() - 0.5f) * 3 * unit, std::cos (a) * sp, std::sin (a) * sp, 0,
                        (spark ? 50 : 34 + rnd.nextFloat() * 22) * (0.8f + lvl * 0.6f), (3 + rnd.nextFloat() * 4) * unit * (0.8f + lvl * 0.5f), rnd.nextFloat() * 100, spark });
    }
}

void DragonHero::stamp (juce::Image::BitmapData& bd, const Sprite& s, float x, float y, float w, float h, float alpha, bool additive)
{
    if (alpha <= 0.002f || w < 0.5f) return;
    const int x0 = std::max (0, (int) x), y0 = std::max (0, (int) y), x1 = std::min (bd.width, (int) (x + w) + 1), y1 = std::min (bd.height, (int) (y + h) + 1);
    const float sx = s.n / w, sy = s.n / h;
    for (int py = y0; py < y1; ++py)
    {
        const int v = juce::jlimit (0, s.n - 1, (int) ((py + 0.5f - y) * sy));
        for (int px = x0; px < x1; ++px)
        {
            const int u = juce::jlimit (0, s.n - 1, (int) ((px + 0.5f - x) * sx));
            const float* src = &s.rgba[(size_t) ((v * s.n + u) * 4)];
            if (src[3] <= 0) continue;
            auto* d = (juce::PixelARGB*) bd.getPixelPointer (px, py);
            float r = d->getRed() / 255.0f, g = d->getGreen() / 255.0f, b = d->getBlue() / 255.0f, a = d->getAlpha() / 255.0f;
            if (additive) { r += src[0] * alpha; g += src[1] * alpha; b += src[2] * alpha; a += src[3] * alpha; }
            else { const float k = 1 - src[3] * alpha; r = src[0] * alpha + r * k; g = src[1] * alpha + g * k; b = src[2] * alpha + b * k; a = src[3] * alpha + a * k; }
            a = std::min (1.0f, a);
            d->setARGB ((juce::uint8) (a * 255), (juce::uint8) (std::min (a, r) * 255), (juce::uint8) (std::min (a, g) * 255), (juce::uint8) (std::min (a, b) * 255));
        }
    }
}

/** curva com quadros-chave e easing (como as @keyframes ease-in-out do CSS) */
static float keyframes (float phase, std::initializer_list<std::pair<float, float>> k)
{
    std::vector<std::pair<float, float>> v (k);
    for (size_t i = 0; i + 1 < v.size(); ++i)
        if (phase >= v[i].first && phase <= v[i + 1].first)
        {
            float f = (phase - v[i].first) / std::max (1e-4f, v[i + 1].first - v[i].first);
            f = f * f * (3 - 2 * f);
            return v[i].second + (v[i + 1].second - v[i].second) * f;
        }
    return v.back().second;
}
static float ph (double clock, double period, double offset = 0) { return (float) std::fmod (clock / period + offset + 1000.0, 1.0); }

void DragonHero::renderFrame()
{
    if (! base.isValid() || ! frame.isValid()) return;
    frame.clear (frame.getBounds());
    const float w = (float) W, h = (float) H;
    {
        juce::Graphics g (frame);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.fillAll (Theme::c (24, 25, 6));
        // respiração do corpo inteiro (.dragon-body: 4.2 s, origem 50% 60%)
        const float b = keyframes (ph (clock, 4.2), { { 0, 0 }, { 0.45f, 1 }, { 1, 0 } });
        const auto body = juce::AffineTransform::scale (1 + 0.012f * b, 1 + 0.02f * b, w * 0.5f, h * 0.6f).translated (0, -0.003f * h * b);
        g.drawImageTransformed (base, body);
        auto rot = [&] (float deg, float ox, float oy, float tx = 0, float ty = 0)
        { return juce::AffineTransform::rotation (juce::degreesToRadians (deg), ox * w, oy * h).translated (tx * w, ty * h).followedBy (body); };
        // asas (4.2 s; "bater asas" = 1.1 s; "paradas" = sem animação)
        if (look.wings != 2)
        {
            const double period = look.wings == 1 ? 1.1 : 4.2;
            const float k = keyframes (ph (clock, period), { { 0, 0 }, { 0.45f, 1 }, { 1, 0 } });
            g.drawImageTransformed (partWingL, rot (-1.4f * k, 0.44f, 0.30f));
            g.drawImageTransformed (partWingR, rot (1.4f * k, 0.57f, 0.31f));
        }
        if (look.tail) g.drawImageTransformed (partTail, rot (1.2f * keyframes (ph (clock, 5.1), { { 0, 0 }, { 0.5f, 1 }, { 1, 0 } }), 0.51f, 0.67f));
        // cabeça (6.3 s)
        const float hp = ph (clock, 6.3);
        const float hr = keyframes (hp, { { 0, 0 }, { 0.3f, -0.9f }, { 0.65f, 0.6f }, { 1, 0 } });
        const float hx = keyframes (hp, { { 0, 0 }, { 0.3f, 0.0015f }, { 0.65f, -0.001f }, { 1, 0 } });
        const float hy = keyframes (hp, { { 0, 0 }, { 0.3f, -0.004f }, { 0.65f, 0.002f }, { 1, 0 } });
        g.drawImageTransformed (partHead, rot (hr, 0.5f, 0.5f, hx, hy));

        // fumaça escura orbitando (máscara deixa o centro do dragão limpo)
        smokeImg.clear (smokeImg.getBounds());
        {
            juce::Graphics sg (smokeImg);
            const float sw = (float) smokeImg.getWidth(), sh = (float) smokeImg.getHeight();
            struct S { double orbit; bool b; bool rev; double breathe, off; float ww, hh; };
            const S layers[] { { 26, false, false, 7, 0, 0.46f, 1.1f }, { 34, true, false, 9, -3, 0.46f, 1.1f }, { 41, false, true, 11, -5, 0.60f, 0.8f }, { 22, true, true, 6, -2, 0.46f, 1.1f } };
            for (auto& l : layers)
            {
                float ang = ph (clock, l.orbit) * juce::MathConstants<float>::twoPi * (l.rev ? -1.0f : 1.0f) + (l.b ? juce::MathConstants<float>::pi : 0.0f);
                const float ew = l.ww * sw, eh = l.hh * sh, rad = (l.b ? 0.52f : 0.46f) * ew;
                const float cx = sw * (0.27f + l.ww / 2) + std::cos (ang) * rad, cy = sh * (-0.05f + l.hh / 2) + std::sin (ang) * rad;
                const float scx = l.b ? 0.9f : 1.1f, scy = l.b ? 1.15f : 0.9f;
                const float op = 0.55f + 0.4f * (0.5f - 0.5f * std::cos (ph (clock, l.breathe, l.off / l.breathe) * juce::MathConstants<float>::twoPi));
                auto e = juce::Rectangle<float> (ew * scx, eh * scy).withCentre ({ cx, cy });
                juce::ColourGradient rg (juce::Colours::black.withAlpha (0.85f * op), e.getCentreX(), e.getCentreY(), juce::Colours::transparentBlack, e.getCentreX() + e.getWidth() * 0.5f, e.getCentreY(), true);
                rg.addColour (0.45 / 0.7, juce::Colours::black.withAlpha (0.45f * op));
                sg.setGradientFill (rg); sg.fillEllipse (e);
            }
        }
        {
            juce::Image::BitmapData sd (smokeImg, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < sd.height; ++y)
                for (int x = 0; x < sd.width; ++x)
                {
                    const float dx = ((float) x / sd.width - 0.52f) / 0.30f, dy = ((float) y / sd.height - 0.45f) / 0.45f, d = std::sqrt (dx * dx + dy * dy);
                    ((juce::PixelARGB*) sd.getPixelPointer (x, y))->multiplyAlpha (juce::jlimit (0.0f, 1.0f, (d - 0.3f) / 0.5f));
                }
        }
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (smokeImg, juce::Rectangle<float> (0, 0, w, h));

        // olho: brilho pulsante + piscada
        const juce::Point<float> eye (0.556f * w, 0.146f * h);
        const float glow = 0.75f + 0.75f * (0.5f - 0.5f * std::cos (ph (clock, 4.8) * juce::MathConstants<float>::twoPi));
        const float blinkP = ph (clock, 5.3), blink = (blinkP > 0.93f && blinkP < 0.97f) ? 0.05f : 1.0f;
        const float er = 0.008f * w;
        auto eyeCol = [&] (float hh, float s, float l, float a) { return look.iceBreath ? Theme::c (hh + 180, s, l, a) : Theme::c (hh, s, l, a); };
        juce::ColourGradient eg (eyeCol (50, 100, 75, std::min (1.0f, 0.8f * glow)), eye.x, eye.y, juce::Colours::transparentBlack, eye.x + er * 1.4f, eye.y, true);
        eg.addColour (0.4 / 0.7, eyeCol (40, 100, 55, 0.6f * glow));
        g.setGradientFill (eg);
        g.fillEllipse (juce::Rectangle<float> (er * 2.8f, er * 2.8f * blink).withCentre (eye));
        const float bp = ph (clock, 6.5);
        if (bp > 0.94f)
        {
            const float k = bp < 0.965f ? (bp - 0.94f) / 0.025f : 1 - (bp - 0.965f) / 0.035f;
            g.setColour (Theme::c (24, 30, 6, 0.95f * k));
            g.fillEllipse (juce::Rectangle<float> (0.036f * w, 0.03f * h * std::max (0.1f, k)).withCentre (eye));
        }
    }

    // ---- fogo / gelo por partículas (mistura aditiva) ----
    const auto& S = look.iceBreath ? ice : fire;
    const bool isIce = look.iceBreath;
    juce::Image::BitmapData bd (frame, juce::Image::BitmapData::readWrite);
    const float mx = kMouthX * w, my = kMouthY * h;
    const float idle = 0.55f + 0.25f * std::sin (t * 0.045f) + 0.2f * std::max (0.0f, std::sin (t * 0.013f));
    const float flick = 0.85f + rnd.nextFloat() * 0.15f, lr = w * (0.07f + idle * 0.03f + lvl * 0.08f);
    stamp (bd, S.orange, mx - lr * 0.6f, my - lr, lr * 2, lr * 2, (0.25f + lvl * 0.35f) * flick, true);
    for (auto& p : ps)
    {
        const float k = p.age / p.life;
        if (p.spark) { const float s = 3 + (1 - k) * 3; stamp (bd, S.spark, p.x - s, p.y - s, s * 2, s * 2, 1 - k, true); continue; }
        const float size = p.size * (0.5f + k * 2.2f);
        const Sprite* img = &S.core; bool add = true;
        if (k > 0.75f) { img = &S.smoke; add = isIce; }
        else img = k < 0.07f ? &S.core : k < 0.3f ? &S.yellow : k < 0.55f ? &S.orange : &S.red;
        const float a = k > 0.75f ? (1 - k) * 2 : std::min (0.85f, (1 - k) * 1.2f) * (k < 0.05f ? k * 20 : 1.0f);
        stamp (bd, *img, p.x - size, p.y - size, size * 2, size * 2, a, add);
    }
    for (auto& e : embers)
    {
        const float a = e.a * (isIce ? 0.8f : std::min (1.0f, e.y / (h * 0.5f))) * (0.6f + 0.4f * std::sin (t * 0.2f + e.ph));
        stamp (bd, S.spark, e.x - e.s * 2, e.y - e.s * 2, e.s * 4, e.s * 4, a, true);
    }
}

void DragonHero::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) std::min (3.0, (now - last) / 16.67); clock += (now - last) / 1000.0; last = now;
    if (W < 2 || ! isVisible()) return;
    t += dt;
    const float target = std::min (1.0f, level() * 6);
    lvl += (target - lvl) * (target > lvl ? 0.35f : 0.08f) * dt;  // sobe rápido, desce natural
    const float idle = 0.55f + 0.25f * std::sin (t * 0.045f) + 0.2f * std::max (0.0f, std::sin (t * 0.013f));
    carry += (5 + idle * 4 + lvl * 10) * dt;
    const int n = (int) std::floor (carry); carry -= (float) n; spawn (n);
    for (size_t i = ps.size(); i-- > 0;)
    {
        auto& p = ps[i]; p.age += dt;
        const float k = p.age / p.life;
        if (k >= 1) { ps.erase (ps.begin() + (long) i); continue; }
        p.vx += std::sin (p.seed + t * 0.21f + p.y * 0.05f) * 0.06f * dt;          // turbulência
        p.vy += (std::cos (p.seed * 1.3f + t * 0.17f + p.x * 0.04f) * 0.07f - 0.045f * k) * dt; // empuxo
        p.vx *= 1 - 0.022f * dt; p.vy *= 1 - 0.022f * dt;
        p.x += p.vx * dt; p.y += p.vy * dt;
    }
    const bool isIce = look.iceBreath;
    if (embers.size() < 46 && rnd.nextFloat() < 0.5f * dt)
        embers.push_back ({ rnd.nextFloat() * W, (float) H + 4, 0.25f + rnd.nextFloat() * 0.6f, 1 + rnd.nextFloat() * 2.2f, rnd.nextFloat() * 6, 0.5f + rnd.nextFloat() * 0.5f });
    for (size_t i = embers.size(); i-- > 0;)
    {
        auto& e = embers[i];
        e.y += (isIce ? e.v * 0.8f : -e.v) * dt;
        if (isIce && e.y > H + 6) e.y = -4;
        e.x += std::sin (t * 0.03f + e.ph) * 0.35f * dt;
        if (! isIce && e.y < -6) embers.erase (embers.begin() + (long) i);
    }
    renderFrame();
    repaint();
}

void DragonHero::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    juce::Path clip; clip.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 12, 12, true, true, false, false);
    g.reduceClipRegion (clip);
    if (frame.isValid()) g.drawImageAt (frame, 0, 0);
    // degradê inferior para o fundo (como o h-1/4 from-card)
    auto bottom = r.removeFromBottom (r.getHeight() / 4);
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, 0, bottom.getY(), Theme::c (24, 25, 6), 0, bottom.getBottom(), false));
    g.fillRect (bottom);
}
} // namespace mixaura::ui
