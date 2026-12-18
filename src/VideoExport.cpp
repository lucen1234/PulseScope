#include "VideoExport.h"
#include "AudioAnalyzer.h"
#include "VisualEngine.h"
#include "PipeProcess.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <cmath>
#include <memory>

using namespace juce;

namespace pulsescope
{
namespace
{
String executableName()
{
#if JUCE_WINDOWS
    return "ffmpeg.exe";
#else
    return "ffmpeg";
#endif
}

File findOnPath (const String& name)
{
    const auto path = SystemStats::getEnvironmentVariable ("PATH", {});

    if (path.isEmpty())
        return {};

#if JUCE_WINDOWS
    constexpr auto separator = ';';
#else
    constexpr auto separator = ':';
#endif

    StringArray directories;
    directories.addTokens (path, StringRef (&separator), StringRef());

    for (const auto& directory : directories)
    {
        if (directory.isEmpty())
            continue;

        const auto candidate = File (directory.unquoted().trim()).getChildFile (name);

        if (candidate.existsAsFile())
            return candidate;
    }

    return {};
}

String tailOfFile (const File& file, int maxCharacters)
{
    const auto text = file.loadFileAsString().trim();
    return text.length() <= maxCharacters ? text : "..." + text.substring (text.length() - maxCharacters);
}

bool writeTempWav (const File& file, const std::vector<float>& audio, int numFrames, double sampleRate)
{
    file.deleteFile();

    auto* rawStream = file.createOutputStream().release();

    if (rawStream == nullptr)
        return false;

    WavAudioFormat format;
    std::unique_ptr<AudioFormatWriter> writer (format.createWriterFor (rawStream, sampleRate, 2, 24, {}, 0));

    if (writer == nullptr)
    {
        delete rawStream;
        return false;
    }

    const float* channels[2] { audio.data(), audio.data() + 1 };
    const bool written = writer->writeFromFloatArrays (channels, 2, numFrames);
    writer.reset(); // closes the stream

    return written;
}

String makeUniqueTempPath (const String& extension)
{
    const auto random = Random::getSystemRandom().nextInt64();
    return File::getSpecialLocation (File::tempDirectory)
        .getChildFile ("pulsescope_" + String::toHexString (random) + extension)
        .getFullPathName();
}
}

String VideoExport::findFfmpeg()
{
    const auto configured = SystemStats::getEnvironmentVariable ("PULSESCOPE_FFMPEG", {}).unquoted();

    if (configured.isNotEmpty() && File (configured).existsAsFile())
        return configured;

    const auto name = executableName();

    auto onPath = findOnPath (name);

    if (onPath.existsAsFile())
        return onPath.getFullPathName();

    std::vector<File> candidates;

#if JUCE_WINDOWS
    const auto localAppData = File::getSpecialLocation (File::userApplicationDataDirectory).getParentDirectory();
    candidates.push_back (localAppData.getChildFile ("Local/Microsoft/WinGet/Links").getChildFile (name));
    candidates.push_back (File ("C:/Program Files/ffmpeg/bin").getChildFile (name));
    candidates.push_back (File ("C:/ffmpeg/bin").getChildFile (name));
    candidates.push_back (File::getCurrentWorkingDirectory().getChildFile (name));
    candidates.push_back (File::getSpecialLocation (File::currentExecutableFile).getParentDirectory().getChildFile (name));
#elif JUCE_MAC
    candidates.push_back (File ("/opt/homebrew/bin/ffmpeg"));
    candidates.push_back (File ("/usr/local/bin/ffmpeg"));
    candidates.push_back (File ("/opt/local/bin/ffmpeg"));
#else
    candidates.push_back (File ("/usr/bin/ffmpeg"));
    candidates.push_back (File ("/usr/local/bin/ffmpeg"));
    candidates.push_back (File ("/snap/bin/ffmpeg"));
    candidates.push_back (File::getCurrentWorkingDirectory().getChildFile ("ffmpeg"));
#endif

    for (const auto& candidate : candidates)
        if (candidate.existsAsFile())
            return candidate.getFullPathName();

    return {};
}

VideoExportResult VideoExport::render (const VideoExportRequest& request,
                                       const std::function<bool (float)>& onProgress,
                                       const std::function<bool()>& shouldCancel)
{
    VideoExportResult result;

    if (request.audio.size() < 2 || (request.audio.size() % 2) != 0 || request.sampleRate <= 0.0)
    {
        result.message = "Keine gültigen Audiodaten für den Export vorhanden.";
        return result;
    }

    const int numFrames = static_cast<int> (request.audio.size() / 2);
    const double sampleRate = request.sampleRate;
    const double durationSeconds = static_cast<double> (numFrames) / sampleRate;
    result.durationSeconds = durationSeconds;

    auto outputFile = request.outputFile;

    if (! outputFile.getFileName().endsWithIgnoreCase (".mp4"))
        outputFile = outputFile.withFileExtension (".mp4");

    if (outputFile == File {})
    {
        result.message = "Ungültiger Zieldatei-Pfad.";
        return result;
    }

    const auto ffmpeg = request.ffmpegPath.isNotEmpty() && File (request.ffmpegPath).existsAsFile()
                            ? request.ffmpegPath
                            : findFfmpeg();

    if (ffmpeg.isEmpty())
    {
        result.message = "FFmpeg wurde nicht gefunden. Installiere FFmpeg und stelle sicher, dass es im PATH liegt "
                         "(oder setze PULSESCOPE_FFMPEG auf ffmpeg.exe).";
        return result;
    }

    const auto parentDirectory = outputFile.getParentDirectory();

    if (! parentDirectory.isDirectory() && ! parentDirectory.createDirectory())
    {
        result.message = "Der Zielordner konnte nicht angelegt werden: " + parentDirectory.getFullPathName();
        return result;
    }

    const auto tempWav = File (makeUniqueTempPath (".wav"));
    const auto logFile = File (makeUniqueTempPath (".log"));
    const auto tempOutput = parentDirectory.getChildFile ("." + outputFile.getFileNameWithoutExtension() + ".pulsescope-rendering.mp4");

    struct Cleanup
    {
        File wav, log, tempOut;

        ~Cleanup()
        {
            wav.deleteFile();
            log.deleteFile();
            tempOut.deleteFile();
        }
    } cleanup { tempWav, logFile, tempOutput };

    tempOutput.deleteFile();
    logFile.deleteFile();

    if (! writeTempWav (tempWav, request.audio, numFrames, sampleRate))
    {
        result.message = "Die temporäre Audiodatei konnte nicht geschrieben werden.";
        return result;
    }

    StringArray arguments;
    arguments.add (ffmpeg);
    arguments.add ("-hide_banner");
    arguments.add ("-loglevel");
    arguments.add ("error");
    arguments.add ("-nostats");
    arguments.add ("-y");
    arguments.add ("-f");
    arguments.add ("rawvideo");
    arguments.add ("-pix_fmt");
    arguments.add ("rgba");
    arguments.add ("-s");
    arguments.add (String (kWidth) + "x" + String (kHeight));
    arguments.add ("-r");
    arguments.add (String (kFps));
    arguments.add ("-i");
    arguments.add ("pipe:0");
    arguments.add ("-i");
    arguments.add (tempWav.getFullPathName());
    arguments.add ("-map");
    arguments.add ("0:v:0");
    arguments.add ("-map");
    arguments.add ("1:a:0");
    arguments.add ("-c:v");
    arguments.add ("libx264");
    arguments.add ("-preset");
    arguments.add ("fast");
    arguments.add ("-crf");
    arguments.add ("18");
    arguments.add ("-pix_fmt");
    arguments.add ("yuv420p");
    arguments.add ("-profile:v");
    arguments.add ("high");
    arguments.add ("-color_primaries");
    arguments.add ("bt709");
    arguments.add ("-color_trc");
    arguments.add ("bt709");
    arguments.add ("-colorspace");
    arguments.add ("bt709");
    arguments.add ("-c:a");
    arguments.add ("aac");
    arguments.add ("-b:a");
    arguments.add ("192k");
    arguments.add ("-movflags");
    arguments.add ("+faststart");
    arguments.add ("-shortest");
    arguments.add (tempOutput.getFullPathName());

    PipeProcess process;

    if (! process.start (arguments, logFile))
    {
        result.message = "FFmpeg konnte nicht gestartet werden: " + ffmpeg;
        return result;
    }

    auto cancelAndFinish = [&] (const String& message, bool cancelled) -> VideoExportResult
    {
        process.terminate();
        process.waitForExit (10000);
        result.ok = false;
        result.cancelled = cancelled;
        result.message = message;
        return result;
    };

    const int totalVideoFrames = jmax (1, static_cast<int> (std::ceil (durationSeconds * kFps - 1.0e-9)));
    const double samplesPerFrame = sampleRate / static_cast<double> (kFps);

    AudioAnalyzer analyzer;
    analyzer.prepare (sampleRate);
    VisualEngine engine;
    Image image (Image::ARGB, kWidth, kHeight, true);
    std::vector<unsigned char> pixelBuffer (static_cast<size_t> (kWidth) * static_cast<size_t> (kHeight) * 4u);
    std::vector<float> window (kAnalysisWindow, 0.0f);

    for (int frame = 0; frame < totalVideoFrames; ++frame)
    {
        if (shouldCancel && shouldCancel())
            return cancelAndFinish ("Export abgebrochen.", true);

        if (onProgress && ! onProgress (static_cast<float> (frame) / static_cast<float> (totalVideoFrames)))
            return cancelAndFinish ("Export abgebrochen.", true);

        // Centre the analysis window on the current video frame.
        const auto frameStart = static_cast<long long> (std::llround (static_cast<double> (frame) * samplesPerFrame));
        const auto endExclusive = jlimit (0LL, static_cast<long long> (numFrames), frameStart + kFFTSize / 2);
        const auto begin = endExclusive - kAnalysisWindow;
        const float* audio = request.audio.data();

        for (int k = 0; k < kAnalysisWindow; ++k)
        {
            const auto index = begin + k;

            if (index >= 0 && index < numFrames)
                window[(size_t) k] = 0.5f * (audio[index * 2] + audio[index * 2 + 1]);
            else
                window[(size_t) k] = 0.0f;
        }

        AudioFeatures features;
        analyzer.analyze (window.data(), kAnalysisWindow, 1.0 / static_cast<double> (kFps), features);
        engine.update (features, 1.0 / static_cast<double> (kFps));

        {
            Graphics g (image);
            engine.render (g, kWidth, kHeight);
        }

        // Convert ARGB pixels to tightly packed RGBA bytes for FFmpeg.
        {
            const Image::BitmapData bitmap (image, Image::BitmapData::readOnly);
            unsigned char* destination = pixelBuffer.data();

            for (int y = 0; y < kHeight; ++y)
            {
                const auto* source = reinterpret_cast<const uint32*> (bitmap.getLinePointer (y));

                for (int x = 0; x < kWidth; ++x)
                {
                    const uint32 argb = source[x];
                    destination[0] = static_cast<unsigned char> ((argb >> 16) & 0xffu);
                    destination[1] = static_cast<unsigned char> ((argb >> 8) & 0xffu);
                    destination[2] = static_cast<unsigned char> (argb & 0xffu);
                    destination[3] = static_cast<unsigned char> ((argb >> 24) & 0xffu);
                    destination += 4;
                }
            }
        }

        if (! process.write (pixelBuffer.data(), pixelBuffer.size()))
        {
            process.waitForExit (5000);
            const auto logTail = tailOfFile (logFile, 400);
            result.message = "FFmpeg hat die Videoausgabe vorzeitig beendet."
                           + (logTail.isNotEmpty() ? " " + logTail : String());
            return result;
        }
    }

    process.closeInput();
    const int exitCode = process.waitForExit (120000);

    if (exitCode != 0)
    {
        const auto logTail = tailOfFile (logFile, 500);
        result.message = "FFmpeg-Export fehlgeschlagen (Code " + String (exitCode) + ")."
                       + (logTail.isNotEmpty() ? " " + logTail : String());
        return result;
    }

    if (! tempOutput.existsAsFile() || tempOutput.getSize() < 1024)
    {
        result.message = "FFmpeg hat keine gültige Videodatei erzeugt.";
        return result;
    }

    if (onProgress)
        onProgress (1.0f);

    if (outputFile.existsAsFile() && ! outputFile.deleteFile())
    {
        result.message = "Die vorhandene Zieldatei konnte nicht ersetzt werden: " + outputFile.getFullPathName();
        return result;
    }

    if (! tempOutput.moveFileTo (outputFile))
    {
        result.message = "Das fertige Video konnte nicht an den Zielort verschoben werden: " + outputFile.getFullPathName();
        return result;
    }

    if (onProgress)
        onProgress (1.0f);

    result.ok = true;
    result.message = outputFile.getFullPathName();
    return result;
}
}
