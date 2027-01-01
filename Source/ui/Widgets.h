/*
    BeatBridge — Widgets.h
    The small set of controls the panel is built from. Each one carries its own
    hover/press springs so the whole UI feels the same; the editor drives a single
    60 Hz clock and ticks everything (see Animated).

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

#include "ui/Icons.h"
#include "ui/Theme.h"

namespace bb::ui
{
/** Anything that wants a slice of the editor's frame clock. */
class Animated
{
public:
    virtual ~Animated() = default;
    virtual void tickFrame (float dtSeconds) = 0;
};

//==============================================================================
class Widget : public juce::Component,
               public Animated
{
public:
    Widget();

    void tickFrame (float dt) override;

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void()> onClick;

protected:
    theme::Anim hover { 0.0f, 260.0f, 30.0f };
    theme::Anim press { 0.0f, 300.0f, 32.0f };
    bool mouseOver = false;
};

//==============================================================================
class PillButton : public Widget
{
public:
    enum class Style { primary, secondary, ghost };

    PillButton (const juce::String& text, Style style = Style::secondary);

    void setText (const juce::String& t) { label = t; repaint(); }
    void setStyle (Style s) { style = s; repaint(); }
    void setIcon (icons::Icon i, bool showLeading = true) { icon = i; hasIcon = showLeading; repaint(); }
    void setDot (bool shouldShow, juce::Colour c = theme::accentRed) { showDot = shouldShow; dotColour = c; repaint(); }
    void setBusy (bool b) { busy = b; repaint(); }

    void paint (juce::Graphics&) override;

private:
    juce::String label;
    Style style;
    icons::Icon icon = icons::Icon::plus;
    bool hasIcon = false, showDot = false, busy = false;
    juce::Colour dotColour = theme::accentRed;
};

//==============================================================================
class IconButton : public Widget
{
public:
    IconButton (icons::Icon icon, float diameter = 40.0f);

    void setIcon (icons::Icon i) { which = i; repaint(); }
    void setAccentFill (bool b) { filled = b; repaint(); }

    void paint (juce::Graphics&) override;

private:
    icons::Icon which;
    float size;
    bool filled = false;
};

//==============================================================================
class ToggleSwitch : public Widget
{
public:
    ToggleSwitch (bool initialState = false);

    void setState (bool s, juce::NotificationType notify = juce::dontSendNotification);
    bool getState() const noexcept { return state; }

    std::function<void (bool)> onStateChange;

    void tickFrame (float dt) override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    bool state = false;
    theme::Anim knob { 0.0f, 340.0f, 30.0f };
};

//==============================================================================
class Chip : public Widget
{
public:
    Chip (const juce::String& text, icons::Icon icon = icons::Icon::dot, bool showClose = false);

    void setText (const juce::String& t) { label = t; repaint(); }
    void setFilled (bool f) { filled = f; repaint(); }

    void paint (juce::Graphics&) override;

private:
    juce::String label;
    icons::Icon which;
    bool close = false, filled = true;
};

//==============================================================================
class DestinationCard : public Widget
{
public:
    DestinationCard (icons::Icon icon, const juce::String& title, const juce::String& subtitle);

    void setSelected (bool s) { selected = s; repaint(); }
    bool isSelected() const noexcept { return selected; }
    void setBadge (const juce::String& text) { badge = text; repaint(); }

    void paint (juce::Graphics&) override;

private:
    icons::Icon which;
    juce::String titleText, subtitleText, badge;
    bool selected = false;
};

//==============================================================================
class SegmentedControl : public Widget
{
public:
    SegmentedControl (const juce::StringArray& items);

    void setSelected (int index, juce::NotificationType notify = juce::dontSendNotification);
    int getSelected() const noexcept { return selected; }

    std::function<void (int)> onChange;

    void tickFrame (float dt) override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::StringArray labels;
    int selected = 0;
    theme::Anim indicator { 0.0f, 320.0f, 30.0f };
};

//==============================================================================
class NavItem : public Widget
{
public:
    NavItem (icons::Icon icon, const juce::String& label, bool isActive = false);

    void setActive (bool a);
    void setBadge (int count);

    void paint (juce::Graphics&) override;

private:
    icons::Icon which;
    juce::String label;
    bool active = false;
    int badgeCount = 0;
    theme::Anim activeAnim { 0.0f, 300.0f, 28.0f };
};

//==============================================================================
class ProgressLine : public juce::Component,
                     public Animated
{
public:
    ProgressLine();

    void setProgress (double p);   // < 0 = indeterminate
    void tickFrame (float dt) override;
    void paint (juce::Graphics&) override;

private:
    double progress = -1.0;
    double shown = 0.0;
    float phase = 0.0f;
};

//==============================================================================
/** Scrolling bar meter fed from the master bus peak level. */
class LiveWaveform : public juce::Component,
                     public Animated
{
public:
    LiveWaveform();

    void pushPeak (float level);          // called from the editor's clock
    void clear();
    void setRecording (bool r) { recording = r; }
    void tickFrame (float dt) override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int numBars = 96;
    float bars[numBars] {};
    int writePos = 0;
    float lastPeak = 0.0f;
    bool recording = false;
    float phase = 0.0f;
};

//==============================================================================
/** 9:16 preview card (cover art / gradient + title line + waveform). */
class ThumbView : public juce::Component
{
public:
    ThumbView();

    void setImage (const juce::Image& img) { image = img; repaint(); }
    void setCaption (const juce::String& title, const juce::String& sub);
    void setCorner (float r) { corner = r; repaint(); }
    void setShowPlaceholder (bool s) { placeholder = s; repaint(); }
    void setBadge (bool s) { badge = s; repaint(); }

    void paint (juce::Graphics&) override;

private:
    juce::Image image;
    juce::String caption, subCaption;
    float corner = 18.0f;
    bool placeholder = false;
    bool badge = false;
};

//==============================================================================
/** Applies the panel's look to a juce::TextEditor (no border, dark field). */
void styleEditor (juce::TextEditor& ed, float height, bool multiline = false);

} // namespace bb::ui
