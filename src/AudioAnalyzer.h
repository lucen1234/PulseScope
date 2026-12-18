#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>

namespace pulsescope
{
constexpr int kNumBands = 96;
constexpr int kWaveformPoints = 128;
constexpr int kAnalysisWindow = 4096;
constexpr int kFFTSize = 2048;
constexpr int kFFTOrder = 11;

/** One frame of audio information, computed from the newest audio window. */
struct AudioFeatures
{
    float rms = 0.0f;
    float bass = 0.0f;
    float mid = 0.0f;
    float treble = 0.0f;
    float energy = 0.0f;
    float centroid = 0.5f;
    bool beat = false;
    float beatStrength = 0.0f;
    std::array<float, kNumBands> spectrum {};
    std::array<float, kWaveformPoints> waveform {};
};

/** Turns a short window of mono audio into spectrum, level and beat features. */
class AudioAnalyzer
{
public:
    AudioAnalyzer();

    void prepare (double sampleRate);
    void reset();

    /** Analyses the newest samples. The last kAnalysisWindow samples are used. */
    void analyze (const float* samples, int numSamples, double dtSeconds, AudioFeatures& result);

private:
    double sampleRate = 48000.0;
    juce::dsp::FFT fft;
    std::vector<float> fftData;
    std::vector<float> hann;
    float hannSum = 1.0f;

    std::array<int, kNumBands> binStart {};
    std::array<int, kNumBands> binCount {};
    std::array<float, kNumBands> bandHz {};

    float bassAverage = 0.22f;
    double timeSinceBeat = 1.0;
};
}
