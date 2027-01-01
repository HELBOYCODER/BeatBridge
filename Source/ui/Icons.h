/*
    BeatBridge — Icons.h
    Small vector icons drawn with juce::Path so they stay crisp at any scale and
    every weight can be matched to the reference UI.

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace bb::icons
{
enum class Icon
{
    plus,
    calendar,
    storage,
    visuals,
    community,
    more,
    settings,
    camera,
    microphone,
    countdown,
    drafts,
    close,
    chevronDown,
    chevronLeft,
    check,
    download,
    youtube,
    instagram,
    tiktok,
    external,
    list,
    waveform,
    folder,
    dot,
    sparkle
};

inline void stroke (juce::Graphics& g, const juce::Path& p, juce::Colour colour, float width)
{
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

/** Draws an icon centred inside area, keeping a square aspect. */
inline void draw (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour, float strokeWidth = 1.7f)
{
    const float side = juce::jmin (area.getWidth(), area.getHeight());
    const auto a = juce::Rectangle<float> (side, side).withCentre (area.getCentre());
    const float s = side;
    const float x = a.getX(), y = a.getY();

    juce::Path p;

    switch (icon)
    {
        case Icon::plus:
            p.startNewSubPath (x + s * 0.5f, y + s * 0.22f);
            p.lineTo (x + s * 0.5f, y + s * 0.78f);
            p.startNewSubPath (x + s * 0.22f, y + s * 0.5f);
            p.lineTo (x + s * 0.78f, y + s * 0.5f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::calendar:
            p.addRoundedRectangle (x + s * 0.16f, y + s * 0.24f, s * 0.68f, s * 0.6f, s * 0.12f);
            p.startNewSubPath (x + s * 0.16f, y + s * 0.42f);
            p.lineTo (x + s * 0.84f, y + s * 0.42f);
            p.startNewSubPath (x + s * 0.34f, y + s * 0.16f);
            p.lineTo (x + s * 0.34f, y + s * 0.3f);
            p.startNewSubPath (x + s * 0.66f, y + s * 0.16f);
            p.lineTo (x + s * 0.66f, y + s * 0.3f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::storage:
            p.addRoundedRectangle (x + s * 0.14f, y + s * 0.3f, s * 0.72f, s * 0.4f, s * 0.1f);
            p.startNewSubPath (x + s * 0.14f, y + s * 0.56f);
            p.lineTo (x + s * 0.86f, y + s * 0.56f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::visuals:
            p.addRoundedRectangle (x + s * 0.14f, y + s * 0.14f, s * 0.52f, s * 0.52f, s * 0.1f);
            p.addRoundedRectangle (x + s * 0.34f, y + s * 0.34f, s * 0.52f, s * 0.52f, s * 0.1f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::community:
            // Two people (community).
            p.addEllipse (x + s * 0.30f, y + s * 0.16f, s * 0.24f, s * 0.24f);
            p.addCentredArc (a.getCentreX(), a.getCentreY() + s * 0.10f, s * 0.30f, s * 0.24f, 0.0f,
                             juce::MathConstants<float>::pi, juce::MathConstants<float>::twoPi, true);
            p.addEllipse (x + s * 0.62f, y + s * 0.24f, s * 0.16f, s * 0.16f);
            p.startNewSubPath (x + s * 0.80f, y + s * 0.62f);
            p.quadraticTo (x + s * 0.80f, y + s * 0.44f, x + s * 0.70f, y + s * 0.42f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::more:
            for (int i = 0; i < 3; ++i)
            {
                p.startNewSubPath (x + s * 0.22f, y + s * (0.34f + 0.16f * (float) i));
                p.lineTo (x + s * 0.78f, y + s * (0.34f + 0.16f * (float) i));
            }
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::settings:
            // Sliders: reads as "settings" at 20 px far better than a gear.
            for (int i = 0; i < 3; ++i)
            {
                const float ly = y + s * (0.28f + 0.22f * (float) i);
                p.startNewSubPath (x + s * 0.16f, ly);
                p.lineTo (x + s * 0.84f, ly);

                const float knobX = x + s * (i == 0 ? 0.62f : (i == 1 ? 0.36f : 0.56f));
                p.addEllipse (knobX - s * 0.055f, ly - s * 0.055f, s * 0.11f, s * 0.11f);
            }
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::camera:
            p.addRoundedRectangle (x + s * 0.12f, y + s * 0.3f, s * 0.56f, s * 0.42f, s * 0.12f);
            p.startNewSubPath (x + s * 0.68f, y + s * 0.44f);
            p.lineTo (x + s * 0.88f, y + s * 0.34f);
            p.lineTo (x + s * 0.88f, y + s * 0.68f);
            p.lineTo (x + s * 0.68f, y + s * 0.58f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::microphone:
            // Capsule + basket + stand.
            p.addRoundedRectangle (x + s * 0.39f, y + s * 0.12f, s * 0.22f, s * 0.42f, s * 0.11f);
            p.addArc (x + s * 0.28f, y + s * 0.30f, s * 0.44f, s * 0.42f,
                      0.0f, juce::MathConstants<float>::pi, true);
            p.startNewSubPath (x + s * 0.5f, y + s * 0.72f);
            p.lineTo (x + s * 0.5f, y + s * 0.88f);
            p.startNewSubPath (x + s * 0.36f, y + s * 0.88f);
            p.lineTo (x + s * 0.64f, y + s * 0.88f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::countdown:
            p.addEllipse (x + s * 0.16f, y + s * 0.22f, s * 0.68f, s * 0.68f);
            p.startNewSubPath (x + s * 0.5f, y + s * 0.56f);
            p.lineTo (x + s * 0.5f, y + s * 0.36f);
            p.startNewSubPath (x + s * 0.38f, y + s * 0.14f);
            p.lineTo (x + s * 0.62f, y + s * 0.14f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::drafts:
            p.addEllipse (x + s * 0.14f, y + s * 0.14f, s * 0.72f, s * 0.72f);
            for (int i = 0; i < 4; ++i)
            {
                const float ang = (float) i * juce::MathConstants<float>::halfPi;
                const auto c = a.getCentre();
                p.startNewSubPath (c + juce::Point<float> (std::cos (ang), std::sin (ang)) * (s * 0.06f));
                p.lineTo (c + juce::Point<float> (std::cos (ang), std::sin (ang)) * (s * 0.24f));
            }
            stroke (g, p, colour, strokeWidth * 0.9f);
            break;

        case Icon::close:
            p.startNewSubPath (x + s * 0.3f, y + s * 0.3f);
            p.lineTo (x + s * 0.7f, y + s * 0.7f);
            p.startNewSubPath (x + s * 0.7f, y + s * 0.3f);
            p.lineTo (x + s * 0.3f, y + s * 0.7f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::chevronDown:
            p.startNewSubPath (x + s * 0.3f, y + s * 0.42f);
            p.lineTo (x + s * 0.5f, y + s * 0.62f);
            p.lineTo (x + s * 0.7f, y + s * 0.42f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::chevronLeft:
            p.startNewSubPath (x + s * 0.58f, y + s * 0.3f);
            p.lineTo (x + s * 0.38f, y + s * 0.5f);
            p.lineTo (x + s * 0.58f, y + s * 0.7f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::check:
            p.startNewSubPath (x + s * 0.28f, y + s * 0.52f);
            p.lineTo (x + s * 0.44f, y + s * 0.68f);
            p.lineTo (x + s * 0.74f, y + s * 0.34f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::download:
            p.startNewSubPath (x + s * 0.5f, y + s * 0.18f);
            p.lineTo (x + s * 0.5f, y + s * 0.62f);
            p.startNewSubPath (x + s * 0.34f, y + s * 0.48f);
            p.lineTo (x + s * 0.5f, y + s * 0.64f);
            p.lineTo (x + s * 0.66f, y + s * 0.48f);
            p.startNewSubPath (x + s * 0.22f, y + s * 0.78f);
            p.lineTo (x + s * 0.78f, y + s * 0.78f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::youtube:
            p.addRoundedRectangle (x + s * 0.1f, y + s * 0.26f, s * 0.8f, s * 0.5f, s * 0.14f);
            stroke (g, p, colour, strokeWidth);
            p.clear();
            p.startNewSubPath (x + s * 0.43f, y + s * 0.38f);
            p.lineTo (x + s * 0.64f, y + s * 0.51f);
            p.lineTo (x + s * 0.43f, y + s * 0.64f);
            p.closeSubPath();
            g.setColour (colour);
            g.fillPath (p);
            break;

        case Icon::instagram:
            p.addRoundedRectangle (x + s * 0.16f, y + s * 0.16f, s * 0.68f, s * 0.68f, s * 0.22f);
            p.addEllipse (x + s * 0.36f, y + s * 0.36f, s * 0.28f, s * 0.28f);
            stroke (g, p, colour, strokeWidth);
            g.setColour (colour);
            g.fillEllipse (x + s * 0.68f, y + s * 0.26f, s * 0.08f, s * 0.08f);
            break;

        case Icon::tiktok:
            p.startNewSubPath (x + s * 0.54f, y + s * 0.16f);
            p.lineTo (x + s * 0.54f, y + s * 0.64f);
            p.addArc (x + s * 0.26f, y + s * 0.5f, s * 0.28f, s * 0.28f, juce::MathConstants<float>::pi * 0.1f, juce::MathConstants<float>::pi * 1.9f, true);
            p.startNewSubPath (x + s * 0.54f, y + s * 0.24f);
            p.quadraticTo (x + s * 0.66f, y + s * 0.34f, x + s * 0.76f, y + s * 0.34f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::external:
            p.startNewSubPath (x + s * 0.5f, y + s * 0.5f);
            p.lineTo (x + s * 0.8f, y + s * 0.2f);
            p.startNewSubPath (x + s * 0.6f, y + s * 0.2f);
            p.lineTo (x + s * 0.8f, y + s * 0.2f);
            p.lineTo (x + s * 0.8f, y + s * 0.4f);
            p.addRoundedRectangle (x + s * 0.18f, y + s * 0.34f, s * 0.42f, s * 0.46f, s * 0.1f);
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::list:
            for (int i = 0; i < 3; ++i)
            {
                p.startNewSubPath (x + s * 0.22f, y + s * (0.32f + 0.18f * (float) i));
                p.lineTo (x + s * 0.78f, y + s * (0.32f + 0.18f * (float) i));
            }
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::waveform:
            for (int i = 0; i < 5; ++i)
            {
                const float h = 0.3f + 0.16f * (float) ((i * 3) % 4);
                const float cx = 0.24f + 0.13f * (float) i;
                p.startNewSubPath (x + s * cx, y + s * (0.5f - h * 0.5f));
                p.lineTo (x + s * cx, y + s * (0.5f + h * 0.5f));
            }
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::folder:
            p.startNewSubPath (x + s * 0.16f, y + s * 0.34f);
            p.lineTo (x + s * 0.16f, y + s * 0.76f);
            p.lineTo (x + s * 0.84f, y + s * 0.76f);
            p.lineTo (x + s * 0.84f, y + s * 0.34f);
            p.lineTo (x + s * 0.46f, y + s * 0.34f);
            p.lineTo (x + s * 0.38f, y + s * 0.24f);
            p.lineTo (x + s * 0.16f, y + s * 0.24f);
            p.closeSubPath();
            stroke (g, p, colour, strokeWidth);
            break;

        case Icon::dot:
            g.setColour (colour);
            g.fillEllipse (a.withSizeKeepingCentre (s * 0.28f, s * 0.28f));
            break;

        case Icon::sparkle:
            p.startNewSubPath (x + s * 0.5f, y + s * 0.18f);
            p.lineTo (x + s * 0.58f, y + s * 0.42f);
            p.lineTo (x + s * 0.82f, y + s * 0.5f);
            p.lineTo (x + s * 0.58f, y + s * 0.58f);
            p.lineTo (x + s * 0.5f, y + s * 0.82f);
            p.lineTo (x + s * 0.42f, y + s * 0.58f);
            p.lineTo (x + s * 0.18f, y + s * 0.5f);
            p.lineTo (x + s * 0.42f, y + s * 0.42f);
            p.closeSubPath();
            g.setColour (colour);
            g.fillPath (p);
            break;
    }
}

} // namespace bb::icons
