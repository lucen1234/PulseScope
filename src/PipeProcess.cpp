#include "PipeProcess.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <cerrno>
 #include <csignal>
 #include <cstring>
 #include <fcntl.h>
 #include <mutex>
 #include <sys/wait.h>
 #include <thread>
 #include <unistd.h>
#endif

namespace pulsescope
{
#if JUCE_WINDOWS
namespace
{
juce::String quoteWindowsArgument (const juce::String& argument)
{
    if (argument.isEmpty())
        return "\"\"";

    if (! argument.containsAnyOf (" \t\n\v\""))
        return argument;

    juce::String quoted;
    quoted << '"';
    int backslashes = 0;

    for (const auto ch : argument)
    {
        if (ch == '\\')
        {
            ++backslashes;
        }
        else if (ch == '"')
        {
            quoted << juce::String::repeatedString ("\\", backslashes * 2 + 1) << '"';
            backslashes = 0;
        }
        else
        {
            if (backslashes > 0)
            {
                quoted << juce::String::repeatedString ("\\", backslashes);
                backslashes = 0;
            }

            quoted << ch;
        }
    }

    if (backslashes > 0)
        quoted << juce::String::repeatedString ("\\", backslashes * 2);

    quoted << '"';
    return quoted;
}
}
#else
namespace
{
void ignoreSigPipe()
{
    static std::once_flag once;
    std::call_once (once, [] { std::signal (SIGPIPE, SIG_IGN); });
}
}
#endif

PipeProcess::PipeProcess() = default;

PipeProcess::~PipeProcess()
{
    if (started)
    {
        terminate();
        waitForExit (4000);
    }
}

bool PipeProcess::start (const juce::StringArray& arguments, const juce::File& logFile)
{
    if (started || arguments.isEmpty())
        return false;

#if JUCE_WINDOWS
    HANDLE stdinRead = nullptr;
    HANDLE stdinWrite = nullptr;

    if (! CreatePipe (&stdinRead, &stdinWrite, nullptr, 0))
        return false;

    SetHandleInformation (stdinRead, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);

    SECURITY_ATTRIBUTES security {};
    security.nLength = sizeof (security);
    security.bInheritHandle = TRUE;

    HANDLE logHandle = CreateFileW (logFile.getFullPathName().toWideCharPointer(),
                                    GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    &security,
                                    CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL,
                                    nullptr);

    if (logHandle == INVALID_HANDLE_VALUE)
    {
        CloseHandle (stdinRead);
        CloseHandle (stdinWrite);
        return false;
    }

    juce::String commandLine;

    for (int i = 0; i < arguments.size(); ++i)
    {
        if (i > 0)
            commandLine << ' ';

        commandLine << quoteWindowsArgument (arguments[i]);
    }

    std::vector<wchar_t> mutableCommand (commandLine.toWideCharPointer(),
                                         commandLine.toWideCharPointer() + commandLine.length() + 1);

    STARTUPINFOW startup {};
    startup.cb = sizeof (startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = stdinRead;
    startup.hStdOutput = logHandle;
    startup.hStdError = logHandle;

    PROCESS_INFORMATION processInfo {};

    const BOOL created = CreateProcessW (nullptr,
                                         mutableCommand.data(),
                                         nullptr,
                                         nullptr,
                                         TRUE,
                                         CREATE_NO_WINDOW,
                                         nullptr,
                                         nullptr,
                                         &startup,
                                         &processInfo);

    CloseHandle (stdinRead);
    CloseHandle (logHandle);

    if (! created)
    {
        CloseHandle (stdinWrite);
        return false;
    }

    CloseHandle (processInfo.hThread);
    processHandle = processInfo.hProcess;
    inputHandle = stdinWrite;
    started = true;
    return true;
#else
    ignoreSigPipe();

    int pipeEnds[2] {};

    if (pipe (pipeEnds) != 0)
        return false;

    const int logFd = ::open (logFile.getFullPathName().toRawUTF8(), O_WRONLY | O_CREAT | O_TRUNC, 0600);

    if (logFd < 0)
    {
        ::close (pipeEnds[0]);
        ::close (pipeEnds[1]);
        return false;
    }

    std::vector<std::string> storage;
    storage.reserve (static_cast<size_t> (arguments.size()));

    for (const auto& argument : arguments)
        storage.push_back (argument.toStdString());

    std::vector<char*> argv;
    argv.reserve (storage.size() + 1);

    for (auto& argument : storage)
        argv.push_back (argument.data());

    argv.push_back (nullptr);

    const pid_t pid = fork();

    if (pid == 0)
    {
        // Child: connect stdin to the pipe and stdout/stderr to the log file.
        ::dup2 (pipeEnds[0], STDIN_FILENO);
        ::dup2 (logFd, STDOUT_FILENO);
        ::dup2 (logFd, STDERR_FILENO);

        ::close (pipeEnds[0]);
        ::close (pipeEnds[1]);

        if (logFd > STDERR_FILENO)
            ::close (logFd);

        ::execvp (argv[0], argv.data());
        ::_exit (127);
    }

    ::close (logFd);
    ::close (pipeEnds[0]);

    if (pid < 0)
    {
        ::close (pipeEnds[1]);
        return false;
    }

    inputFd = pipeEnds[1];
    processId = static_cast<int> (pid);
    started = true;
    return true;
#endif
}

bool PipeProcess::write (const void* data, size_t numBytes)
{
    if (! started)
        return false;

    const auto* bytes = static_cast<const unsigned char*> (data);
    size_t written = 0;

#if JUCE_WINDOWS
    auto handle = static_cast<HANDLE> (inputHandle);

    while (written < numBytes)
    {
        const auto chunk = static_cast<DWORD> (juce::jmin<size_t> (numBytes - written, 1024u * 1024u));
        DWORD done = 0;

        if (! WriteFile (handle, bytes + written, chunk, &done, nullptr) || done == 0)
            return false;

        written += done;
    }

    return true;
#else
    if (inputFd < 0)
        return false;

    while (written < numBytes)
    {
        const auto result = ::write (inputFd, bytes + written, numBytes - written);

        if (result < 0)
        {
            if (errno == EINTR)
                continue;

            return false; // EPIPE and other errors
        }

        if (result == 0)
            return false;

        written += static_cast<size_t> (result);
    }

    return true;
#endif
}

bool PipeProcess::closeInput()
{
#if JUCE_WINDOWS
    if (inputHandle != nullptr)
    {
        CloseHandle (static_cast<HANDLE> (inputHandle));
        inputHandle = nullptr;
    }
#else
    if (inputFd >= 0)
    {
        ::close (inputFd);
        inputFd = -1;
    }
#endif
    return true;
}

int PipeProcess::waitForExit (int timeoutMs)
{
    if (! started)
        return -1;

    closeInput();

#if JUCE_WINDOWS
    auto handle = static_cast<HANDLE> (processHandle);
    const DWORD waitResult = WaitForSingleObject (handle, timeoutMs < 0 ? INFINITE : static_cast<DWORD> (timeoutMs));

    if (waitResult == WAIT_TIMEOUT)
    {
        TerminateProcess (handle, 1);
        WaitForSingleObject (handle, 5000);
        CloseHandle (handle);
        processHandle = nullptr;
        started = false;
        return -1;
    }

    DWORD exitCode = 1;
    GetExitCodeProcess (handle, &exitCode);
    CloseHandle (handle);
    processHandle = nullptr;
    started = false;
    return static_cast<int> (exitCode);
#else
    if (processId <= 0)
        return -1;

    const auto startTime = juce::Time::getMillisecondCounterHiRes();
    int status = 0;

    for (;;)
    {
        const pid_t result = waitpid (static_cast<pid_t> (processId), &status, WNOHANG);

        if (result == static_cast<pid_t> (processId))
        {
            processId = -1;
            started = false;

            if (WIFEXITED (status))
                return WEXITSTATUS (status);

            return -1;
        }

        if (result < 0)
        {
            if (errno == EINTR)
                continue;

            processId = -1;
            started = false;
            return -1;
        }

        if (timeoutMs >= 0 && juce::Time::getMillisecondCounterHiRes() - startTime > timeoutMs)
        {
            ::kill (static_cast<pid_t> (processId), SIGKILL);
            waitpid (static_cast<pid_t> (processId), &status, 0);
            processId = -1;
            started = false;
            return -1;
        }

        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
#endif
}

void PipeProcess::terminate()
{
    if (! started)
        return;

#if JUCE_WINDOWS
    if (processHandle != nullptr)
        TerminateProcess (static_cast<HANDLE> (processHandle), 1);
#else
    if (processId > 0)
        ::kill (static_cast<pid_t> (processId), SIGKILL);
#endif
}

bool PipeProcess::isRunning() const
{
    if (! started)
        return false;

#if JUCE_WINDOWS
    return processHandle != nullptr && WaitForSingleObject (static_cast<HANDLE> (processHandle), 0) == WAIT_TIMEOUT;
#else
    if (processId <= 0)
        return false;

    int status = 0;
    const pid_t result = waitpid (static_cast<pid_t> (processId), &status, WNOHANG);
    return result == 0;
#endif
}
}
