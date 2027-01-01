/*
    BeatBridge — render/Ffmpeg.h
    Finds a usable ffmpeg and drives it to render the 1080x1920 Type Beat video.

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_core/juce_core.h>

#include <functional>

#include "render/FfmpegArgs.h"

namespace bb
{

class Ffmpeg
{
public:
    /** Bundled next to the plugin/standalone, then the app data folder, then PATH. */
    static juce::File findExecutable();

    /** Version string, or empty when the binary does not run. */
    static juce::String version (const juce::File& executable);

    /** Blocking render on the calling thread (use a worker).
        progress: called with 0..1 while ffmpeg reports progress. */
    static bool render (const VideoRenderOptions& options,
                        std::function<void (double)> progress,
                        juce::String& errorOut);
};

} // namespace bb
