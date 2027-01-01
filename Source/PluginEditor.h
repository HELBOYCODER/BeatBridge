/*
    BeatBridge — PluginEditor.h
    The panel: rail, header, and the five states seen in the reference reel
    (Upload → Record → Review → Post → Posted), plus Settings.

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace bb
{

class BeatBridgeEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit BeatBridgeEditor (BeatBridgeProcessor&);
    ~BeatBridgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

    /** Screenshot / test harness: puts the real panel into a named state and
        settles every animation so a snapshot shows the finished state.
        Names: home, popover, recording, review, post, posted, settings. */
    void harnessShowState (const juce::String& name);

private:
    enum class Page { home, review, post, posted, settings };

    void setPage (Page newPage);
    void updateFromProcessor();
    void tick (float dt);
    void layoutRail();
    void layoutHeader();
    void layoutPage();
    void layoutPopover();
    void layoutRecordBar();
    void applyPageVisibility();

    void drawRail (juce::Graphics&);
    void drawHeader (juce::Graphics&);
    void drawHome (juce::Graphics&, float alpha, float offsetY);
    void drawReview (juce::Graphics&, float alpha, float offsetY);
    void drawPost (juce::Graphics&, float alpha, float offsetY);
    void drawPosted (juce::Graphics&, float alpha, float offsetY);
    void drawSettings (juce::Graphics&, float alpha, float offsetY);
    void drawPopover (juce::Graphics&);
    void drawRecordBar (juce::Graphics&);
    void drawField (juce::Graphics&, juce::Rectangle<float> r, bool focused);
    void drawSectionLabel (juce::Graphics&, const juce::String&, juce::Rectangle<float>);

    juce::Rectangle<float> cardBounds() const;
    juce::Rectangle<float> contentBounds() const;
    juce::String timerText() const;
    juce::String headerTitle() const;

    void startRecordingFromUi();
    void stopRecordingFromUi();
    void refreshEditorsFromProcessor();

    BeatBridgeProcessor& proc;

    Page page = Page::home;
    theme::Anim pageFade { 0.0f, 340.0f, 30.0f };
    theme::Anim popoverAnim { 0.0f, 320.0f, 28.0f };
    theme::Anim recordAnim { 0.0f, 260.0f, 24.0f };
    float pulse = 0.0f;
    float waveformClock = 0.0f;
    double lastUiUpdate = 0.0;
    BeatBridgeProcessor::Stage lastStage = BeatBridgeProcessor::Stage::idle;

    // Rail
    std::unique_ptr<ui::NavItem> navUpload, navSchedule, navStorage, navVisuals,
                                 navCommunity, navMore, navSettings;

    // Header
    std::unique_ptr<ui::Chip> chipRecord, chipDrafts;

    // Home
    juce::Rectangle<float> homeTile;
    std::unique_ptr<ui::LiveWaveform> liveWave;
    std::unique_ptr<ui::PillButton> homeRecord, homeArm;

    // Review
    std::unique_ptr<ui::IconButton> reviewBack;
    std::unique_ptr<ui::PillButton> reviewAgain, reviewSave, reviewPrimary;
    std::unique_ptr<ui::ThumbView> reviewThumb;
    std::unique_ptr<juce::TextEditor> titleEditor, tagsEditor, bpmEditor;

    // Post
    std::unique_ptr<ui::DestinationCard> cardYouTube, cardDownload, cardInstagram, cardTikTok;
    std::unique_ptr<ui::ToggleSwitch> promoSwitch;
    std::unique_ptr<juce::TextEditor> captionEditor;
    std::unique_ptr<ui::SegmentedControl> whenControl;
    std::unique_ptr<ui::ProgressLine> progressLine;
    std::unique_ptr<ui::PillButton> postCancel, postEdit, postConfirm;

    // Posted
    std::unique_ptr<ui::ThumbView> postedThumb;
    std::unique_ptr<ui::PillButton> openResult, recordAnother, doneButton;

    // Settings
    std::unique_ptr<juce::TextEditor> clientIdEditor, artistEditor, genreEditor, moodEditor, ffmpegEditor, outputEditor;
    std::unique_ptr<ui::PillButton> saveSettingsButton, browseFfmpeg, signInButton, signOutButton, chooseOutput;

    // Record popover
    std::unique_ptr<ui::ToggleSwitch> switchAudio, switchWaveform, switchCountdown;
    std::unique_ptr<ui::PillButton> popoverCancel, popoverRecord;
    std::unique_ptr<ui::IconButton> popoverList;
    bool popoverOpen = false;

    // Record bar
    std::unique_ptr<ui::PillButton> stopButton;

    std::vector<juce::Component*> pageControls;
    bool uiReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatBridgeEditor)
};

} // namespace bb
