/*
    BeatBridge — render/CoverArt.cpp
    MIT license — see LICENSE.
*/

#include "render/CoverArt.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/Theme.h"

namespace bb
{

juce::Image CoverArt::render (const juce::File& destination,
                              const juce::String& title,
                              const juce::String& bpmText,
                              const juce::String& keyText,
                              int width,
                              int height)
{
    juce::Image image (juce::Image::ARGB, width, height, true);

    {
        juce::Graphics g (image);

        const juce::Rectangle<float> full ((float) width, (float) height);

        // Deep blue → violet, the palette the reference thumbnails use.
        juce::ColourGradient base (juce::Colour (0xff101a45), 0.0f, full.getBottom(),
                                   juce::Colour (0xff5b2a9c), full.getRight(), 0.0f, false);
        base.addColour (0.45, juce::Colour (0xff243a86));
        g.setGradientFill (base);
        g.fillRect (full);

        // Soft radial glow.
        juce::ColourGradient glow (theme::accentBlue.withAlpha (0.55f),
                                   full.getCentreX(), full.getHeight() * 0.32f,
                                   juce::Colours::transparentBlack,
                                   full.getCentreX(), full.getHeight() * 0.85f, true);
        g.setGradientFill (glow);
        g.fillRect (full);

        // Subtle grid of thin lines, echoing the DAW behind the plugin.
        g.setColour (juce::Colours::white.withAlpha (0.035f));
        for (int x = 0; x < width; x += 72)
            g.fillRect ((float) x, 0.0f, 1.0f, (float) height);
        for (int y = 0; y < height; y += 72)
            g.fillRect (0.0f, (float) y, (float) width, 1.0f);

        // Title block, bottom third.
        auto textArea = full.reduced ((float) width * 0.08f);
        const float titleSize = (float) width * 0.105f;

        juce::AttributedString caption;
        caption.setJustification (juce::Justification::centredLeft);
        caption.setWordWrap (juce::Justification::centredLeft, (int) textArea.getWidth());
        caption.append (title.isNotEmpty() ? title : juce::String ("Type Beat"),
                        theme::fonts::get (titleSize, theme::fonts::Weight::bold),
                        juce::Colours::white);

        juce::TextLayout layout;
        layout.createLayout (caption, textArea.getWidth());

        auto captionArea = textArea.removeFromBottom (layout.getHeight() + 40.0f);
        captionArea = captionArea.removeFromBottom (layout.getHeight());
        layout.draw (g, captionArea);

        // BPM · Key line above the title.
        if (bpmText.isNotEmpty() || keyText.isNotEmpty())
        {
            juce::String line = bpmText;

            if (keyText.isNotEmpty())
                line += (line.isEmpty() ? "" : "   ·   ") + keyText;

            auto chipArea = textArea.withY (captionArea.getY() - titleSize * 1.05f)
                                   .withHeight (titleSize * 0.8f);

            g.setColour (juce::Colours::white.withAlpha (0.92f));
            g.setFont (theme::fonts::get (titleSize * 0.62f, theme::fonts::Weight::semiBold));
            g.drawText (line, chipArea, juce::Justification::centredLeft, true);
        }

        // Thin rule above the text block.
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillRect (textArea.getX(), textArea.getBottom() + (float) height * 0.06f,
                    (float) width * 0.18f, 3.0f);
    }

    if (destination != juce::File())
    {
        destination.getParentDirectory().createDirectory();
        destination.deleteFile();

        juce::FileOutputStream stream (destination);

        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream (image, stream);
        }
    }

    return image;
}

} // namespace bb
