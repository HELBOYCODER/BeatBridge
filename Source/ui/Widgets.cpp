/*
    BeatBridge - Widgets.cpp
    MIT license - see LICENSE.
*/

#include "ui/Widgets.h"

namespace bb::ui
{
namespace
{
juce::Colour mix (juce::Colour a, juce::Colour b, float t)
{
    return a.interpolatedWith (b, juce::jlimit (0.0f, 1.0f, t));
}
} // namespace

//==============================================================================
Widget::Widget()
{
    setInterceptsMouseClicks (true, false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Widget::tickFrame (float dt)
{
    const float before = hover.value() + press.value();
    hover.tick (dt);
    press.tick (dt);

    if (std::abs (before - (hover.value() + press.value())) > 0.0015f)
        repaint();
}

void Widget::mouseEnter (const juce::MouseEvent&)
{
    mouseOver = true;
    hover.setTarget (1.0f);
}

void Widget::mouseExit (const juce::MouseEvent&)
{
    mouseOver = false;
    hover.setTarget (0.0f);
    press.setTarget (0.0f);
}

void Widget::mouseDown (const juce::MouseEvent&)
{
    press.setTarget (1.0f);
}

void Widget::mouseUp (const juce::MouseEvent& e)
{
    press.setTarget (0.0f);

    if (isEnabled() && getLocalBounds().toFloat().contains (e.position) && onClick != nullptr)
        onClick();
}

//==============================================================================
PillButton::PillButton (const juce::String& text, Style s)
    : label (text), style (s)
{
    setSize (120, 44);
}

void PillButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float radius = r.getHeight() * 0.5f;

    const float scale = 1.0f - 0.03f * press.value();
    juce::Graphics::ScopedSaveState save (g);
    g.addTransform (juce::AffineTransform::scale (scale, scale, r.getCentreX(), r.getCentreY()));

    juce::Colour bg, fg;
    const bool on = isEnabled();

    switch (style)
    {
        case Style::primary:
            bg = on ? mix (theme::primaryBg, theme::primaryBgHover, hover.value()) : theme::primaryDisabled;
            fg = on ? theme::textOnLight : theme::primaryTextDisabled;
            break;

        case Style::secondary:
            bg = mix (theme::secondaryBg, theme::secondaryBgHover, hover.value());
            fg = on ? theme::textPrimary : theme::textTertiary;
            break;

        case Style::ghost:
        default:
            bg = juce::Colours::transparentBlack;
            fg = on ? mix (theme::textSecondary, theme::textPrimary, hover.value()) : theme::textTertiary;
            break;
    }

    if (style == Style::ghost)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f * hover.value()));
        g.fillRoundedRectangle (r, radius);
    }
    else
    {
        g.setColour (bg);
        g.fillRoundedRectangle (r, radius);
    }

    if (! on)
    {
        g.setOpacity (0.9f);
    }

    // Content: optional dot, optional icon, then the label.
    float textWidth = 0.0f;
    {
        const auto f = theme::fonts::get (juce::jmax (12.0f, r.getHeight() * 0.300f), theme::fonts::Weight::semiBold);
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, label, 0.0f, 0.0f);
        textWidth = ga.getBoundingBox (0, -1, true).getWidth();
    }

    const float dotSpace = showDot ? 14.0f : 0.0f;
    const float iconSpace = hasIcon ? 22.0f : 0.0f;
    const float total = textWidth + dotSpace + iconSpace;
    float x = r.getCentreX() - total * 0.5f;

    if (showDot)
    {
        g.setColour (dotColour);
        g.fillEllipse (x + 4.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
        x += dotSpace;
    }

    if (hasIcon)
    {
        icons::draw (g, icon, { x, r.getCentreY() - 8.0f, 16.0f, 16.0f }, fg, 1.6f);
        x += iconSpace;
    }

    g.setColour (fg);
    g.setFont (theme::fonts::get (juce::jmax (12.0f, r.getHeight() * 0.300f), theme::fonts::Weight::semiBold));
    g.drawFittedText (label, juce::Rectangle<float> (x, r.getY(), textWidth + 4.0f, r.getHeight()).toNearestInt(),
                      juce::Justification::centredLeft, 1);

    if (busy)
    {
        const float t = (float) (juce::Time::getMillisecondCounterHiRes() * 0.004);
        juce::Path arc;
        arc.addCentredArc (r.getRight() - 16.0f, r.getCentreY(), 5.0f, 5.0f, 0.0f, t, t + 3.6f, true);
        g.setColour (fg.withAlpha (0.85f));
        g.strokePath (arc, juce::PathStrokeType (1.6f));
    }
}

//==============================================================================
IconButton::IconButton (icons::Icon icon, float diameter)
    : which (icon), size (diameter)
{
    setSize ((int) diameter, (int) diameter);
}

void IconButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float scale = 1.0f - 0.04f * press.value();
    juce::Graphics::ScopedSaveState save (g);
    g.addTransform (juce::AffineTransform::scale (scale, scale, r.getCentreX(), r.getCentreY()));

    if (filled)
    {
        g.setColour (mix (theme::secondaryBg, theme::secondaryBgHover, hover.value()));
        g.fillEllipse (r);
    }
    else
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f * hover.value()));
        g.fillEllipse (r);
    }

    icons::draw (g, which, r.reduced (size * 0.28f), isEnabled() ? theme::textPrimary : theme::textTertiary, 1.7f);
}

//==============================================================================
ToggleSwitch::ToggleSwitch (bool initialState)
    : state (initialState)
{
    setSize (46, 28);
    knob.snap (initialState ? 1.0f : 0.0f);
}

void ToggleSwitch::setState (bool s, juce::NotificationType notify)
{
    state = s;
    knob.setTarget (s ? 1.0f : 0.0f);
    repaint();

    if (notify != juce::dontSendNotification && onStateChange != nullptr)
        onStateChange (state);
}

void ToggleSwitch::tickFrame (float dt)
{
    const float before = knob.value();
    Widget::tickFrame (dt);
    knob.tick (dt);
}

void ToggleSwitch::mouseUp (const juce::MouseEvent& e)
{
    Widget::mouseUp (e);

    if (isEnabled() && getLocalBounds().toFloat().contains (e.position))
        setState (! state, juce::sendNotificationSync);
}

void ToggleSwitch::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float h = r.getHeight();
    const float w = r.getWidth();
    const float radius = h * 0.5f;

    const float t = knob.value();

    const auto off = juce::Colour (0xff34373e);
    const auto on = theme::primaryBg;
    g.setColour (mix (off, on, t));
    g.fillRoundedRectangle (r, radius);

    if (t > 0.02f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.10f * t));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    const float knobSize = h - 6.0f;
    const float travel = w - knobSize - 6.0f;
    const auto knobRect = juce::Rectangle<float> (3.0f + travel * t, 3.0f, knobSize, knobSize);

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (knobRect.translated (0.0f, 1.0f));
    g.setColour (isEnabled() ? (t > 0.5f ? theme::textOnLight : juce::Colour (0xffd9dbe0)) : juce::Colour (0xff8b8f97));
    g.fillEllipse (knobRect);
}

//==============================================================================
Chip::Chip (const juce::String& text, icons::Icon icon, bool showClose)
    : label (text), which (icon), close (showClose)
{
    setSize (120, 32);
}

void Chip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float radius = r.getHeight() * 0.5f;

    if (filled)
    {
        g.setColour (mix (juce::Colour (0xff2a2d34), juce::Colour (0xff33373f), hover.value()));
        g.fillRoundedRectangle (r, radius);
    }
    else
    {
        g.setColour (juce::Colours::white.withAlpha (0.03f + 0.05f * hover.value()));
        g.fillRoundedRectangle (r, radius);
        g.setColour (juce::Colours::white.withAlpha (0.30f));
        g.drawRoundedRectangle (r, radius, 1.4f);
    }

    const auto fg = theme::textPrimary;
    float x = r.getX() + 11.0f;

    if (close)
    {
        icons::draw (g, icons::Icon::close, { x, r.getCentreY() - 6.0f, 12.0f, 12.0f }, theme::textSecondary, 1.6f);
        x += 16.0f;
    }
    else if (which != icons::Icon::dot)
    {
        icons::draw (g, which, { x, r.getCentreY() - 7.0f, 14.0f, 14.0f }, theme::textSecondary, 1.5f);
        x += 20.0f;
    }

    g.setColour (fg);
    g.setFont (theme::fonts::get (13.0f, theme::fonts::Weight::medium));
    g.drawFittedText (label, juce::Rectangle<float> (x, r.getY(), r.getRight() - x - 11.0f, r.getHeight()).toNearestInt(),
                      juce::Justification::centredLeft, 1);
}

//==============================================================================
DestinationCard::DestinationCard (icons::Icon icon, const juce::String& title, const juce::String& subtitle)
    : which (icon), titleText (title), subtitleText (subtitle)
{
    setSize (104, 92);
}

void DestinationCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.75f);

    g.setColour (mix (juce::Colour (0xff22252b), juce::Colour (0xff2a2e35), hover.value()));
    g.fillRoundedRectangle (r, 13.0f);

    g.setColour (selected ? theme::primaryBg.withAlpha (0.95f)
                          : juce::Colour (0xff3a3e46).withAlpha (isEnabled() ? 1.0f : 0.6f));
    g.drawRoundedRectangle (r, 13.0f, selected ? 1.6f : 1.0f);

    if (! isEnabled())
        g.setOpacity (0.55f);

    const auto fg = selected ? theme::textPrimary : theme::textPrimary.withAlpha (0.92f);

    icons::draw (g, which, { r.getCentreX() - 11.0f, r.getY() + 14.0f, 22.0f, 22.0f }, fg, 1.6f);

    g.setColour (fg);
    g.setFont (theme::fonts::get (12.5f, theme::fonts::Weight::semiBold));
    g.drawFittedText (titleText, juce::Rectangle<int> ((int) r.getX(), (int) (r.getY() + 42.0f), (int) r.getWidth(), 16),
                      juce::Justification::centred, 1);

    g.setColour (theme::textSecondary);
    g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
    g.drawFittedText (subtitleText, juce::Rectangle<int> ((int) r.getX(), (int) (r.getY() + 58.0f), (int) r.getWidth(), 14),
                      juce::Justification::centred, 1);

    if (selected)
    {
        const auto badgeR = juce::Rectangle<float> (r.getRight() - 19.0f, r.getY() + 7.0f, 13.0f, 13.0f);
        g.setColour (theme::primaryBg);
        g.fillEllipse (badgeR);
        icons::draw (g, icons::Icon::check, badgeR, theme::textOnLight, 1.7f);
    }
    else if (badge.isNotEmpty())
    {
        g.setColour (theme::textTertiary);
        g.setFont (theme::fonts::get (10.0f, theme::fonts::Weight::medium));
        g.drawText (badge, juce::Rectangle<int> ((int) (r.getRight() - 44.0f), (int) (r.getY() + 6.0f), 36, 12),
                    juce::Justification::centredRight, false);
    }
}

//==============================================================================
SegmentedControl::SegmentedControl (const juce::StringArray& items)
    : labels (items)
{
    setSize (240, 36);
}

void SegmentedControl::setSelected (int index, juce::NotificationType notify)
{
    selected = juce::jlimit (0, juce::jmax (0, labels.size() - 1), index);
    indicator.setTarget ((float) selected);
    repaint();

    if (notify != juce::dontSendNotification && onChange != nullptr)
        onChange (selected);
}

void SegmentedControl::tickFrame (float dt)
{
    Widget::tickFrame (dt);
    indicator.tick (dt);
}

void SegmentedControl::mouseUp (const juce::MouseEvent& e)
{
    Widget::mouseUp (e);

    if (! isEnabled() || labels.isEmpty())
        return;

    const float w = (float) getWidth() / (float) labels.size();
    const int index = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / w));

    if (index != selected)
        setSelected (index, juce::sendNotificationSync);
}

void SegmentedControl::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float radius = r.getHeight() * 0.5f;

    g.setColour (juce::Colour (0xff24272d));
    g.fillRoundedRectangle (r, radius);

    const float w = r.getWidth() / (float) juce::jmax (1, labels.size());
    const auto pill = juce::Rectangle<float> (r.getX() + w * indicator.value(), r.getY(), w, r.getHeight()).reduced (2.0f);

    g.setColour (juce::Colour (0xff3b3f47));
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);

    for (int i = 0; i < labels.size(); ++i)
    {
        const float distance = std::abs (indicator.value() - (float) i);
        const auto fg = mix (theme::textPrimary, theme::textSecondary, juce::jlimit (0.0f, 1.0f, distance));
        g.setColour (fg);
        g.setFont (theme::fonts::get (12.5f, theme::fonts::Weight::semiBold));
        g.drawFittedText (labels[i],
                          juce::Rectangle<int> ((int) (r.getX() + w * (float) i), (int) r.getY(), (int) w, (int) r.getHeight()),
                          juce::Justification::centred, 1);
    }
}

//==============================================================================
NavItem::NavItem (icons::Icon icon, const juce::String& text, bool isActive)
    : which (icon), label (text), active (isActive)
{
    activeAnim.snap (isActive ? 1.0f : 0.0f);
    setSize (64, 82);
}

void NavItem::setActive (bool a)
{
    if (active == a)
        return;

    active = a;
    activeAnim.setTarget (a ? 1.0f : 0.0f);
    repaint();
}

void NavItem::setBadge (int count)
{
    badgeCount = count;
    repaint();
}

void NavItem::paint (juce::Graphics& g)
{
    const float t = activeAnim.value();

    auto tile = juce::Rectangle<float> (6.0f, 0.0f, (float) getWidth() - 12.0f, 56.0f);

    if (t > 0.01f)
    {
        g.setColour (theme::primaryBg.withAlpha (t));
        g.fillRoundedRectangle (tile, 18.0f);
    }

    if (hover.value() > 0.01f && t < 0.99f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f * hover.value()));
        g.fillRoundedRectangle (tile, 18.0f);
    }

    const auto fg = mix (theme::textSecondary, theme::textOnLight, t);
    icons::draw (g, which, tile.withSizeKeepingCentre (22.0f, 22.0f), fg, 1.7f);

    const auto labelColour = mix (theme::textTertiary, theme::textPrimary, t);
    g.setColour (labelColour);
    g.setFont (theme::fonts::get (10.5f, theme::fonts::Weight::medium));
    g.drawFittedText (label, juce::Rectangle<int> (0, (int) (tile.getBottom() + 6.0f), getWidth(), 14),
                      juce::Justification::centred, 1);

    if (badgeCount > 0)
    {
        const auto badgeR = juce::Rectangle<float> (tile.getRight() - 13.0f, tile.getY() + 9.0f, 16.0f, 16.0f);
        g.setColour (mix (theme::secondaryBg, theme::primaryBg, t));
        g.fillEllipse (badgeR);
        g.setColour (mix (theme::textPrimary, theme::textOnLight, t));
        g.setFont (theme::fonts::get (9.5f, theme::fonts::Weight::bold));
        g.drawFittedText (juce::String (badgeCount), badgeR.toNearestInt(), juce::Justification::centred, 1);
    }
}

//==============================================================================
ProgressLine::ProgressLine()
{
    setInterceptsMouseClicks (false, false);
}

void ProgressLine::setProgress (double p)
{
    progress = p;
    repaint();
}

void ProgressLine::tickFrame (float dt)
{
    phase += dt * 0.55f;

    if (phase > 1.0f)
        phase -= 1.0f;

    if (progress >= 0.0)
    {
        const auto target = juce::jlimit (0.0, 1.0, progress);
        shown += (target - shown) * juce::jmin (1.0, dt * 6.0);
    }

    repaint();
}

void ProgressLine::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    r = r.withSizeKeepingCentre (r.getWidth(), 4.0f);
    const float radius = 2.0f;

    g.setColour (juce::Colour (0xff2c2f36));
    g.fillRoundedRectangle (r, radius);

    if (progress < 0.0)
    {
        const float w = r.getWidth() * 0.28f;
        const float x = r.getX() + (r.getWidth() + w) * phase - w;
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (r.toNearestInt());
        g.setColour (theme::primaryBg);
        g.fillRoundedRectangle (juce::Rectangle<float> (x, r.getY(), w, r.getHeight()), radius);
    }
    else
    {
        g.setColour (theme::primaryBg);
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * (float) shown), radius);
    }
}

//==============================================================================
LiveWaveform::LiveWaveform()
{
    setInterceptsMouseClicks (false, false);
}

void LiveWaveform::pushPeak (float level)
{
    bars[writePos] = juce::jlimit (0.0f, 1.0f, level);
    writePos = (writePos + 1) % numBars;
    repaint();
}

void LiveWaveform::clear()
{
    for (auto& b : bars)
        b = 0.0f;

    writePos = 0;
    repaint();
}

void LiveWaveform::tickFrame (float dt)
{
    phase += dt;
}

void LiveWaveform::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();

    if (r.isEmpty())
        return;

    const float barW = r.getWidth() / (float) numBars;

    for (int i = 0; i < numBars; ++i)
    {
        const int index = (writePos + i) % numBars;
        float v = bars[index];

        if (! recording)
            v *= 0.92f;

        if (v < 0.004f)
            continue;

        const float h = juce::jmax (2.0f, v * r.getHeight());
        const auto barR = juce::Rectangle<float> (r.getX() + barW * (float) i + barW * 0.22f,
                                                 r.getCentreY() - h * 0.5f,
                                                 juce::jmax (1.4f, barW * 0.56f),
                                                 h);

        const float alpha = 0.35f + 0.65f * juce::jlimit (0.0f, 1.0f, v * 1.6f);
        g.setColour (theme::accentViolet.interpolatedWith (theme::accentBlue, (float) i / (float) numBars).withAlpha (alpha));
        g.fillRoundedRectangle (barR, barR.getWidth() * 0.5f);
    }
}

//==============================================================================
ThumbView::ThumbView()
{
    setInterceptsMouseClicks (false, false);
}

void ThumbView::setCaption (const juce::String& title, const juce::String& sub)
{
    caption = title;
    subCaption = sub;
    repaint();
}

void ThumbView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    juce::Path clip;
    clip.addRoundedRectangle (r, corner);

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (clip);

    if (image.isValid())
    {
        g.drawImage (image, r, juce::RectanglePlacement::fillDestination);
    }
    else
    {
        juce::ColourGradient grad (juce::Colour (0xff1b2a6b), r.getX(), r.getBottom(),
                                   juce::Colour (0xff6b2fb5), r.getRight(), r.getY(), false);
        g.setGradientFill (grad);
        g.fillRect (r);

        // Soft glow, like the reference thumbnails.
        juce::ColourGradient glow (theme::accentBlue.withAlpha (0.45f), r.getCentreX(), r.getCentreY() * 0.7f,
                                   juce::Colours::transparentBlack, r.getCentreX(), r.getBottom(), true);
        g.setGradientFill (glow);
        g.fillRect (r);

        if (placeholder)
        {
            icons::draw (g, icons::Icon::waveform, r.withSizeKeepingCentre (r.getWidth() * 0.4f, r.getWidth() * 0.4f),
                         juce::Colours::white.withAlpha (0.55f), 2.0f);
        }
    }

    if (badge)
    {
        const float d = juce::jmax (16.0f, r.getWidth() * 0.18f);
        const auto circle = juce::Rectangle<float> (r.getRight() - d - 6.0f, r.getBottom() - d - 6.0f, d, d);
        g.setColour (theme::windowBg);
        g.fillEllipse (circle.expanded (2.0f));
        g.setColour (theme::textPrimary);
        g.fillEllipse (circle);
        icons::draw (g, icons::Icon::check, circle.reduced (d * 0.26f), theme::textOnLight, 2.0f);
    }

    if (caption.isNotEmpty() && ! image.isValid())
    {
        auto textR = r.reduced (juce::jmax (8.0f, r.getWidth() * 0.07f));
        const float textH = juce::jlimit (18.0f, 40.0f, r.getWidth() * 0.12f);
        textR = textR.removeFromBottom (textH * 2.0f);

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (textR.expanded (6.0f, 4.0f), 8.0f);

        g.setColour (juce::Colours::white);
        g.setFont (theme::fonts::get (textH, theme::fonts::Weight::semiBold));
        g.drawFittedText (caption, textR.removeFromTop (textH).toNearestInt(), juce::Justification::centredLeft, 1);

        if (subCaption.isNotEmpty())
        {
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.setFont (theme::fonts::get (textH * 0.72f, theme::fonts::Weight::medium));
            g.drawFittedText (subCaption, textR.toNearestInt(), juce::Justification::centredLeft, 1);
        }
    }
}

//==============================================================================
void styleEditor (juce::TextEditor& ed, float height, bool multiline)
{
    ed.setFont (theme::fonts::get (13.5f, theme::fonts::Weight::regular));
    ed.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    ed.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    ed.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    ed.setColour (juce::TextEditor::textColourId, theme::textPrimary);
    ed.setColour (juce::TextEditor::highlightColourId, theme::accentBlue.withAlpha (0.35f));
    ed.setColour (juce::TextEditor::highlightedTextColourId, theme::textPrimary);
    ed.setIndents (12, (int) (height * 0.5f - 9.0f));
    ed.setMultiLine (multiline, multiline);
    ed.setReturnKeyStartsNewLine (multiline);
    ed.setJustification (juce::Justification::centredLeft);
    ed.setCaretPosition (0);
}

} // namespace bb::ui
