#include "VisualEngine.h"
#include <cmath>
#include <algorithm>

using namespace juce;

namespace pulsescope
{
namespace
{
constexpr float kPi = 3.14159265359f;
constexpr float kTwoPi = 6.28318530718f;
constexpr float kCenterX = 800.0f;
constexpr float kCenterY = 432.0f;

constexpr int kStarCount = 130;
constexpr int kMaxSparks = 420;

float barLength (float value)
{
    return 10.0f + value * 174.0f + value * value * 26.0f;
}

float mixFactor (double dt, float tau)
{
    return 1.0f - std::exp (-static_cast<float> (dt) / tau);
}

void approach (float target, float tauAttack, float tauRelease, double dt, float& current)
{
    const float tau = target > current ? tauAttack : tauRelease;
    current += (target - current) * mixFactor (dt, tau);
}
}

VisualEngine::VisualEngine()
    : rng (0x51a7c0de)
{
    reset();
}

void VisualEngine::reset()
{
    rng.setSeed (0x51a7c0de);
    smoothed = Smoothed {};
    timeSeconds = 0.0;
    burstCounter = 0;
    rings.clear();
    sparks.clear();
    stars.clear();
    stars.resize (kStarCount);

    for (auto& star : stars)
        respawnStar (star);

    for (auto& star : stars)
        star.phase = rng.nextFloat() * kTwoPi;
}

void VisualEngine::respawnStar (Star& star)
{
    star.x = rng.nextFloat() * kVirtualWidth;
    star.y = rng.nextFloat() * kVirtualHeight;
    star.size = 0.7f + rng.nextFloat() * rng.nextFloat() * 2.4f;
    star.depth = 0.25f + rng.nextFloat() * 0.75f;
    star.twinkleSpeed = 0.6f + rng.nextFloat() * 2.4f;
    star.phase = rng.nextFloat() * kTwoPi;
    star.hue = rng.nextBool() ? 0.53f : (rng.nextBool() ? 0.76f : 0.89f);
}

void VisualEngine::spawnBurst (const AudioFeatures& features)
{
    const float strength = jlimit (0.25f, 1.0f, features.beatStrength);

    Ring ring;
    ring.radius = 198.0f + smoothed.bass * 30.0f;
    ring.velocity = 420.0f + 580.0f * strength;
    ring.life = 0.95f + 0.38f * strength;
    ring.strength = strength;
    ring.hue = (burstCounter++ % 2 == 0) ? 0.53f : 0.88f;
    rings.push_back (ring);

    const int count = 12 + static_cast<int> (18.0f * strength) + static_cast<int> (8.0f * smoothed.bass);

    for (int i = 0; i < count && static_cast<int> (sparks.size()) < kMaxSparks; ++i)
    {
        Spark spark;
        spark.angle = rng.nextFloat() * kTwoPi;
        spark.radius = 186.0f + rng.nextFloat() * 55.0f;
        spark.velocity = 140.0f + rng.nextFloat() * 430.0f * (0.45f + 0.75f * strength);
        spark.life = 0.50f + rng.nextFloat() * 0.65f;
        spark.spin = (rng.nextFloat() - 0.5f) * 1.6f;
        spark.size = 1.3f + rng.nextFloat() * 2.6f;
        spark.hue = 0.52f + rng.nextFloat() * 0.37f;
        sparks.push_back (spark);
    }
}

void VisualEngine::update (const AudioFeatures& features, double dtSeconds)
{
    const double dt = jlimit (1.0 / 240.0, 0.1, dtSeconds);
    timeSeconds += dt;

    for (int i = 0; i < kNumBands; ++i)
    {
        const float target = features.spectrum[(size_t) i];
        approach (target, 0.018f, 0.14f, dt, smoothed.spectrum[(size_t) i]);

        if (target > smoothed.peaks[(size_t) i])
            smoothed.peaks[(size_t) i] = target;
        else
            smoothed.peaks[(size_t) i] = jmax (smoothed.spectrum[(size_t) i],
                                                smoothed.peaks[(size_t) i] - static_cast<float> (dt) * 0.55f);
    }

    for (int i = 0; i < kWaveformPoints; ++i)
        approach (features.waveform[(size_t) i], 0.028f, 0.028f, dt, smoothed.waveform[(size_t) i]);

    approach (features.bass, 0.012f, 0.19f, dt, smoothed.bass);
    approach (features.mid, 0.02f, 0.18f, dt, smoothed.mid);
    approach (features.treble, 0.02f, 0.18f, dt, smoothed.treble);
    approach (features.energy, 0.02f, 0.25f, dt, smoothed.energy);
    approach (features.rms, 0.03f, 0.3f, dt, smoothed.rms);
    approach (features.centroid, 0.08f, 0.25f, dt, smoothed.centroid);

    if (features.beat)
    {
        smoothed.kick = jmin (1.25f, smoothed.kick + 0.55f + 0.45f * features.beatStrength);
        spawnBurst (features);
    }

    smoothed.kick *= std::exp (-static_cast<float> (dt) / 0.17f);

    if (smoothed.kick < 0.0005f)
        smoothed.kick = 0.0f;

    const float energy = smoothed.energy;
    const float kick = smoothed.kick;

    for (auto& star : stars)
    {
        star.phase += star.twinkleSpeed * static_cast<float> (dt);

        const float dx = star.x - kCenterX;
        const float dy = star.y - kCenterY;
        const float distance = std::sqrt (dx * dx + dy * dy) + 1.0f;
        const float speed = (2.0f + star.depth * 5.0f + energy * energy * 30.0f + kick * 38.0f) * (0.45f + star.depth);
        star.x += dx / distance * speed * static_cast<float> (dt);
        star.y += dy / distance * speed * static_cast<float> (dt);

        if (star.x < -24.0f || star.x > kVirtualWidth + 24.0f || star.y < -24.0f || star.y > kVirtualHeight + 24.0f)
            respawnStar (star);
    }

    for (auto& ring : rings)
    {
        ring.age += static_cast<float> (dt);
        const float remaining = 1.0f - jlimit (0.0f, 1.0f, ring.age / ring.life);
        ring.radius += ring.velocity * (0.35f + 0.65f * remaining) * static_cast<float> (dt);
    }

    rings.erase (std::remove_if (rings.begin(), rings.end(), [](const Ring& r) { return r.age >= r.life; }),
                 rings.end());

    for (auto& spark : sparks)
    {
        spark.age += static_cast<float> (dt);
        const float remaining = 1.0f - jlimit (0.0f, 1.0f, spark.age / spark.life);
        spark.radius += spark.velocity * (0.3f + 0.7f * remaining) * static_cast<float> (dt);
        spark.angle += spark.spin * static_cast<float> (dt);
    }

    sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [](const Spark& s) { return s.age >= s.life; }),
                  sparks.end());
}

void VisualEngine::render (Graphics& g, int width, int height) const
{
    if (width <= 0 || height <= 0)
        return;

    g.setColour (Colours::black);
    g.fillAll();

    // Scale to cover the output and centre the 1600 x 900 virtual canvas.
    const float scale = jmax (static_cast<float> (width) / kVirtualWidth, static_cast<float> (height) / kVirtualHeight);
    const float offsetX = (static_cast<float> (width) - kVirtualWidth * scale) * 0.5f;
    const float offsetY = (static_cast<float> (height) - kVirtualHeight * scale) * 0.5f;

    Graphics::ScopedSaveState saveState (g);
    g.addTransform (AffineTransform::scale (scale).translated (offsetX, offsetY));

    const float t = static_cast<float> (timeSeconds);
    const float bass = smoothed.bass;
    const float kick = smoothed.kick;
    const float energy = jlimit (0.0f, 1.0f, smoothed.energy * 0.72f + bass * 0.28f);
    const float centroidShift = (smoothed.centroid - 0.5f) * 0.05f;
    const float cx = kCenterX;
    const float cy = kCenterY;

    // 1. Deep space background.
    const Colour backgroundA = Colour::fromRGB (8, 9, 27).interpolatedWith (Colour::fromRGB (26, 11, 48), energy * 0.62f);
    ColourGradient background (backgroundA, cx, cy, Colour::fromRGB (1, 2, 7), cx, cy + 900.0f, true);
    g.setGradientFill (background);
    g.fillRect (0.0f, 0.0f, kVirtualWidth, kVirtualHeight);

    // 2. Slowly drifting aurora clouds behind everything.
    struct Blob { float phase, radius, hue, amplitudeX, amplitudeY, speed; };
    static constexpr Blob blobs[] = {
        { 0.2f, 540.0f, 0.53f, 370.0f, 170.0f, 0.21f },
        { 2.1f, 590.0f, 0.88f, 430.0f, 195.0f, 0.17f },
        { 4.3f, 500.0f, 0.72f, 380.0f, 145.0f, 0.25f }
    };

    for (const auto& blob : blobs)
    {
        const float x = cx + std::sin (t * blob.speed + blob.phase) * blob.amplitudeX;
        const float y = cy + std::cos (t * blob.speed * 0.8f + blob.phase * 1.3f) * blob.amplitudeY - 30.0f;
        const float radius = blob.radius * (0.78f + 0.30f * energy + 0.16f * kick);
        const float alpha = (0.075f + 0.13f * energy) * (0.78f + 0.22f * std::sin (t * 0.7f + blob.phase));
        const Colour colour = Colour::fromHSV (blob.hue + centroidShift, 0.82f, 0.95f, 1.0f);

        ColourGradient glow (colour.withAlpha (alpha), x, y, colour.withAlpha (0.0f), x + radius, y, true);
        g.setGradientFill (glow);
        g.fillEllipse (x - radius, y - radius * 0.8f, radius * 2.0f, radius * 1.6f);
    }

    // 3. Star dust, pushed outwards by loudness and kicks.
    for (const auto& star : stars)
    {
        const float twinkle = 0.55f + 0.45f * std::sin (star.phase);
        const float alpha = jlimit (0.06f, 0.85f, (0.20f + 0.42f * star.depth) * twinkle * (0.72f + 0.55f * energy + 0.35f * kick));
        const float radius = star.size * (0.82f + 0.35f * energy);
        const Colour colour = Colour::fromHSV (star.hue, 0.28f, 1.0f, alpha);

        g.setColour (colour);
        g.fillEllipse (star.x - radius, star.y - radius, radius * 2.0f, radius * 2.0f);

        if (star.size > 2.25f)
        {
            g.setColour (colour.withAlpha (alpha * 0.35f));
            g.drawLine (star.x - radius * 3.2f, star.y, star.x + radius * 3.2f, star.y, 1.0f);
            g.drawLine (star.x, star.y - radius * 3.2f, star.x, star.y + radius * 3.2f, 1.0f);
        }
    }

    // 4. Beat shockwaves.
    for (const auto& ring : rings)
    {
        const float progress = jlimit (0.0f, 1.0f, ring.age / ring.life);
        const float alpha = std::pow (1.0f - progress, 1.8f) * (0.35f + 0.5f * ring.strength);
        const Colour colour = Colour::fromHSV (ring.hue, 0.78f, 1.0f, 1.0f);

        g.setColour (colour.withAlpha (alpha * 0.22f));
        g.drawEllipse (cx - ring.radius, cy - ring.radius, ring.radius * 2.0f, ring.radius * 2.0f, 13.0f);
        g.setColour (colour.withAlpha (alpha * 0.55f));
        g.drawEllipse (cx - ring.radius, cy - ring.radius, ring.radius * 2.0f, ring.radius * 2.0f, 4.5f);
        g.setColour (colour.withAlpha (alpha));
        g.drawEllipse (cx - ring.radius, cy - ring.radius, ring.radius * 2.0f, ring.radius * 2.0f, 1.8f);
    }

    // 5. Reactor base rings.
    const float baseRadius = 212.0f + bass * 36.0f + kick * 14.0f;

    g.setColour (Colour::fromHSV (0.55f + centroidShift, 0.45f, 1.0f, 0.13f + 0.10f * energy));
    g.drawEllipse (cx - baseRadius, cy - baseRadius, baseRadius * 2.0f, baseRadius * 2.0f, 1.7f);

    const float innerGuide = baseRadius - 20.0f;
    g.setColour (Colour::fromHSV (0.74f + centroidShift, 0.5f, 1.0f, 0.08f + 0.07f * energy));
    g.drawEllipse (cx - innerGuide, cy - innerGuide, innerGuide * 2.0f, innerGuide * 2.0f, 1.2f);

    // 6. Circular spectrum bars.
    for (int i = 0; i < kNumBands; ++i)
    {
        const float u = (static_cast<float> (i) + 0.5f) / static_cast<float> (kNumBands);
        const float angle = -kPi * 0.5f + u * kTwoPi;
        const float nx = std::cos (angle);
        const float ny = std::sin (angle);

        const float value = smoothed.spectrum[(size_t) i];
        const float peak = smoothed.peaks[(size_t) i];
        const float inner = baseRadius + 5.0f;
        const float outer = inner + barLength (value);
        const float peakRadius = inner + barLength (peak) + 8.0f;

        const float w = 0.5f - 0.5f * std::cos (u * kTwoPi); // 0 at top, 1 at bottom
        const float hue = jlimit (0.0f, 1.0f, 0.515f + 0.365f * w + centroidShift + 0.015f * std::sin (t * 0.35f));
        const Colour bar = Colour::fromHSV (hue, 0.80f + 0.10f * value, 1.0f, 1.0f);

        const float x1 = cx + nx * inner, y1 = cy + ny * inner;
        const float x2 = cx + nx * outer, y2 = cy + ny * outer;

        g.setColour (bar.withAlpha (0.08f + 0.10f * value));
        g.drawLine (x1, y1, x2, y2, 13.0f);

        g.setColour (bar.withAlpha (0.24f + 0.16f * value));
        g.drawLine (x1, y1, x2, y2, 7.0f);

        g.setColour (bar);
        g.drawLine (x1, y1, x2, y2, 4.3f);
        g.fillEllipse (x2 - 2.15f, y2 - 2.15f, 4.3f, 4.3f);

        if (peak > 0.015f)
        {
            const float px = cx + nx * peakRadius;
            const float py = cy + ny * peakRadius;
            const float capAlpha = jlimit (0.0f, 0.95f, 0.30f + 0.65f * peak);
            g.setColour (Colours::white.interpolatedWith (bar, 0.30f).withAlpha (capAlpha));
            g.drawLine (px - nx * 4.0f, py - ny * 4.0f, px + nx * 4.0f, py + ny * 4.0f, 4.2f);
        }
    }

    // 7. Circular oscilloscope around the core.
    const float waveBase = 111.0f + bass * 16.0f + kick * 10.0f;
    Path wavePath;

    for (int i = 0; i < kWaveformPoints; ++i)
    {
        const float u = static_cast<float> (i) / static_cast<float> (kWaveformPoints);
        const float angle = -kPi * 0.5f + u * kTwoPi + t * 0.10f;
        const float radius = waveBase + smoothed.waveform[(size_t) i] * 34.0f;
        const float x = cx + std::cos (angle) * radius;
        const float y = cy + std::sin (angle) * radius;

        if (i == 0)
            wavePath.startNewSubPath (x, y);
        else
            wavePath.lineTo (x, y);
    }

    wavePath.closeSubPath();

    g.setColour (Colour::fromHSV (0.55f + centroidShift, 0.85f, 1.0f, 0.12f + 0.06f * energy));
    g.strokePath (wavePath, PathStrokeType (11.0f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (Colour::fromHSV (0.55f + centroidShift, 0.8f, 1.0f, 0.38f + 0.10f * energy));
    g.strokePath (wavePath, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (Colour::fromRGB (218, 250, 255).withAlpha (0.95f));
    g.strokePath (wavePath, PathStrokeType (2.1f, PathStrokeType::curved, PathStrokeType::rounded));

    // 8. Core glow, rotating arcs and hot centre.
    const float coreRadius = 30.0f + bass * 11.0f + kick * 15.0f;
    const float haloRadius = coreRadius * 4.8f;
    const Colour coreColour = Colour::fromHSV (0.53f + centroidShift * 0.8f, 0.70f, 1.0f, 1.0f);

    ColourGradient halo (coreColour.withAlpha (0.34f + 0.20f * kick), cx, cy,
                         coreColour.withAlpha (0.0f), cx + haloRadius, cy, true);
    g.setGradientFill (halo);
    g.fillEllipse (cx - haloRadius, cy - haloRadius, haloRadius * 2.0f, haloRadius * 2.0f);

    const float arcRadiusA = coreRadius + 25.0f;
    Path arcA, arcB;
    arcA.addCentredArc (cx, cy, arcRadiusA, arcRadiusA, 0.0f, t * 1.75f, t * 1.75f + 1.25f, true);
    arcB.addCentredArc (cx, cy, arcRadiusA + 8.0f, arcRadiusA + 8.0f, 0.0f, t * -1.25f + 2.2f, t * -1.25f + 3.6f, true);

    g.setColour (Colour::fromHSV (0.53f + centroidShift, 0.48f, 1.0f, 0.88f));
    g.strokePath (arcA, PathStrokeType (3.3f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (Colour::fromHSV (0.88f - centroidShift, 0.55f, 1.0f, 0.75f));
    g.strokePath (arcB, PathStrokeType (2.4f, PathStrokeType::curved, PathStrokeType::rounded));

    const Colour edgeColour = Colour::fromHSV (0.53f + centroidShift, 0.72f, 1.0f, 1.0f);
    ColourGradient core (Colours::white, cx - coreRadius * 0.22f, cy - coreRadius * 0.22f,
                         edgeColour, cx + coreRadius, cy, true);
    g.setGradientFill (core);
    g.fillEllipse (cx - coreRadius, cy - coreRadius, coreRadius * 2.0f, coreRadius * 2.0f);

    g.setColour (Colours::white.withAlpha (0.85f));
    g.fillEllipse (cx - coreRadius * 0.34f, cy - coreRadius * 0.34f, coreRadius * 0.68f, coreRadius * 0.68f);

    // 9. Sparks thrown out by beats.
    for (const auto& spark : sparks)
    {
        const float progress = jlimit (0.0f, 1.0f, spark.age / spark.life);
        const float alpha = std::pow (1.0f - progress, 1.35f);
        const float x = cx + std::cos (spark.angle) * spark.radius;
        const float y = cy + std::sin (spark.angle) * spark.radius;
        const float radius = spark.size * (0.7f + 0.3f * (1.0f - progress));
        const Colour colour = Colour::fromHSV (spark.hue, 0.55f, 1.0f, 1.0f);

        g.setColour (colour.withAlpha (alpha * 0.16f));
        g.fillEllipse (x - radius * 3.4f, y - radius * 3.4f, radius * 6.8f, radius * 6.8f);

        g.setColour (colour.withAlpha (alpha));
        g.fillEllipse (x - radius, y - radius, radius * 2.0f, radius * 2.0f);
    }

    // 10. Soft vignette for depth.
    ColourGradient vignette (Colours::transparentBlack, cx, cy,
                             Colours::black.withAlpha (0.74f), cx, cy + 1120.0f, true);
    g.setGradientFill (vignette);
    g.fillRect (0.0f, 0.0f, kVirtualWidth, kVirtualHeight);
}
}
