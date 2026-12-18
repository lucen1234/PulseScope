#pragma once

#include <juce_core/juce_core.h>

namespace pulsescope
{
/**
 * Minimal child process with a writable stdin pipe.
 *
 * Used to stream raw video frames into FFmpeg. stdout and stderr are written to
 * a log file, so a noisy encoder can never block the pipe.
 */
class PipeProcess
{
public:
    PipeProcess();
    ~PipeProcess();

    bool start (const juce::StringArray& arguments, const juce::File& logFile);
    bool write (const void* data, size_t numBytes);
    bool closeInput();

    /** Waits for the process and returns its exit code, or -1 on timeout/error. */
    int waitForExit (int timeoutMs = 120000);
    void terminate();

    bool isRunning() const;
    bool wasStarted() const noexcept { return started; }

private:
#if JUCE_WINDOWS
    void* processHandle = nullptr;
    void* inputHandle = nullptr;
#else
    int inputFd = -1;
    int processId = -1;
#endif
    bool started = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PipeProcess)
};
}
