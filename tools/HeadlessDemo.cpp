/*
    Headless demo renderer for PulseScope.

    Synthesises a short electronic track, runs it through the same analysis,
    visual engine and FFmpeg export pipeline as the plugin, and writes an MP4.

    Usage: PulseScopeDemo [output.mp4] [seconds]
*/

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <cstdio>
#include <utility>

#include "DemoSynth.h"
#include "VideoExport.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    juce::File outputFile = juce::File::getCurrentWorkingDirectory().getChildFile ("PulseScope_Demo.mp4");
    double seconds = 15.0;

    if (argc >= 2)
        outputFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);

    if (argc >= 3)
        seconds = juce::jlimit (2.0, 120.0, juce::String (argv[2]).getDoubleValue());

    const double sampleRate = 48000.0;
    std::printf ("Synthesising %.1f s demo audio...\n", seconds);

    pulsescope::VideoExportRequest request;
    request.audio = demo::makeDemoTrack (seconds, sampleRate);
    request.sampleRate = sampleRate;
    request.outputFile = outputFile;

    int lastPercent = -1;

    const auto result = pulsescope::VideoExport::render (
        request,
        [&lastPercent] (float progress)
        {
            const int percent = static_cast<int> (progress * 100.0f);

            if (percent != lastPercent)
            {
                lastPercent = percent;
                std::printf ("\rExport: %3d %%", percent);
                std::fflush (stdout);
            }

            return true;
        });

    std::printf ("\n%s\n", result.message.toRawUTF8());
    return result.ok ? 0 : 1;
}
