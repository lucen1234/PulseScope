#include "VideoExporter.h"

namespace pulsescope
{
VideoExporter::VideoExporter()
    : Thread ("PulseScope Video Export")
{
}

VideoExporter::~VideoExporter()
{
    cancel();
    stopThread (15000);
}

bool VideoExporter::start (VideoExportRequest newRequest)
{
    if (isThreadRunning())
        return false;

    cancelRequested.store (false, std::memory_order_release);
    finished.store (false, std::memory_order_release);
    progress.store (0.0f, std::memory_order_release);
    request = std::move (newRequest);
    startThread();
    return true;
}

bool VideoExporter::isWorking() const noexcept
{
    return isThreadRunning() && ! finished.load (std::memory_order_acquire);
}

float VideoExporter::getProgress() const noexcept
{
    return progress.load (std::memory_order_acquire);
}

void VideoExporter::cancel()
{
    cancelRequested.store (true, std::memory_order_release);
    signalThreadShouldExit();
}

bool VideoExporter::takeFinished (VideoExportResult& outResult)
{
    if (! finished.exchange (false, std::memory_order_acq_rel))
        return false;

    stopThread (5000);

    const juce::ScopedLock lock (resultLock);
    outResult = result;
    return true;
}

void VideoExporter::run()
{
    const auto exportResult = VideoExport::render (
        request,
        [this] (float newProgress)
        {
            progress.store (newProgress, std::memory_order_release);
            return ! cancelRequested.load (std::memory_order_acquire) && ! threadShouldExit();
        },
        [this]
        {
            return cancelRequested.load (std::memory_order_acquire) || threadShouldExit();
        });

    // Release the audio copy as soon as the export is done.
    request.audio.clear();
    request.audio.shrink_to_fit();

    {
        const juce::ScopedLock lock (resultLock);
        result = exportResult;
    }

    if (exportResult.ok)
        progress.store (1.0f, std::memory_order_release);

    finished.store (true, std::memory_order_release);
}
}
