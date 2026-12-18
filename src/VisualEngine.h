#pragma once

#include <juce_graphics/juce_graphics.h>
#include <vector>
#include "AudioAnalyzer.h"

namespace pulsescope
{
/**
 * Renders the audio-reactive "neon reactor" scene.
 *
 * The engine keeps its own animation clock, so the same engine instance produces
 * the live preview and the deterministic offline export. Call update() once per
 * frame with the newest audio features, then render() into any size.
 */
class VisualEngine
{
public:
    static constexpr float kVirtualWidth = 1600.0f;
    static constexpr float kVirtualHeight = 900.0f;

    VisualEngine();

    void reset();
    void update (const AudioFeatures& features, double dtSeconds);

    /** Draws the current scene. The canvas is scaled and centre-cropped to fill width x height. */
    void render (juce::Graphics& g, int width, int height) const;

    float getEnergy() const noexcept { return smoothed.energy; }
    float getBass() const noexcept { return smoothed.bass; }
    double getTime() const noexcept { return timeSeconds; }

private:
    struct Star
    {
        float x = 0.0f, y = 0.0f;
        float size = 1.0f;
        float depth = 0.5f;
        float phase = 0.0f;
        float twinkleSpeed = 1.0f;
        float hue = 0.55f;
    };

    struct Ring
    {
        float radius = 0.0f;
        float velocity = 0.0f;
        float age = 0.0f;
        float life = 1.0f;
        float strength = 0.5f;
        float hue = 0.55f;
    };

    struct Spark
    {
        float angle = 0.0f;
        float radius = 0.0f;
        float velocity = 0.0f;
        float age = 0.0f;
        float life = 1.0f;
        float spin = 0.0f;
        float size = 2.0f;
        float hue = 0.55f;
    };

    struct Smoothed
    {
        std::array<float, kNumBands> spectrum {};
        std::array<float, kNumBands> peaks {};
        std::array<float, kWaveformPoints> waveform {};
        float bass = 0.0f;
        float mid = 0.0f;
        float treble = 0.0f;
        float energy = 0.0f;
        float rms = 0.0f;
        float centroid = 0.5f;
        float kick = 0.0f;
    };

    void spawnBurst (const AudioFeatures& features);
    void respawnStar (Star& star);

    juce::Random rng;
    Smoothed smoothed;
    std::vector<Star> stars;
    std::vector<Ring> rings;
    std::vector<Spark> sparks;
    double timeSeconds = 0.0;
    int burstCounter = 0;
};
}
