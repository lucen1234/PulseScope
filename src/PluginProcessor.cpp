#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

using namespace juce;

PulseScopeAudioProcessor::PulseScopeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true))
{
    liveRing.assign (kLiveRingSize, 0.0f);
}

PulseScopeAudioProcessor::~PulseScopeAudioProcessor() = default;

double PulseScopeAudioProcessor::getCurrentSampleRate() const noexcept
{
    return currentSampleRate.load (std::memory_order_relaxed);
}

void PulseScopeAudioProcessor::prepareToPlay (double sampleRate, int)
{
    const auto sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    currentSampleRate.store (sr, std::memory_order_relaxed);

    const int wantedCapacity = jlimit (1, kMaxRecordFramesHardLimit, static_cast<int> (std::llround (sr * kMaxRecordSeconds)));

    const SpinLock::ScopedLockType lock (recordLock);

    if (recordCapacity.load (std::memory_order_relaxed) != wantedCapacity
        || recordBuffer.size() != static_cast<size_t> (wantedCapacity) * 2u)
    {
        recordBuffer.assign (static_cast<size_t> (wantedCapacity) * 2u, 0.0f);
        recordCapacity.store (wantedCapacity, std::memory_order_relaxed);
        recordFrames.store (0, std::memory_order_relaxed);
        recording.store (false, std::memory_order_relaxed);
        limitReached.store (false, std::memory_order_relaxed);
    }

    std::fill (liveRing.begin(), liveRing.end(), 0.0f);
    liveWritePosition.store (0, std::memory_order_release);
}

void PulseScopeAudioProcessor::releaseResources()
{
}

bool PulseScopeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();

    if (input != output)
        return false;

    return output == AudioChannelSet::stereo() || output == AudioChannelSet::mono();
}

void PulseScopeAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int numInputChannels = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    if (numSamples <= 0)
        return;

    const float* left = numInputChannels > 0 ? buffer.getReadPointer (0) : nullptr;
    const float* right = numInputChannels > 1 ? buffer.getReadPointer (1) : nullptr;

    // Feed the lock-free live ring used by the editor preview.
    if (left != nullptr)
    {
        const uint64_t position = liveWritePosition.load (std::memory_order_relaxed);

        for (int i = 0; i < numSamples; ++i)
        {
            const float mono = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];
            liveRing[static_cast<size_t> ((position + static_cast<uint64_t> (i)) & kLiveRingMask)] = mono;
        }

        liveWritePosition.store (position + static_cast<uint64_t> (numSamples), std::memory_order_release);
    }

    // Record the incoming audio while the user captures a take.
    // The audio thread only tries the lock; if the UI is copying, one block is skipped
    // for the recording, never for the audio that is passed through.
    if (recording.load (std::memory_order_acquire))
    {
        const SpinLock::ScopedTryLockType tryLock (recordLock);

        if (tryLock.isLocked() && recording.load (std::memory_order_relaxed) && left != nullptr)
        {
            const int capacity = recordCapacity.load (std::memory_order_relaxed);
            const int start = recordFrames.load (std::memory_order_relaxed);
            const int toCopy = jmin (numSamples, capacity - start);

            if (toCopy > 0)
            {
                float* destination = recordBuffer.data() + static_cast<size_t> (start) * 2u;

                for (int i = 0; i < toCopy; ++i)
                {
                    const float l = left[i];
                    destination[i * 2] = l;
                    destination[i * 2 + 1] = right != nullptr ? right[i] : l;
                }

                const int newFrames = start + toCopy;
                recordFrames.store (newFrames, std::memory_order_release);

                if (newFrames >= capacity)
                {
                    recording.store (false, std::memory_order_release);
                    limitReached.store (true, std::memory_order_release);
                }
            }
        }
    }

    // The effect passes audio through untouched. Just clear any extra output channels.
    for (int channel = numInputChannels; channel < numOutputChannels; ++channel)
        buffer.clear (channel, 0, numSamples);
}

bool PulseScopeAudioProcessor::isRecording() const noexcept
{
    return recording.load (std::memory_order_acquire);
}

bool PulseScopeAudioProcessor::isLimitReached() const noexcept
{
    return limitReached.load (std::memory_order_acquire);
}

int PulseScopeAudioProcessor::getRecordedFrames() const noexcept
{
    return recordFrames.load (std::memory_order_acquire);
}

int PulseScopeAudioProcessor::getMaxRecordFrames() const noexcept
{
    return recordCapacity.load (std::memory_order_acquire);
}

double PulseScopeAudioProcessor::getRecordedSeconds() const noexcept
{
    return static_cast<double> (getRecordedFrames()) / getCurrentSampleRate();
}

double PulseScopeAudioProcessor::getMaxRecordSeconds() const noexcept
{
    return static_cast<double> (getMaxRecordFrames()) / getCurrentSampleRate();
}

void PulseScopeAudioProcessor::startRecording()
{
    const SpinLock::ScopedLockType lock (recordLock);

    if (recordCapacity.load (std::memory_order_relaxed) <= 0)
        return;

    limitReached.store (false, std::memory_order_relaxed);

    if (! recordBuffer.empty())
        std::fill (recordBuffer.begin(), recordBuffer.end(), 0.0f);

    recordFrames.store (0, std::memory_order_release);
    recording.store (true, std::memory_order_release);
}

void PulseScopeAudioProcessor::stopRecording()
{
    const SpinLock::ScopedLockType lock (recordLock);
    recording.store (false, std::memory_order_release);
}

void PulseScopeAudioProcessor::discardRecording()
{
    const SpinLock::ScopedLockType lock (recordLock);
    recording.store (false, std::memory_order_release);
    recordFrames.store (0, std::memory_order_release);
    limitReached.store (false, std::memory_order_release);
}

std::vector<float> PulseScopeAudioProcessor::createExportAudio (double tailSeconds, double& sampleRateOut, int& numFramesOut)
{
    const SpinLock::ScopedLockType lock (recordLock);

    recording.store (false, std::memory_order_release);

    const int available = recordFrames.load (std::memory_order_acquire);
    const double sr = getCurrentSampleRate();
    sampleRateOut = sr;
    numFramesOut = 0;

    if (available <= 0)
        return {};

    int framesToExport = available;

    if (tailSeconds > 0.0)
        framesToExport = jmin (available, static_cast<int> (std::llround (tailSeconds * sr)));

    framesToExport = jmax (0, framesToExport);

    if (framesToExport <= 0)
        return {};

    const int startFrame = available - framesToExport;
    const auto* begin = recordBuffer.data() + static_cast<size_t> (startFrame) * 2u;
    const auto* end = recordBuffer.data() + static_cast<size_t> (available) * 2u;

    numFramesOut = framesToExport;
    return std::vector<float> (begin, end);
}

void PulseScopeAudioProcessor::readLiveWindow (std::vector<float>& dest, int numSamples) const noexcept
{
    if (numSamples <= 0)
    {
        dest.clear();
        return;
    }

    dest.assign (static_cast<size_t> (numSamples), 0.0f);

    const uint64_t writePosition = liveWritePosition.load (std::memory_order_acquire);
    const uint64_t count = static_cast<uint64_t> (jmin<int> (numSamples, static_cast<int> (jmin<uint64_t> (writePosition, kLiveRingSize))));
    const uint64_t firstIndex = writePosition - count;
    const int destOffset = numSamples - static_cast<int> (count);

    for (uint64_t i = 0; i < count; ++i)
        dest[static_cast<size_t> (destOffset) + static_cast<size_t> (i)] = liveRing[static_cast<size_t> ((firstIndex + i) & kLiveRingMask)];
}

void PulseScopeAudioProcessor::getStateInformation (MemoryBlock& destData)
{
    destData.reset();
}

void PulseScopeAudioProcessor::setStateInformation (const void*, int)
{
}

AudioProcessorEditor* PulseScopeAudioProcessor::createEditor()
{
    return new PulseScopeAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PulseScopeAudioProcessor();
}
