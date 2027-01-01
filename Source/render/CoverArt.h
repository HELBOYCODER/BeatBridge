/*
    BeatBridge — render/CoverArt.h
    When the producer has no cover art, the plugin paints one: a 1080x1920 still
    carrying the title, BPM and key. No watermark, no logo over the video.

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_graphics/juce_graphics.h>

namespace bb
{

class CoverArt
{
public:
    /** Renders the default cover to a PNG and returns the image (invalid on failure). */
    static juce::Image render (const juce::File& destination,
                               const juce::String& title,
                               const juce::String& bpmText,
                               const juce::String& keyText,
                               int width = 1080,
                               int height = 1920);
};

} // namespace bb
