/*
    BeatBridge - render/Ffmpeg.cpp
    MIT license - see LICENSE.
*/

#include "render/Ffmpeg.h"

#include <juce_events/juce_events.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace bb
{
namespace
{
juce::File appDataDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("BeatBridge");
}

juce::StringArray pathDirectories()
{
    juce::StringArray dirs;
#if JUCE_WINDOWS
    dirs.addTokens (juce::SystemStats::getEnvironmentVariable ("PATH", ""), ";", "\"");
#else
    dirs.addTokens (juce::SystemStats::getEnvironmentVariable ("PATH", ""), ":", "\"");
#endif
    dirs.removeEmptyStrings();
    return dirs;
}
} // namespace

juce::File Ffmpeg::findExecutable()
{
    const juce::String exeName =
#if JUCE_WINDOWS
        "ffmpeg.exe";
#else
        "ffmpeg";
#endif

    // 1) Next to the binary (a "tools/ffmpeg" folder, or beside the executable).
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    const juce::Array<juce::File> candidates
    {
        exe.getParentDirectory().getChildFile (exeName),
        exe.getParentDirectory().getChildFile ("tools").getChildFile (exeName),
        exe.getParentDirectory().getParentDirectory().getParentDirectory().getChildFile ("tools").getChildFile (exeName),
        // 2) The app data folder the in-app guide points at.
        appDataDir().getChildFile (exeName),
        appDataDir().getChildFile ("tools").getChildFile (exeName)
    };

    for (const auto& f : candidates)
        if (f.existsAsFile())
            return f;

    // 3) PATH.
    for (const auto& dir : pathDirectories())
    {
        const auto f = juce::File (dir).getChildFile (exeName);

        if (f.existsAsFile())
            return f;
    }

    return {};
}

juce::String Ffmpeg::version (const juce::File& executable)
{
    if (! executable.existsAsFile())
        return {};

    juce::ChildProcess p;
    juce::StringArray args { executable.getFullPathName(), "-version" };

    if (! p.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        return {};

    auto out = p.readAllProcessOutput();
    p.waitForProcessToFinish (4000);

    return out.upToFirstOccurrenceOf ("\n", false, false).trim();
}

bool Ffmpeg::render (const VideoRenderOptions& options,
                     std::function<void (double)> progress,
                     juce::String& errorOut)
{
    errorOut.clear();

    const juce::File exe (options.ffmpegPath);

    if (! exe.existsAsFile())
    {
        errorOut = "ffmpeg was not found. Put ffmpeg" +
#if JUCE_WINDOWS
                   juce::String (".exe")
#else
                   juce::String()
#endif
                   + " next to the plugin or set its path in Settings.";
        return false;
    }

    if (! juce::File (options.audioPath).existsAsFile())
    {
        errorOut = "The captured audio file is missing.";
        return false;
    }

    if (! juce::File (options.coverPath).existsAsFile())
    {
        errorOut = "The cover image is missing.";
        return false;
    }

    // ffmpeg reports progress into this file, which we poll.
    const auto progressFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("beatbridge-ffmpeg-progress.txt");
    progressFile.deleteFile();

    VideoRenderOptions opts = options;
    opts.progressPath = progressFile.getFullPathName().toStdString();
    opts.ffmpegPath.clear(); // not part of the argument list

    auto args = buildFfmpegArgs (opts);
    juce::StringArray command;
    command.add (exe.getFullPathName());

    for (const auto& a : args)
        command.add (a);

    juce::File (opts.outputPath).deleteFile();

    juce::ChildProcess process;

    if (! process.start (command, juce::ChildProcess::wantStdErr))
    {
        errorOut = "Could not start ffmpeg.";
        return false;
    }

    const double total = options.durationSeconds > 0.0 ? options.durationSeconds : 0.0;

    for (int i = 0; i < 36000 && process.isRunning(); ++i) // up to ~30 min
    {
        juce::Thread::sleep (50);

        if (! progressFile.existsAsFile())
            continue;

        const auto text = progressFile.loadFileAsString();
        const double us = text.fromLastOccurrenceOf ("out_time_us=", false, false).getDoubleValue();

        if (total > 0.0 && us > 0.0 && progress != nullptr)
            progress (juce::jlimit (0.0, 0.99, (us / 1.0e6) / total));
    }

    process.waitForProcessToFinish (5000);

    const auto exitCode = process.getExitCode();
    const auto log = process.readAllProcessOutput().trim();
    progressFile.deleteFile();

    if (exitCode != 0 || ! juce::File (opts.outputPath).existsAsFile())
    {
        errorOut = "ffmpeg failed (exit " + juce::String ((int) exitCode) + "). "
                 + (log.isEmpty() ? juce::String() : log.upToFirstOccurrenceOf ("\n", false, false));
        return false;
    }

    if (progress != nullptr)
        progress (1.0);

    return true;
}

} // namespace bb
