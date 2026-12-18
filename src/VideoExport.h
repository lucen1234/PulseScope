#pragma once

#include <juce_core/juce_core.h>
#include <functional>
#include <vector>

namespace pulsescope
{
struct VideoExportRequest
{
    /** Interleaved stereo float audio, starting at the exported range. */
    std::vector<float> audio;
    double sampleRate = 48000.0;
    juce::File outputFile;
    /** Optional explicit FFmpeg path. Empty = search PATH and common locations. */
    juce::String ffmpegPath;
};

struct VideoExportResult
{
    bool ok = false;
    bool cancelled = false;
    juce::String message;
    double durationSeconds = 0.0;
};

class VideoExport
{
public:
    static constexpr int kWidth = 1920;
    static constexpr int kHeight = 1080;
    static constexpr int kFps = 30;

    /** Finds FFmpeg: PULSESCOPE_FFMPEG, PATH, then common install folders. */
    static juce::String findFfmpeg();

    /**
     * Renders audio-reactive visuals and encodes them to MP4 (H.264 + AAC).
     * Blocking. onProgress receives 0..1 and returns false to cancel.
     */
    static VideoExportResult render (const VideoExportRequest& request,
                                     const std::function<bool (float)>& onProgress = {},
                                     const std::function<bool()>& shouldCancel = {});
};
}
