/*
    BeatBridge — ffmpeg command line builder (pure C++, unit-testable).

    The renderer itself lives in render/Ffmpeg.cpp (JUCE ChildProcess); the
    argument list is built here so a test can check the exact 1080p / no-watermark
    command without needing ffmpeg installed.

    MIT license — see LICENSE.
*/

#pragma once

#include <string>
#include <vector>

namespace bb
{

struct VideoRenderOptions
{
    std::string ffmpegPath = "ffmpeg";
    std::string coverPath;      // PNG/JPG still that becomes the 1080x1920 background
    std::string audioPath;      // the captured WAV
    std::string outputPath;     // .mp4
    int width = 1080;
    int height = 1920;
    int fps = 30;
    bool animatedWaveform = true;
    int audioBitrateKbps = 320;
    double durationSeconds = 0.0; // 0 = until the audio ends
    std::string progressPath;     // where ffmpeg writes -progress (empty = pipe:1)
    std::string titleText;        // kept for future overlays; the cover already carries text
    std::string subtitleText;
};

/** Arguments for ffmpeg, without the program name. */
std::vector<std::string> buildFfmpegArgs (const VideoRenderOptions& opts);

/** Human readable command for the log / bug reports (quoted). */
std::string buildFfmpegCommandLine (const std::vector<std::string>& args);

} // namespace bb
