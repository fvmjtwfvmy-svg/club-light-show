#include "PluginEditor.h"

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi;
    constexpr int numTop = 8;      // ruchome głowice na trussie
    constexpr int numFloor = 6;    // belki ze sceny w górę
    constexpr int numScenes = 6;
    constexpr int sceneOrder[numScenes] = { 0, 1, 4, 2, 3, 5 };

    struct Scene
    {
        const char* name;
        juce::uint32 a, b, c;   // paleta
        int motion;             // wzór ruchu belek
        float beamWidth;        // pół-kąt belki (rad)
        float strobe;           // siła błysku na kick
        bool lasers;
        bool sun;
    };

    const Scene scenes[numScenes] = {
        { "Ushuaia Blue",   0xff2a6bff, 0xff00d5ff, 0xffffffff, 0, 0.070f, 0.15f, false, false },
        { "Magenta Night",  0xffff2bd6, 0xff7a2bff, 0xff35f0ff, 1, 0.060f, 0.20f, false, false },
        { "White Strobe",   0xffffffff, 0xffffc86b, 0xff9fc4ff, 2, 0.050f, 0.45f, false, false },
        { "Laser Green",    0xff00ff6a, 0xff00c8ff, 0xff00ff6a, 3, 0.030f, 0.10f, true,  false },
        { "Ibiza Sunset",   0xffff7a1a, 0xffff2d6f, 0xffffd25c, 5, 0.100f, 0.10f, false, true  },
        { "Rainbow Chase",  0xffffffff, 0xffffffff, 0xffffffff, 4, 0.055f, 0.20f, false, false },
    };

    float follow (float cur, float target, float dt, float tauUp, float tauDown)
    {
        const float tau = target > cur ? tauUp : tauDown;
        return cur + (target - cur) * (1.f - std::exp (-dt / tau));
    }

    float topAngle (int motion, int i, double t)
    {
        const float x = (float) i - (float) (numTop - 1) * 0.5f;
        const float tt = (float) std::fmod (t, 64.0);   // 64 beaty = pełna wielokrotność wszystkich okresów
        switch (motion)
        {
            case 0:  return x * 0.11f + 0.45f * std::sin (tt * pi * 0.25f);
            case 1:  return 0.6f * std::sin (tt * pi * 0.5f + (float) i * 0.8f);
            case 2:  return x * 0.035f;
            case 3:  return 0.7f * std::sin (tt * pi * 0.5f - (float) i * 0.6f);
            case 4:  return ((i & 1) ? 1.f : -1.f) * (0.25f + 0.35f * std::sin (tt * pi));
            default: return 0.9f * std::sin (tt * pi * 0.125f + (float) i * 0.4f);
        }
    }

    juce::Colour fixtureColour (const Scene& s, int i, double beatPos)
    {
        if (s.motion == 4)
            return juce::Colour::fromHSV (std::fmod ((float) beatPos * 0.05f + (float) i * 0.125f, 1.f), 0.85f, 1.f, 1.f);
        switch (i % 3)
        {
            case 0:  return juce::Colour (s.a);
            case 1:  return juce::Colour (s.b);
            default: return juce::Colour (s.c);
        }
    }

    void drawBeam (juce::Graphics& g, juce::Point<float> src, float angle, float halfWidth,
                   juce::Colour c, float intensity, bool up, float len, float floorY)
    {
        intensity = juce::jlimit (0.f, 1.4f, intensity);
        if (intensity < 0.02f)
            return;

        const juce::Point<float> dir { std::sin (angle), up ? -std::cos (angle) : std::cos (angle) };
        const juce::Point<float> perp { -dir.y, dir.x };
        const auto tip = src + dir * len;
        const float spread = len * std::tan (halfWidth);

        static const float widthMul[3] = { 1.8f, 1.0f, 0.38f };
        static const float alphaMul[3] = { 0.10f, 0.20f, 0.42f };

        for (int layer = 0; layer < 3; ++layer)
        {
            const float s = spread * widthMul[layer];
            juce::Path p;
            p.startNewSubPath (src);
            p.lineTo (tip + perp * s);
            p.lineTo (tip - perp * s);
            p.closeSubPath();

            const float a = juce::jlimit (0.f, 1.f, alphaMul[layer] * intensity);
            juce::ColourGradient grad (c.withAlpha (a), src, c.withAlpha (0.f), tip, false);
            grad.addColour (0.35, c.withAlpha (a * 0.55f));
            g.setGradientFill (grad);
            g.fillPath (p);
        }

        // plama światła na podłodze
        if (! up && dir.y > 0.25f)
        {
            const float t = (floorY - src.y) / dir.y;
            const float x = src.x + dir.x * t;
            const float rw = juce::jmax (6.f, t * std::tan (halfWidth) * 1.4f);
            juce::ColourGradient spot (c.withAlpha (juce::jlimit (0.f, 1.f, 0.55f * intensity)), x, floorY,
                                       c.withAlpha (0.f), x + rw, floorY, true);
            g.setGradientFill (spot);
            g.fillEllipse (x - rw, floorY - rw * 0.16f, rw * 2.f, rw * 0.32f);
        }

        // soczewka
        const float lr = juce::jmax (6.f, len * 0.018f);
        juce::ColourGradient lens (juce::Colours::white.withAlpha (juce::jlimit (0.f, 1.f, 0.85f * intensity)), src,
                                   c.withAlpha (0.f), src + juce::Point<float> (lr, 0.f), true);
        g.setGradientFill (lens);
        g.fillEllipse (src.x - lr, src.y - lr, lr * 2.f, lr * 2.f);
    }
}

//==============================================================================
ClubLightShowEditor::ClubLightShowEditor (ClubLightShowProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    setResizable (true, true);
    setResizeLimits (480, 270, 3840, 2160);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (16.0 / 9.0);
    setSize (960, 540);

    juce::Random rnd (20260101);
    for (int row = 0; row < 2; ++row)
    {
        const int count = row == 0 ? 46 : 30;
        for (int i = 0; i < count; ++i)
        {
            Person pr;
            pr.x = juce::jlimit (0.01f, 0.99f, ((float) i + rnd.nextFloat() * 0.8f) / (float) count);
            pr.scale = 0.85f + rnd.nextFloat() * 0.35f;
            pr.phase = rnd.nextFloat() * 6.28f;
            pr.row = row;
            pr.hands = rnd.nextFloat() < 0.35f;
            crowd.push_back (pr);
        }
    }

    spectrumS.fill (0.f);
    lastBeatCount = proc.beatCount.load();
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

ClubLightShowEditor::~ClubLightShowEditor()
{
    stopTimer();
}

void ClubLightShowEditor::mouseDown (const juce::MouseEvent&)
{
    manualOffset = (manualOffset + 1) % numScenes;
}

void ClubLightShowEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.001, 0.1, (now - lastTick) * 0.001);
    lastTick = now;
    updateState (dt);
    repaint();
}

void ClubLightShowEditor::updateState (float dt)
{
    const bool alive = (juce::Time::getMillisecondCounter() - proc.lastBlockMs.load()) < 500u;
    playing = alive && proc.hostPlaying.load();
    const bool ppqOk = playing && proc.hostPpqValid.load();

    double bpm = proc.hostBpm.load();
    if (bpm < 40.0 || bpm > 260.0)
        bpm = 128.0;

    elapsed += (double) dt;

    auto tgt = [&] (float v) { return alive ? v : 0.f; };
    bass   = follow (bass,   tgt (proc.bass.load()),   dt, 0.03f, 0.18f);
    lowMid = follow (lowMid, tgt (proc.lowMid.load()), dt, 0.03f, 0.18f);
    mid    = follow (mid,    tgt (proc.mid.load()),    dt, 0.03f, 0.15f);
    high   = follow (high,   tgt (proc.high.load()),   dt, 0.02f, 0.10f);
    for (size_t b = 0; b < spectrumS.size(); ++b)
        spectrumS[b] = follow (spectrumS[b], tgt (proc.spectrum[b].load()), dt, 0.03f, 0.15f);

    // kick -> błysk
    const int bc = proc.beatCount.load();
    if (alive && bc != lastBeatCount)
        flash = 1.f;
    lastBeatCount = bc;
    flash *= std::exp (-dt / 0.14f);

    // zegar beatów: płynny, delikatnie dociągany do pozycji hosta
    beatPos += (double) dt * bpm / 60.0;
    if (ppqOk)
    {
        const double host = proc.hostPpq.load();
        const double err = host - beatPos;
        if (std::abs (err) > 1.0)
            beatPos = host;
        else
            beatPos += err * juce::jmin (1.0, (double) dt * 6.0);
    }

    // zmiana sceny co 8 taktów (32 beaty) - zgrana z frazą utworu
    const int autoSlot = ppqOk ? (int) std::floor (juce::jmax (0.0, proc.hostPpq.load()) / 32.0)
                               : (int) (elapsed / 24.0);
    const int slot = (autoSlot + manualOffset) % numScenes;
    if (slot != sceneSlot)
    {
        sceneSlot = slot;
        sceneT = 0.f;
        flash = 1.f;
    }
    sceneT = juce::jmin (1.f, sceneT + dt / 0.9f);
    sceneBright = sceneT * sceneT * (3.f - 2.f * sceneT);
}

void ClubLightShowEditor::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    const Scene& sc = scenes[sceneOrder[sceneSlot]];
    const juce::Colour ca (sc.a), cb (sc.b), cc (sc.c);

    const float floorY = h * 0.80f, topY = h * 0.075f, cx = w * 0.5f;
    const float beatLen = h * 1.35f;

    float energy = juce::jlimit (0.f, 1.f, 0.55f * bass + 0.5f * flash + 0.25f * mid);
    const bool idle = ! playing && energy < 0.05f;
    const float master = (0.30f + 0.70f * energy) * sceneBright * (idle ? 0.45f : 1.f);

    const int beatIndex = (int) std::floor (beatPos);

    // tło
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff04040d), 0.f, 0.f,
                                             juce::Colour (0xff0b0716), 0.f, h, false));
    g.fillAll();

    // mgła/haze od góry
    g.setGradientFill (juce::ColourGradient (ca.withAlpha (0.22f * master), cx, 0.f,
                                             ca.withAlpha (0.f), cx, h * 0.95f, true));
    g.fillRect (0.f, 0.f, w, h);

    // słońce (Ibiza) albo pulsujący pierścień
    const float sunY = h * 0.58f;
    const float sunR = h * 0.19f * (1.f + 0.06f * bass + 0.08f * flash);
    if (sc.sun)
    {
        g.setGradientFill (juce::ColourGradient (cb.withAlpha (0.55f * master), cx, sunY,
                                                 cb.withAlpha (0.f), cx + sunR * 2.2f, sunY, true));
        g.fillEllipse (cx - sunR * 2.2f, sunY - sunR * 2.2f, sunR * 4.4f, sunR * 4.4f);
        g.setGradientFill (juce::ColourGradient (cc.withAlpha (0.95f * master), cx, sunY - sunR,
                                                 cb.withAlpha (0.95f * master), cx, sunY + sunR, false));
        g.fillEllipse (cx - sunR, sunY - sunR, sunR * 2.f, sunR * 2.f);
    }
    else
    {
        g.setColour (cc.withAlpha (0.35f * master));
        g.drawEllipse (cx - sunR, sunY - sunR, sunR * 2.f, sunR * 2.f, juce::jmax (2.f, h * 0.006f));
        g.setColour (cb.withAlpha (0.20f * master));
        g.drawEllipse (cx - sunR * 0.7f, sunY - sunR * 0.7f, sunR * 1.4f, sunR * 1.4f, juce::jmax (1.5f, h * 0.004f));
    }

    // ściana LED - słupki widma
    {
        const float x0 = w * 0.14f, span = w * 0.72f;
        const float bw = span / (float) ClubLightShowProcessor::numSpectrumBands;
        g.setColour (cb.withAlpha (0.30f * master));
        for (size_t b = 0; b < spectrumS.size(); ++b)
        {
            const float bh = spectrumS[b] * h * 0.30f;
            g.fillRect (x0 + (float) b * bw + bw * 0.15f, floorY - bh, bw * 0.7f, bh);
        }
    }

    // truss
    g.setColour (juce::Colour (0xff15151c));
    g.fillRect (0.f, topY - h * 0.012f, w, h * 0.012f);

    // belki z góry
    for (int i = 0; i < numTop; ++i)
    {
        const float x = w * (0.08f + 0.84f * (float) i / (float) (numTop - 1));
        const float pulse = ((i + beatIndex) & 1) ? flash : bass;
        const float inten = master * (0.55f + 0.6f * pulse) * 1.2f;
        const float width = sc.beamWidth * (0.85f + 0.35f * bass);
        drawBeam (g, { x, topY }, topAngle (sc.motion, i, beatPos), width,
                  fixtureColour (sc, i, beatPos), inten, false, beatLen, floorY);
    }

    // belki ze sceny w górę
    for (int j = 0; j < numFloor; ++j)
    {
        const float x = w * (0.10f + 0.80f * (float) j / (float) (numFloor - 1));
        const float ang = 0.55f * std::sin ((float) std::fmod (beatPos, 64.0) * pi * 0.5f + (float) j * 1.1f);
        const float pulse = ((j + beatIndex) & 1) ? bass : flash;
        drawBeam (g, { x, floorY }, ang, sc.beamWidth * 0.6f,
                  fixtureColour (sc, j + 1, beatPos), master * (0.4f + 0.6f * pulse), true, h * 1.0f, floorY);
    }

    // lasery
    if (sc.lasers)
    {
        const int n = 16;
        const float t = (float) std::fmod (beatPos, 64.0);
        const float fan = 0.5f + 0.5f * std::sin (t * pi * 0.5f);
        const float sweep = 0.4f * std::sin (t * pi * 0.25f);
        for (int k = 0; k < n; ++k)
        {
            const float a = ((float) k - (float) (n - 1) * 0.5f) * 0.075f * (0.4f + fan) + sweep;
            const juce::Point<float> src { cx, topY };
            const juce::Point<float> tip { cx + std::sin (a) * h * 1.6f, topY + std::cos (a) * h * 1.6f };
            g.setColour (cc.withAlpha (0.12f * master));
            g.drawLine (juce::Line<float> (src, tip), juce::jmax (4.f, h * 0.008f));
            g.setColour (cc.withAlpha (juce::jmin (1.f, 0.85f * master)));
            g.drawLine (juce::Line<float> (src, tip), juce::jmax (1.2f, h * 0.0022f));
        }
    }

    // podłoga sceny
    g.setGradientFill (juce::ColourGradient (ca.withAlpha (0.10f * master), cx, floorY,
                                             juce::Colour (0xff050508), cx, h, false));
    g.fillRect (0.f, floorY, w, h - floorY);

    // stół DJ-a + sylwetka
    {
        const juce::Colour dark (0xff030305);
        const float boothW = w * 0.20f, boothTop = floorY - h * 0.045f, boothH = h * 0.09f;
        const float headY = floorY - h * 0.145f, headR = h * 0.022f;

        g.setColour (dark);
        g.fillRoundedRectangle (cx - h * 0.037f, headY + headR * 0.8f, h * 0.074f, boothTop - headY - headR * 0.5f, h * 0.02f);
        g.fillEllipse (cx - headR, headY - headR, headR * 2.f, headR * 2.f);

        const float armY = floorY - h * 0.12f;
        const float handY = boothTop - flash * h * 0.05f;
        g.drawLine (cx - h * 0.034f, armY, cx - h * 0.075f, handY, h * 0.013f);
        g.drawLine (cx + h * 0.034f, armY, cx + h * 0.075f, handY, h * 0.013f);

        g.setColour (juce::Colour (0xff0b0b12));
        g.fillRoundedRectangle (cx - boothW * 0.5f, boothTop, boothW, boothH, h * 0.006f);
        g.setColour (cc.withAlpha (juce::jlimit (0.f, 1.f, (0.25f + 0.6f * flash) * sceneBright)));
        g.fillRect (cx - boothW * 0.46f, boothTop + boothH * 0.30f, boothW * 0.92f, h * 0.008f);
    }

    // publika (sylwetki)
    {
        const juce::Colour silhouette (0xff040408);
        for (const auto& p : crowd)
        {
            const float rowScale = p.row == 0 ? 0.8f : 1.2f;
            const float baseY = p.row == 0 ? floorY + (h - floorY) * 0.55f : h * 1.02f;
            const float r = h * 0.026f * rowScale * p.scale;
            const float bob = std::abs (std::sin ((float) std::fmod (beatPos, 64.0) * pi + p.phase))
                              * h * 0.014f * (0.25f + bass);
            const float px = p.x * w;
            const float headY = baseY - r * 3.6f - bob;

            g.setColour (silhouette);
            g.fillEllipse (px - r, headY - r, r * 2.f, r * 2.f);
            g.fillRoundedRectangle (px - r * 1.5f, headY + r * 0.9f, r * 3.f, h - (headY + r * 0.9f) + 2.f, r * 0.8f);

            if (p.hands)
            {
                const float up = 0.35f + 0.65f * energy;
                g.drawLine (px - r * 1.2f, headY + r * 1.4f, px - r * 2.3f, headY - r * (1.2f + 2.6f * up), r * 0.5f);
                g.drawLine (px + r * 1.2f, headY + r * 1.4f, px + r * 2.3f, headY - r * (1.2f + 2.6f * up), r * 0.5f);
            }
        }
    }

    // pojedynczy błysk na kicku / zmianie sceny (celowo bez szybkiego strobowania)
    const float st = juce::jmin (0.35f, sc.strobe * flash * flash);
    if (st > 0.01f)
    {
        g.setColour (juce::Colours::white.withAlpha (st));
        g.fillAll();
    }
}
