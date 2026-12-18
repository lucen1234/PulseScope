#include "AudioAnalyzer.h"
#include <cmath>

using namespace juce;

namespace pulsescope
{
namespace
{
constexpr float kTwoPi = 6.28318530718f;
constexpr double kMinBandHz = 32.0;
constexpr float kBeatCooldown = 0.18f;

float frequencyForBand (double low, double high, int index)
{
    const auto t = (index + 0.5) / static_cast<double> (kNumBands);
    return static_cast<float> (low * std::pow (high / low, t));
}
}

AudioAnalyzer::AudioAnalyzer()
    : fft (kFFTOrder)
{
    fftData.resize (kFFTSize * 2, 0.0f);
    prepare (48000.0);
}

void AudioAnalyzer::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;

    hann.resize (kFFTSize);
    double sum = 0.0;

    for (int i = 0; i < kFFTSize; ++i)
    {
        const auto w = 0.5 - 0.5 * std::cos (2.0 * MathConstants<double>::pi * i / (kFFTSize - 1));
        hann[(size_t) i] = static_cast<float> (w);
        sum += w;
    }

    hannSum = static_cast<float> (sum > 0.0 ? sum : 1.0);

    const double high = jlimit (kMinBandHz * 2.0, 18000.0, sampleRate * 0.46);
    const double nyquistBin = kFFTSize * 0.5;

    for (int i = 0; i < kNumBands; ++i)
    {
        const auto f0 = kMinBandHz * std::pow (high / kMinBandHz, i / static_cast<double> (kNumBands));
        const auto f1 = kMinBandHz * std::pow (high / kMinBandHz, (i + 1) / static_cast<double> (kNumBands));

        auto b0 = static_cast<int> (std::floor (f0 * kFFTSize / sampleRate));
        auto b1 = static_cast<int> (std::ceil (f1 * kFFTSize / sampleRate));

        b0 = jlimit (1, static_cast<int> (nyquistBin), b0);
        b1 = jlimit (b0 + 1, static_cast<int> (nyquistBin) + 1, b1);

        binStart[(size_t) i] = b0;
        binCount[(size_t) i] = b1 - b0;
        bandHz[(size_t) i] = frequencyForBand (kMinBandHz, high, i);
    }

    reset();
}

void AudioAnalyzer::reset()
{
    bassAverage = 0.22f;
    timeSinceBeat = 1.0;
}

void AudioAnalyzer::analyze (const float* samples, int numSamples, double dtSeconds, AudioFeatures& out)
{
    out = AudioFeatures {};

    if (samples == nullptr || numSamples <= 0)
        return;

    const auto dt = static_cast<float> (jlimit (0.001, 0.1, dtSeconds));
    const int fftSamples = jmin (numSamples, kFFTSize);

    std::fill (fftData.begin(), fftData.end(), 0.0f);

    const int fftOffset = numSamples - fftSamples;
    const int windowOffset = kFFTSize - fftSamples;

    for (int i = 0; i < fftSamples; ++i)
        fftData[(size_t) i] = samples[fftOffset + i] * hann[(size_t) (windowOffset + i)];

    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    // JUCE's FFT is unscaled. For a sine with amplitude A, |X[k]| is A/2 * sum(window).
    const float magnitudeScale = 2.0f / hannSum;

    double weightedFrequency = 0.0;
    double weightSum = 0.0;

    for (int i = 0; i < kNumBands; ++i)
    {
        float power = 0.0f;
        const int firstBin = binStart[(size_t) i];
        const int count = binCount[(size_t) i];

        for (int b = firstBin; b < firstBin + count; ++b)
        {
            const float scaled = fftData[(size_t) b] * magnitudeScale;
            power += scaled * scaled;
        }

        const float magnitude = std::sqrt (power / static_cast<float> (count));
        const float db = Decibels::gainToDecibels (magnitude, -100.0f);

        // Gentle high-frequency tilt so treble detail stays visible in the ring.
        const float tiltDb = 4.0f * static_cast<float> (i) / static_cast<float> (kNumBands - 1);
        const float normalised = jlimit (0.0f, 1.0f, (db + tiltDb + 62.0f) / 56.0f);

        out.spectrum[(size_t) i] = std::pow (normalised, 1.35f);

        weightedFrequency += static_cast<double> (frequencyForBand (kMinBandHz, jlimit (kMinBandHz * 2.0, 18000.0, sampleRate * 0.46), i))
                           * static_cast<double> (magnitude);
        weightSum += static_cast<double> (magnitude);
    }

    float bassSum = 0.0f, midSum = 0.0f, trebleSum = 0.0f;
    int bassCount = 0, midCount = 0, trebleCount = 0;

    for (int i = 0; i < kNumBands; ++i)
    {
        const float hz = bandHz[(size_t) i];
        const float level = out.spectrum[(size_t) i];

        if (hz < 150.0f)
        {
            bassSum += level;
            ++bassCount;
        }
        else if (hz < 2500.0f)
        {
            midSum += level;
            ++midCount;
        }
        else
        {
            trebleSum += level;
            ++trebleCount;
        }
    }

    out.bass = bassCount > 0 ? bassSum / static_cast<float> (bassCount) : 0.0f;
    out.mid = midCount > 0 ? midSum / static_cast<float> (midCount) : 0.0f;
    out.treble = trebleCount > 0 ? trebleSum / static_cast<float> (trebleCount) : 0.0f;
    out.energy = jlimit (0.0f, 1.0f, 0.52f * out.bass + 0.30f * out.mid + 0.18f * out.treble);

    // Loudness and spectral centroid.
    double sumSquares = 0.0;
    const int rmsSamples = jmin (numSamples, kAnalysisWindow);
    const int rmsOffset = numSamples - rmsSamples;

    for (int i = 0; i < rmsSamples; ++i)
    {
        const auto s = static_cast<double> (samples[rmsOffset + i]);
        sumSquares += s * s;
    }

    const auto rms = static_cast<float> (std::sqrt (sumSquares / static_cast<double> (jmax (1, rmsSamples))));
    out.rms = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (rms, -80.0f) + 60.0f) / 60.0f);

    if (weightSum > 0.0001)
    {
        const double centroidHz = weightedFrequency / weightSum;
        const double minHz = 40.0;
        const double maxHz = 16000.0;
        out.centroid = jlimit (0.0f, 1.0f,
                               static_cast<float> (std::log (jmax (centroidHz, minHz) / minHz) / std::log (maxHz / minHz)));
    }

    // Oscilloscope trace from the newest 2048 samples.
    const int waveSamples = jmin (numSamples, kFFTSize);
    const int waveOffset = numSamples - waveSamples;

    for (int i = 0; i < kWaveformPoints; ++i)
    {
        const int idx = waveSamples > 1 ? (i * (waveSamples - 1)) / (kWaveformPoints - 1) : 0;
        const float v = samples[waveOffset + idx] * 1.35f;
        out.waveform[(size_t) i] = jlimit (-1.0f, 1.0f, v);
    }

    // Simple low-band onset detector.
    const float level = out.bass;
    const float averageCoefficient = 1.0f - std::exp (-dt * 5.5f);
    bassAverage += (level - bassAverage) * averageCoefficient;
    timeSinceBeat += dt;

    const float delta = level - bassAverage;

    if (timeSinceBeat > kBeatCooldown && level > 0.24f && delta > 0.05f && level > bassAverage * 1.22f)
    {
        out.beat = true;
        out.beatStrength = jlimit (0.0f, 1.0f, delta / 0.35f);
        timeSinceBeat = 0.0;
    }

}
}
