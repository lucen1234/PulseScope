#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cstdint>
#include <vector>

class PulseScopeAudioProcessor : public juce::AudioProcessor
{
public:
    PulseScopeAudioProcessor();
    ~PulseScopeAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PulseScope"; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // Recording and live preview (message-thread API)

    void startRecording();
    void stopRecording();
    void discardRecording();

    bool isRecording() const noexcept;
    bool isLimitReached() const noexcept;
    int getRecordedFrames() const noexcept;
    int getMaxRecordFrames() const noexcept;
    double getRecordedSeconds() const noexcept;
    double getMaxRecordSeconds() const noexcept;
    double getCurrentSampleRate() const noexcept;

    /** Copies the whole recording, or only its last tailSeconds (if > 0), as interleaved stereo. */
    std::vector<float> createExportAudio (double tailSeconds, double& sampleRateOut, int& numFramesOut);

    /** Copies the newest mono samples for the live preview. */
    void readLiveWindow (std::vector<float>& dest, int numSamples) const noexcept;

private:
    static constexpr int kLiveRingSize = 1 << 16; // 65536 samples
    static constexpr int kLiveRingMask = kLiveRingSize - 1;
    static constexpr double kMaxRecordSeconds = 120.0;
    static constexpr int kMaxRecordFramesHardLimit = 12000000; // 96 MB stereo at most

    std::vector<float> liveRing;
    std::atomic<uint64_t> liveWritePosition { 0 };

    std::vector<float> recordBuffer; // interleaved stereo
    std::atomic<int> recordCapacity { 0 };
    std::atomic<int> recordFrames { 0 };
    std::atomic<bool> recording { false };
    std::atomic<bool> limitReached { false };
    std::atomic<double> currentSampleRate { 48000.0 };
    juce::SpinLock recordLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PulseScopeAudioProcessor)
};
