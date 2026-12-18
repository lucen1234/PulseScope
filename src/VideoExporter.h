#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include "VideoExport.h"

namespace pulsescope
{
/** Background worker that runs one VideoExport at a time. */
class VideoExporter : private juce::Thread
{
public:
    VideoExporter();
    ~VideoExporter() override;

    bool start (VideoExportRequest request);
    bool isWorking() const noexcept;
    float getProgress() const noexcept;
    void cancel();

    /** Returns true once after the worker finished, and joins the thread. */
    bool takeFinished (VideoExportResult& result);

private:
    void run() override;

    VideoExportRequest request;
    VideoExportResult result;
    juce::CriticalSection resultLock;
    std::atomic<float> progress { 0.0f };
    std::atomic<bool> cancelRequested { false };
    std::atomic<bool> finished { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VideoExporter)
};
}
