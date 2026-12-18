#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <vector>

namespace demo
{
inline constexpr double kPi = 3.14159265358979323846;

inline float softClip (float x)
{
    return std::tanh (x * 1.15f) / std::tanh (1.15f);
}

/** A small deterministic synth: four-on-the-floor kick, bass, pad, arp, snare and hats. */
inline std::vector<float> makeDemoTrack (double seconds, double sampleRate)
{
    using namespace juce;

    const int numFrames = static_cast<int> (std::llround (seconds * sampleRate));
    std::vector<float> audio (static_cast<size_t> (numFrames) * 2u, 0.0f);

    const double bpm = 124.0;
    const double beat = 60.0 / bpm;
    const double sixteenth = beat / 4.0;

    // Am, F, C, G (one bar each)
    const double bassRoots[4] = { 55.0, 43.65, 65.41, 49.0 };
    const double padNotes[4][3] = {
        { 220.00, 261.63, 329.63 },
        { 174.61, 220.00, 261.63 },
        { 261.63, 329.63, 392.00 },
        { 196.00, 246.94, 293.66 }
    };

    const int bassPattern[16] = { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1 };
    const int arpPattern[16] = { 0, 1, 2, 1, 0, 2, 1, 2, 0, 1, 2, 1, 2, 0, 1, 2 };

    Random random (0x0d3e4a11);
    float previousNoise = 0.0f;
    float previousHatNoise = 0.0f;

    for (int i = 0; i < numFrames; ++i)
    {
        const double t = static_cast<double> (i) / sampleRate;
        const double beatPosition = t / beat;
        const int beatIndex = static_cast<int> (std::floor (beatPosition));
        const double beatPhase = t - static_cast<double> (beatIndex) * beat;
        const int bar = beatIndex / 4;
        const int chord = bar % 4;

        const double stepPosition = t / sixteenth;
        const int stepIndex = static_cast<int> (std::floor (stepPosition));
        const int step = stepIndex % 16;
        const double stepPhase = t - static_cast<double> (stepIndex) * sixteenth;

        // Kick: pitch sweep from 118 Hz to 48 Hz with a short click.
        float kick = 0.0f;
        {
            const double phase = 2.0 * kPi * (48.0 * beatPhase + (70.0 / 28.0) * (1.0 - std::exp (-28.0 * beatPhase)));
            const double body = std::sin (phase) * std::exp (-beatPhase * 8.5);
            const double click = std::sin (2.0 * kPi * 1900.0 * beatPhase) * std::exp (-beatPhase * 190.0) * 0.22;
            kick = static_cast<float> (0.92 * (body + click));
        }

        // Snare / clap on beats 2 and 4.
        float snare = 0.0f;

        if (beatIndex % 4 == 1 || beatIndex % 4 == 3)
        {
            const float noise = random.nextFloat() * 2.0f - 1.0f;
            const float highPassed = noise - previousNoise * 0.85f;
            previousNoise = noise;
            const float envelope = static_cast<float> (std::exp (-beatPhase * 24.0));
            const float tone = static_cast<float> (std::sin (2.0 * kPi * 185.0 * beatPhase) * std::exp (-beatPhase * 32.0));
            snare = (highPassed * 0.42f + tone * 0.28f) * envelope;
        }
        else
        {
            previousNoise = random.nextFloat() * 2.0f - 1.0f;
        }

        // Hats on every eighth note, with a softer sixteenth ghost.
        float hat = 0.0f;
        {
            const double hatPhase = std::fmod (t, beat * 0.5);
            const float noise = random.nextFloat() * 2.0f - 1.0f;
            const float highPassed = noise - previousHatNoise;
            previousHatNoise = noise;
            const float accent = (step % 4 == 2) ? 0.17f : 0.085f;
            hat = highPassed * accent * static_cast<float> (std::exp (-hatPhase * 75.0));
        }

        // Bass: short filtered saw-ish notes following the 16th pattern.
        float bass = 0.0f;

        if (bassPattern[step] != 0)
        {
            const double octave = (step == 6 || step == 14) ? 2.0 : 1.0;
            const double frequency = bassRoots[chord] * octave;
            const double phase = 2.0 * kPi * frequency * t;
            const double envelope = (1.0 - std::exp (-stepPhase * 260.0)) * std::exp (-stepPhase * 10.0);
            const double wave = std::sin (phase) + 0.34 * std::sin (2.0 * phase) + 0.16 * std::sin (3.0 * phase);
            bass = static_cast<float> (0.36 * wave * envelope);
        }

        // Warm pad, one chord per bar, slow attack and release.
        float padLeft = 0.0f;
        float padRight = 0.0f;
        {
            const double barPhase = std::fmod (t, beat * 4.0);
            const double barLength = beat * 4.0;
            const double envelope = jlimit (0.0, 1.0, barPhase / 0.18) * jlimit (0.0, 1.0, (barLength - barPhase) / 0.22);
            const double swell = 0.75 + 0.25 * std::sin (2.0 * kPi * 0.22 * t);

            for (int n = 0; n < 3; ++n)
            {
                const double frequency = padNotes[chord][n];
                const double leftPhase = 2.0 * kPi * frequency * 0.9985 * t;
                const double rightPhase = 2.0 * kPi * frequency * 1.0015 * t;
                padLeft += static_cast<float> (std::sin (leftPhase) * 0.105 * envelope * swell);
                padRight += static_cast<float> (std::sin (rightPhase) * 0.105 * envelope * swell);
            }
        }

        // Plucky arpeggio on sixteenth notes, panned left/right.
        float arp = 0.0f;
        {
            const double frequency = padNotes[chord][arpPattern[step]] * 2.0;
            const double phase = 2.0 * kPi * frequency * t;
            const double envelope = (1.0 - std::exp (-stepPhase * 420.0)) * std::exp (-stepPhase * 17.0);
            arp = static_cast<float> (0.115 * (std::sin (phase) + 0.28 * std::sin (3.0 * phase)) * envelope);
        }

        const float arpPan = (step % 2 == 0) ? 0.72f : 0.28f;
        const float hatPan = (step % 2 == 0) ? 0.38f : 0.62f;

        float left = kick + bass + snare * 0.92f + padLeft + arp * arpPan + hat * hatPan;
        float right = kick + bass + snare * 0.92f + padRight + arp * (1.0f - arpPan) + hat * (1.0f - hatPan);

        // Fade the very start and end to avoid clicks.
        const float fadeIn = static_cast<float> (jlimit (0.0, 1.0, t / 0.02));
        const float fadeOut = static_cast<float> (jlimit (0.0, 1.0, (seconds - t) / 0.25));

        left = softClip (left) * 0.92f * fadeIn * fadeOut;
        right = softClip (right) * 0.92f * fadeIn * fadeOut;

        audio[static_cast<size_t> (i) * 2u] = left;
        audio[static_cast<size_t> (i) * 2u + 1u] = right;
    }

    return audio;
}
}
