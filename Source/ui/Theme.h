/*
    BeatBridge — Theme.h
    Design tokens for the UI. Reconstructed frame-by-frame from the Konnect
    Instagram Reel (see docs/UI-UX-SPEC.md for the evidence behind each value).

    MIT license — see LICENSE.
*/

#pragma once

#include <BinaryData.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <string>

namespace bb::theme
{
/** std::string (UTF-8) to juce::String without mangling non-ASCII text. */
inline juce::String utf8 (const std::string& text)
{
    return juce::String::fromUTF8 (text.c_str(), (int) text.size());
}

//==============================================================================
// Surfaces. The panel is a stack of near-black neutrals, not pure black.
inline const juce::Colour windowBg      { 0xff17181b };
inline const juce::Colour railBg        { 0xff121316 };
inline const juce::Colour railBorder    { 0xff23252a };
inline const juce::Colour cardBg        { 0xff1b1d21 };
inline const juce::Colour cardBgRaised  { 0xff202329 };
inline const juce::Colour fieldBg       { 0xff24272d };
inline const juce::Colour fieldBgHover  { 0xff2a2d34 };
inline const juce::Colour popoverBg     { 0xff1e2026 };
inline const juce::Colour divider       { 0xff2b2e35 };
inline const juce::Colour border        { 0xff2e3138 };
inline const juce::Colour borderStrong  { 0xff3c4048 };

//==============================================================================
// Text.
inline const juce::Colour textPrimary   { 0xfff2f3f5 };
inline const juce::Colour textSecondary { 0xff9aa1ab };
inline const juce::Colour textTertiary  { 0xff6d747e };
inline const juce::Colour textOnLight   { 0xff1b1d21 };

//==============================================================================
// Accents. The avatar dot is a blue→violet gradient; the record dot is red.
inline const juce::Colour accentBlue    { 0xff4d7cff };
inline const juce::Colour accentViolet  { 0xff8b5cf6 };
inline const juce::Colour accentRed     { 0xffff4d4f };
inline const juce::Colour accentGreen   { 0xff34d399 };

// The "Post" style primary button is a warm off-white, not pure white.
inline const juce::Colour primaryBg     { 0xffeceade };
inline const juce::Colour primaryBgHover{ 0xfff7f5ea };
inline const juce::Colour primaryDisabled { 0xff3a3c42 };
inline const juce::Colour primaryTextDisabled { 0xff8b8f97 };
inline const juce::Colour secondaryBg   { 0xff2c2f36 };
inline const juce::Colour secondaryBgHover { 0xff353941 };

//==============================================================================
// Geometry.
inline constexpr float radiusCard = 18.0f;
inline constexpr float radiusPopover = 18.0f;
inline constexpr float radiusField = 10.0f;
inline constexpr float radiusPill = 999.0f;
inline constexpr float railWidth = 96.0f;
inline constexpr float headerHeight = 72.0f;
inline constexpr float contentInset = 22.0f;

// Base window size (the panel is resizable from here up).
inline constexpr int defaultWidth = 980;
inline constexpr int defaultHeight = 640;
inline constexpr int minWidth = 900;
inline constexpr int minHeight = 580;

//==============================================================================
// Motion. Strong ease-out curves (never the weak CSS built-ins), springs for
// anything the pointer drives. Durations follow the dev-library motion rules:
// UI feedback 100–160 ms, popovers 160–200 ms, page changes 240 ms.
namespace motion
{
inline constexpr double pressMs = 120.0;
inline constexpr double hoverMs = 140.0;
inline constexpr double popoverMs = 180.0;
inline constexpr double pageMs = 240.0;
inline constexpr double toggleMs = 220.0;

// cubic-bezier(0.23, 1, 0.32, 1)
inline float easeOut (float t)
{
    t = juce::jlimit (0.0f, 1.0f, t);
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

// cubic-bezier(0.77, 0, 0.175, 1)
inline float easeInOut (float t)
{
    t = juce::jlimit (0.0f, 1.0f, t);
    return t < 0.5f ? 4.0f * t * t * t
                    : 1.0f - std::pow (-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

inline float easeOutBack (float t)
{
    t = juce::jlimit (0.0f, 1.0f, t);
    const float c1 = 1.70158f, c3 = c1 + 1.0f;
    const float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}
} // namespace motion

//==============================================================================
/** A time-based animator: set a target, tick it every frame, read the value. */
class Anim
{
public:
    explicit Anim (float initial = 0.0f, float stiffness = 220.0f, float damping = 26.0f)
        : current (initial), target (initial), k (stiffness), c (damping) {}

    void setTarget (float t) noexcept { target = t; }
    void snap (float v) noexcept { current = target = v; velocity = 0.0f; }
    float targetValue() const noexcept { return target; }
    float value() const noexcept { return current; }
    bool isSettled() const noexcept { return std::abs (target - current) < 0.0005f && std::abs (velocity) < 0.005f; }

    /** dt in seconds (1/60 for a 60 Hz timer). */
    void tick (float dt) noexcept
    {
        if (dt <= 0.0f)
            return;

        // Critically-ish damped spring, clamped so it never explodes.
        const float accel = k * (target - current) - c * velocity;
        velocity += accel * dt;
        current += velocity * dt;

        if (std::abs (target - current) < 0.0004f && std::abs (velocity) < 0.004f)
        {
            current = target;
            velocity = 0.0f;
        }
    }

    /** Drives a timed tween instead of a spring (linear 0..1 progress). */
    void tickTween (float dt, float durationSeconds)
    {
        if (durationSeconds <= 0.0f)
        {
            current = target;
            return;
        }

        const float step = dt / durationSeconds;

        if (current < target)
            current = juce::jmin (target, current + step);
        else if (current > target)
            current = juce::jmax (target, current - step);
    }

private:
    float current = 0.0f, target = 0.0f, velocity = 0.0f;
    float k = 220.0f, c = 26.0f;
};

//==============================================================================
/** Inter, bundled with the plugin; falls back to the system sans if missing. */
namespace fonts
{
inline juce::Typeface::Ptr regular()  { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf,  (size_t) BinaryData::InterRegular_ttfSize);  return t; }
inline juce::Typeface::Ptr medium()   { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf,   (size_t) BinaryData::InterMedium_ttfSize);   return t; }
inline juce::Typeface::Ptr semiBold() { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, (size_t) BinaryData::InterSemiBold_ttfSize); return t; }
inline juce::Typeface::Ptr bold()     { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf,     (size_t) BinaryData::InterBold_ttfSize);     return t; }

enum class Weight { regular, medium, semiBold, bold };

inline juce::Font get (float height, Weight w = Weight::regular)
{
    juce::Typeface::Ptr tf;

    switch (w)
    {
        case Weight::medium:   tf = medium();   break;
        case Weight::semiBold: tf = semiBold(); break;
        case Weight::bold:     tf = bold();     break;
        case Weight::regular:
        default:               tf = regular();  break;
    }

    if (tf != nullptr)
        return juce::Font (juce::FontOptions (tf).withHeight (height));

    return juce::Font (juce::FontOptions (height));
}
} // namespace fonts

} // namespace bb::theme
