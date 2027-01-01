/*
    BeatBridge - PluginEditor.cpp
    MIT license - see LICENSE.
*/

#include "PluginEditor.h"

#include "platform/Credentials.h"
#include "render/CoverArt.h"
#include "render/Ffmpeg.h"
#include "ui/Icons.h"

namespace bb
{
namespace
{
constexpr float pad = 22.0f;

juce::String twoDigits (int v)
{
    return juce::String (v).paddedLeft ('0', 2);
}
} // namespace

//==============================================================================
BeatBridgeEditor::BeatBridgeEditor (BeatBridgeProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    setSize (theme::defaultWidth, theme::defaultHeight);
    setResizable (true, true);
    setResizeLimits (theme::minWidth, theme::minHeight, 1600, 1100);
    setOpaque (true);

    // ---- rail -------------------------------------------------------------
    navUpload    = std::make_unique<ui::NavItem> (icons::Icon::plus, "Upload", true);
    navSchedule  = std::make_unique<ui::NavItem> (icons::Icon::calendar, "Schedule");
    navStorage   = std::make_unique<ui::NavItem> (icons::Icon::storage, "Storage");
    navVisuals   = std::make_unique<ui::NavItem> (icons::Icon::visuals, "Visuals");
    navCommunity = std::make_unique<ui::NavItem> (icons::Icon::community, "Community");
    navMore      = std::make_unique<ui::NavItem> (icons::Icon::more, "More");
    navSettings  = std::make_unique<ui::NavItem> (icons::Icon::settings, "Settings");

    for (auto* n : { navUpload.get(), navSchedule.get(), navStorage.get(), navVisuals.get(),
                     navCommunity.get(), navMore.get(), navSettings.get() })
        addAndMakeVisible (*n);

    navUpload->onClick    = [this] { setPage (Page::home); };
    navSettings->onClick  = [this] { setPage (Page::settings); };
    navStorage->onClick   = [this] { setPage (Page::settings); };
    navSchedule->onClick  = [this] { setPage (Page::home); };
    navVisuals->onClick   = [this] { setPage (Page::home); };
    navCommunity->onClick = [this] { setPage (Page::home); };
    navMore->onClick      = [this] { setPage (Page::settings); };

    navSchedule->setBadge (proc.getDraftsCount());

    // ---- header -----------------------------------------------------------
    chipRecord = std::make_unique<ui::Chip> ("Record screen", icons::Icon::close, true);
    chipRecord->onClick = [this]
    {
        popoverOpen = ! popoverOpen;
        popoverAnim.setTarget (popoverOpen ? 1.0f : 0.0f);
        resized();
        repaint();
    };

    chipDrafts = std::make_unique<ui::Chip> ("Drafts " + juce::String (proc.getDraftsCount()), icons::Icon::drafts, false);
    chipDrafts->setFilled (true);
    chipDrafts->onClick = [this] { setPage (Page::home); };

    addAndMakeVisible (*chipRecord);
    addAndMakeVisible (*chipDrafts);

    // ---- home -------------------------------------------------------------
    liveWave = std::make_unique<ui::LiveWaveform>();
    addAndMakeVisible (*liveWave);

    homeRecord = std::make_unique<ui::PillButton> ("Record screen", ui::PillButton::Style::primary);
    homeRecord->setDot (true);
    homeRecord->onClick = [this] { startRecordingFromUi(); };
    addAndMakeVisible (*homeRecord);

    homeArm = std::make_unique<ui::PillButton> ("Arm the master bus", ui::PillButton::Style::ghost);
    homeArm->setIcon (icons::Icon::waveform);
    homeArm->onClick = [this] { startRecordingFromUi(); };
    addAndMakeVisible (*homeArm);

    // ---- review -----------------------------------------------------------
    reviewBack = std::make_unique<ui::IconButton> (icons::Icon::chevronLeft, 34.0f);
    reviewBack->onClick = [this] { stopRecordingFromUi(); setPage (Page::home); };
    addAndMakeVisible (*reviewBack);

    reviewAgain = std::make_unique<ui::PillButton> ("Record again", ui::PillButton::Style::secondary);
    reviewAgain->onClick = [this] { proc.cancelRecording(); setPage (Page::home); startRecordingFromUi(); };
    addAndMakeVisible (*reviewAgain);

    reviewSave = std::make_unique<ui::PillButton> ("Save", ui::PillButton::Style::secondary);
    reviewSave->onClick = [this]
    {
        proc.setTitle (titleEditor->getText());
        proc.setTags (tagsEditor->getText());
        proc.saveSettings();
        proc.setStatusText ("Draft saved.");
    };
    addAndMakeVisible (*reviewSave);

    reviewThumb = std::make_unique<ui::ThumbView>();
    addAndMakeVisible (*reviewThumb);

    titleEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*titleEditor, 42.0f);
    titleEditor->setText (proc.getTitle(), juce::dontSendNotification);
    titleEditor->setTextToShowWhenEmpty ("Type Beat title", theme::textTertiary);
    titleEditor->onTextChange = [this] { proc.setTitle (titleEditor->getText()); };
    addAndMakeVisible (*titleEditor);

    tagsEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*tagsEditor, 76.0f, true);
    tagsEditor->setText (proc.getTags(), juce::dontSendNotification);
    tagsEditor->setTextToShowWhenEmpty ("extra tags, comma separated", theme::textTertiary);
    tagsEditor->onTextChange = [this] { proc.setTags (tagsEditor->getText()); };
    addAndMakeVisible (*tagsEditor);

    bpmEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*bpmEditor, 42.0f);
    bpmEditor->setInputRestrictions (3, "0123456789");
    bpmEditor->setTextToShowWhenEmpty ("auto", theme::textTertiary);
    bpmEditor->onTextChange = [this]
    {
        proc.setBpmOverride (bpmEditor->getText().getIntValue());
        proc.setStatusText ({});
    };
    addAndMakeVisible (*bpmEditor);

    reviewPrimary = std::make_unique<ui::PillButton> ("Post", ui::PillButton::Style::primary);
    reviewPrimary->onClick = [this] { setPage (Page::post); };
    addAndMakeVisible (*reviewPrimary);

    // ---- post -------------------------------------------------------------
    cardYouTube   = std::make_unique<ui::DestinationCard> (icons::Icon::youtube, "YouTube", "Full video");
    cardDownload  = std::make_unique<ui::DestinationCard> (icons::Icon::download, "Download", "File only");
    cardInstagram = std::make_unique<ui::DestinationCard> (icons::Icon::instagram, "Instagram", "Reel");
    cardTikTok    = std::make_unique<ui::DestinationCard> (icons::Icon::tiktok, "TikTok", "Connect");

    cardInstagram->setEnabled (false);
    cardInstagram->setBadge ("soon");
    cardTikTok->setEnabled (false);
    cardTikTok->setBadge ("soon");

    cardYouTube->setSelected (true);
    cardYouTube->onClick = [this] { cardYouTube->setSelected (true); cardDownload->setSelected (false); repaint(); };
    cardDownload->onClick = [this] { cardDownload->setSelected (true); cardYouTube->setSelected (false); repaint(); };

    for (auto* c : std::initializer_list<juce::Component*> { cardYouTube.get(), cardDownload.get(),
                                                             cardInstagram.get(), cardTikTok.get() })
        addAndMakeVisible (*c);

    promoSwitch = std::make_unique<ui::ToggleSwitch> (false);
    addAndMakeVisible (*promoSwitch);

    captionEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*captionEditor, 40.0f);
    captionEditor->setTextToShowWhenEmpty ("New beat", theme::textTertiary);
    addAndMakeVisible (*captionEditor);

    whenControl = std::make_unique<ui::SegmentedControl> (juce::StringArray { "Now", "Schedule" });
    whenControl->setSelected (0);
    addAndMakeVisible (*whenControl);

    progressLine = std::make_unique<ui::ProgressLine>();
    addAndMakeVisible (*progressLine);

    postCancel = std::make_unique<ui::PillButton> ("Cancel", ui::PillButton::Style::secondary);
    postCancel->onClick = [this] { proc.cancelJob(); setPage (Page::review); };
    addAndMakeVisible (*postCancel);

    postEdit = std::make_unique<ui::PillButton> ("Edit", ui::PillButton::Style::secondary);
    postEdit->onClick = [this] { setPage (Page::review); };
    addAndMakeVisible (*postEdit);

    postConfirm = std::make_unique<ui::PillButton> ("Post", ui::PillButton::Style::primary);
    postConfirm->onClick = [this]
    {
        const bool toYouTube = cardYouTube->isEnabled() && ! cardDownload->isSelected();

        if (toYouTube && (! proc.youtube().hasClientId() || ! proc.youtube().isSignedIn()))
        {
            proc.setStatusText ("Connect YouTube in Settings first - otherwise use Download file.");
            setPage (Page::settings);
            return;
        }

        proc.renderVideo (toYouTube);
    };
    addAndMakeVisible (*postConfirm);

    // ---- posted -----------------------------------------------------------
    postedThumb = std::make_unique<ui::ThumbView>();
    postedThumb->setCorner (16.0f);
    addAndMakeVisible (*postedThumb);

    openResult = std::make_unique<ui::PillButton> ("Open", ui::PillButton::Style::secondary);
    openResult->onClick = [this]
    {
        const auto id = proc.getLastVideoId();

        if (id.isNotEmpty())
            juce::URL (YouTubeClient::videoUrl (id)).launchInDefaultBrowser();
        else if (proc.getLastVideoFile().existsAsFile())
            proc.getLastVideoFile().revealToUser();
    };
    addAndMakeVisible (*openResult);

    recordAnother = std::make_unique<ui::PillButton> ("Record another", ui::PillButton::Style::secondary);
    recordAnother->onClick = [this] { proc.cancelRecording(); setPage (Page::home); };
    addAndMakeVisible (*recordAnother);

    doneButton = std::make_unique<ui::PillButton> ("Done", ui::PillButton::Style::primary);
    doneButton->onClick = [this] { setPage (Page::home); };
    addAndMakeVisible (*doneButton);

    // ---- settings ---------------------------------------------------------
    clientIdEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*clientIdEditor, 40.0f);
    clientIdEditor->setText (proc.youtube().getClientId(), juce::dontSendNotification);
    clientIdEditor->setTextToShowWhenEmpty ("xxxxx.apps.googleusercontent.com", theme::textTertiary);
    addAndMakeVisible (*clientIdEditor);

    artistEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*artistEditor, 40.0f);
    artistEditor->setText (proc.getArtist(), juce::dontSendNotification);
    artistEditor->setTextToShowWhenEmpty ("producer name", theme::textTertiary);
    addAndMakeVisible (*artistEditor);

    genreEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*genreEditor, 40.0f);
    genreEditor->setText (proc.getGenre(), juce::dontSendNotification);
    addAndMakeVisible (*genreEditor);

    moodEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*moodEditor, 40.0f);
    moodEditor->setText (proc.getMood(), juce::dontSendNotification);
    addAndMakeVisible (*moodEditor);

    ffmpegEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*ffmpegEditor, 40.0f);
    ffmpegEditor->setReadOnly (true);
    ffmpegEditor->setText (Ffmpeg::findExecutable().getFullPathName(), juce::dontSendNotification);
    ffmpegEditor->setTextToShowWhenEmpty ("ffmpeg not found - see the note below", theme::textTertiary);
    addAndMakeVisible (*ffmpegEditor);

    browseFfmpeg = std::make_unique<ui::PillButton> ("Choose", ui::PillButton::Style::secondary);
    browseFfmpeg->onClick = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser> ("ffmpeg executable");

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, chooser] (const juce::FileChooser& fc)
                              {
                                  const auto file = fc.getResult();

                                  if (file.existsAsFile())
                                  {
                                      proc.setFfmpegPath (file);
                                      ffmpegEditor->setText (file.getFullPathName(), juce::dontSendNotification);
                                  }
                              });
    };
    addAndMakeVisible (*browseFfmpeg);

    outputEditor = std::make_unique<juce::TextEditor>();
    ui::styleEditor (*outputEditor, 40.0f);
    outputEditor->setReadOnly (true);
    outputEditor->setText (proc.getOutputFolder().getFullPathName(), juce::dontSendNotification);
    addAndMakeVisible (*outputEditor);

    chooseOutput = std::make_unique<ui::PillButton> ("Choose", ui::PillButton::Style::secondary);
    chooseOutput->onClick = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser> ("where the videos go");

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this, chooser] (const juce::FileChooser& fc)
                              {
                                  const auto dir = fc.getResult();

                                  if (dir.isDirectory())
                                  {
                                      proc.setOutputFolder (dir);
                                      proc.setStatusText ("Videos will be saved to " + dir.getFullPathName());
                                  }
                              });
    };
    addAndMakeVisible (*chooseOutput);

    saveSettingsButton = std::make_unique<ui::PillButton> ("Save settings", ui::PillButton::Style::primary);
    saveSettingsButton->onClick = [this]
    {
        proc.setArtist (artistEditor->getText());
        proc.setGenre (genreEditor->getText());
        proc.setMood (moodEditor->getText());
        proc.youtube().setClientId (clientIdEditor->getText());
        proc.saveSettings();
        proc.setStatusText ("Settings saved.");
    };
    addAndMakeVisible (*saveSettingsButton);

    signInButton = std::make_unique<ui::PillButton> ("Connect YouTube", ui::PillButton::Style::secondary);
    signInButton->onClick = [this]
    {
        proc.youtube().setClientId (clientIdEditor->getText());
        proc.saveSettings();
        proc.signInToYouTube();
    };
    addAndMakeVisible (*signInButton);

    signOutButton = std::make_unique<ui::PillButton> ("Sign out", ui::PillButton::Style::ghost);
    signOutButton->onClick = [this] { proc.signOutOfYouTube(); };
    addAndMakeVisible (*signOutButton);

    // ---- record popover ---------------------------------------------------
    switchAudio = std::make_unique<ui::ToggleSwitch> (true);
    switchAudio->setEnabled (false); // the master bus is the source, always
    switchWaveform = std::make_unique<ui::ToggleSwitch> (true);
    switchCountdown = std::make_unique<ui::ToggleSwitch> (false);
    addAndMakeVisible (*switchAudio);
    addAndMakeVisible (*switchWaveform);
    addAndMakeVisible (*switchCountdown);

    popoverList = std::make_unique<ui::IconButton> (icons::Icon::list, 40.0f);
    popoverList->setAccentFill (true);
    addAndMakeVisible (*popoverList);

    popoverCancel = std::make_unique<ui::PillButton> ("Cancel", ui::PillButton::Style::secondary);
    popoverCancel->onClick = [this]
    {
        popoverOpen = false;
        popoverAnim.setTarget (0.0f);
        resized();
        repaint();
    };
    addAndMakeVisible (*popoverCancel);

    popoverRecord = std::make_unique<ui::PillButton> ("Record", ui::PillButton::Style::primary);
    popoverRecord->setDot (true);
    popoverRecord->onClick = [this]
    {
        popoverOpen = false;
        popoverAnim.setTarget (0.0f);
        resized();
        startRecordingFromUi();
    };
    addAndMakeVisible (*popoverRecord);

    // ---- record bar -------------------------------------------------------
    stopButton = std::make_unique<ui::PillButton> ("Stop", ui::PillButton::Style::primary);
    stopButton->onClick = [this] { stopRecordingFromUi(); };
    addAndMakeVisible (*stopButton);

    // ---- page control index ----------------------------------------------
    pageControls = std::vector<juce::Component*> {
        liveWave.get(), homeRecord.get(), homeArm.get(),
        reviewBack.get(), reviewAgain.get(), reviewSave.get(), reviewThumb.get(),
        titleEditor.get(), tagsEditor.get(), bpmEditor.get(), reviewPrimary.get(),
        cardYouTube.get(), cardDownload.get(), cardInstagram.get(), cardTikTok.get(),
        promoSwitch.get(), captionEditor.get(), whenControl.get(), progressLine.get(),
        postCancel.get(), postEdit.get(), postConfirm.get(),
        postedThumb.get(), openResult.get(), recordAnother.get(), doneButton.get(),
        clientIdEditor.get(), artistEditor.get(), genreEditor.get(), moodEditor.get(),
        ffmpegEditor.get(), outputEditor.get(), browseFfmpeg.get(), chooseOutput.get(),
        saveSettingsButton.get(), signInButton.get(), signOutButton.get()
    };

    proc.setStatusText ({});
    pageFade.snap (1.0f);

    uiReady = true;
    applyPageVisibility();
    resized();
    repaint();

    startTimerHz (60);
}

BeatBridgeEditor::~BeatBridgeEditor()
{
    stopTimer();
}

//==============================================================================
juce::Rectangle<float> BeatBridgeEditor::contentBounds() const
{
    return juce::Rectangle<float> ((float) theme::railWidth, 0.0f,
                                   (float) getWidth() - theme::railWidth, (float) getHeight());
}

juce::Rectangle<float> BeatBridgeEditor::cardBounds() const
{
    auto c = contentBounds().reduced (pad, 0.0f);
    return c.withTrimmedTop (theme::headerHeight).withTrimmedBottom (18.0f);
}

juce::String BeatBridgeEditor::headerTitle() const
{
    switch (page)
    {
        case Page::home:     return "Upload";
        case Page::review:   return "Record";
        case Page::post:     return "Upload";
        case Page::posted:   return "Upload";
        case Page::settings: return "Settings";
    }

    return "Upload";
}

juce::String BeatBridgeEditor::timerText() const
{
    const int total = (int) std::floor (proc.getRecordedSeconds());
    return juce::String (total / 60) + ":" + twoDigits (total % 60);
}

//==============================================================================
void BeatBridgeEditor::setPage (Page newPage)
{
    if (page == newPage)
        return;

    page = newPage;
    pageFade.snap (0.0f);
    pageFade.setTarget (1.0f);

    navUpload->setActive (newPage != Page::settings);
    navSettings->setActive (newPage == Page::settings);

    applyPageVisibility();
    resized();
    repaint();
}

void BeatBridgeEditor::applyPageVisibility()
{
    const bool homeVisible = page == Page::home && (! popoverOpen || popoverAnim.value() < 0.5f);

    for (auto* c : std::initializer_list<juce::Component*> { liveWave.get(), homeRecord.get(), homeArm.get() })
        c->setVisible (homeVisible);

    for (auto* c : std::initializer_list<juce::Component*> { reviewBack.get(), reviewAgain.get(), reviewSave.get(),
                                                              reviewThumb.get(), titleEditor.get(), tagsEditor.get(),
                                                              bpmEditor.get(), reviewPrimary.get() })
        c->setVisible (page == Page::review);

    for (auto* c : std::initializer_list<juce::Component*> { cardYouTube.get(), cardDownload.get(), cardInstagram.get(),
                                                              cardTikTok.get(), promoSwitch.get(), captionEditor.get(),
                                                              whenControl.get(), progressLine.get(), postCancel.get(),
                                                              postEdit.get(), postConfirm.get() })
        c->setVisible (page == Page::post);

    for (auto* c : std::initializer_list<juce::Component*> { postedThumb.get(), openResult.get(),
                                                              recordAnother.get(), doneButton.get() })
        c->setVisible (page == Page::posted);

    for (auto* c : std::initializer_list<juce::Component*> { clientIdEditor.get(), artistEditor.get(),
                                                              genreEditor.get(), moodEditor.get(), ffmpegEditor.get(),
                                                              outputEditor.get(), browseFfmpeg.get(), chooseOutput.get(),
                                                              saveSettingsButton.get(), signInButton.get(), signOutButton.get() })
        c->setVisible (page == Page::settings);

    const bool popoverVisible = popoverOpen || popoverAnim.value() > 0.01f;

    for (auto* c : std::initializer_list<juce::Component*> { switchAudio.get(), switchWaveform.get(),
                                                              switchCountdown.get(), popoverList.get(),
                                                              popoverCancel.get(), popoverRecord.get() })
        c->setVisible (popoverVisible);

    stopButton->setVisible (proc.getStage() == BeatBridgeProcessor::Stage::recording);
}

//==============================================================================
void BeatBridgeEditor::resized()
{
    // setSize() during construction calls resized() before the children exist.
    if (! uiReady)
        return;

    layoutRail();
    layoutHeader();
    layoutPage();
    layoutPopover();
    layoutRecordBar();
    applyPageVisibility();
}

void BeatBridgeEditor::layoutRail()
{
    const int x = 16;
    int y = 58;

    for (auto* n : { navUpload.get(), navSchedule.get(), navStorage.get(), navVisuals.get(),
                     navCommunity.get(), navMore.get() })
    {
        n->setBounds (x, y, 64, 82);
        y += 84;
    }

    navSettings->setBounds (x, getHeight() - 100, 64, 82);
}

void BeatBridgeEditor::layoutHeader()
{
    const auto header = contentBounds().reduced (pad, 0.0f).withHeight (theme::headerHeight);

    const int titleWidth = 150;
    const int chipY = (int) (header.getCentreY() - 16.0f);

    chipRecord->setBounds ((int) header.getX() + titleWidth, chipY, 148, 32);
    chipDrafts->setBounds ((int) header.getX() + titleWidth + 158, chipY, 104, 32);
}

void BeatBridgeEditor::layoutPage()
{
    const auto card = cardBounds().reduced (24.0f, 22.0f);

    // ---- home ----
    {
        const float tile = 168.0f;
        homeTile = juce::Rectangle<float> (tile, tile)
                       .withCentre ({ card.getCentreX(), card.getY() + 150.0f });

        liveWave->setBounds (juce::Rectangle<float> (card.getCentreX() - 190.0f, card.getY() + 4.0f, 380.0f, 36.0f)
                                 .toNearestInt());

        homeRecord->setBounds (juce::Rectangle<float> (190.0f, 46.0f)
                                   .withCentre ({ card.getCentreX(), homeTile.getBottom() + 132.0f })
                                   .toNearestInt());

        homeArm->setBounds (juce::Rectangle<float> (220.0f, 40.0f)
                                .withCentre ({ card.getCentreX(), homeTile.getBottom() + 180.0f })
                                .toNearestInt());
    }

    // ---- review: preview on the left, editable metadata column on the right ----
    {
        reviewBack->setBounds ((int) card.getX(), (int) card.getY() - 4, 34, 34);

        reviewSave->setBounds ((int) card.getRight() - 96, (int) card.getY() - 6, 96, 40);
        reviewAgain->setBounds ((int) card.getRight() - 96 - 136, (int) card.getY() - 6, 128, 40);

        const float thumbW = 186.0f, thumbH = thumbW * 16.0f / 9.0f;
        const auto thumb = juce::Rectangle<float> (thumbW, thumbH)
                               .withCentre ({ card.getX() + thumbW * 0.5f, card.getCentreY() + 6.0f });
        reviewThumb->setBounds (thumb.toNearestInt());

        const float colX = card.getX() + thumbW + 40.0f;
        const float colW = juce::jmin (520.0f, card.getRight() - colX);

        titleEditor->setBounds ((int) colX, (int) (card.getY() + 110.0f), (int) colW, 42);
        bpmEditor->setBounds ((int) colX, (int) (card.getY() + 196.0f), 96, 42);
        tagsEditor->setBounds ((int) colX, (int) (card.getY() + 286.0f), (int) colW, 78);

        reviewPrimary->setBounds (juce::Rectangle<float> (200.0f, 46.0f)
                                      .withPosition (colX, card.getBottom() - 46.0f)
                                      .toNearestInt());
    }

    // ---- post: one 760 px column, like the reference panel ----
    {
        const float colX = card.getX();
        const float colW = juce::jmin (760.0f, card.getWidth());
        const float top = card.getY() + 44.0f;

        float x = colX;

        for (auto* c : std::initializer_list<juce::Component*> { cardYouTube.get(), cardDownload.get(),
                                                                 cardInstagram.get(), cardTikTok.get() })
        {
            c->setBounds ((int) x, (int) top + 20, 108, 92);
            x += 120.0f;
        }

        promoSwitch->setBounds ((int) (colX + colW) - 46, (int) (top + 134.0f), 46, 28);

        captionEditor->setBounds ((int) colX + 118, (int) (top + 186.0f), (int) colW - 118, 40);
        whenControl->setBounds ((int) colX + 118, (int) (top + 242.0f), 260, 36);

        progressLine->setBounds ((int) colX, (int) (top + 306.0f), (int) colW, 4);

        const int footerY = (int) (card.getBottom() - 46.0f);
        postConfirm->setBounds ((int) (colX + colW) - 172, footerY, 172, 46);
        postEdit->setBounds ((int) (colX + colW) - 172 - 132, footerY, 120, 44);
        postCancel->setBounds ((int) (colX + colW) - 172 - 132 - 132, footerY, 120, 44);
    }

    // ---- posted ----
    {
        const float thumbW = 128.0f, thumbH = thumbW * 16.0f / 9.0f;
        const auto thumb = juce::Rectangle<float> (thumbW, thumbH)
                               .withCentre ({ card.getCentreX(), card.getY() + 60.0f + thumbH * 0.5f });
        postedThumb->setBounds (thumb.toNearestInt());

        const auto row = juce::Rectangle<float> (juce::jmin (420.0f, card.getWidth()), 56.0f)
                             .withCentre ({ card.getCentreX(), thumb.getBottom() + 118.0f });

        openResult->setBounds ((int) (row.getRight() - 106.0f), (int) (row.getCentreY() - 18.0f), 90, 36);

        const float buttonsY = card.getBottom() - 48.0f;
        recordAnother->setBounds ((int) (card.getCentreX() - 158.0f), (int) buttonsY, 150, 44);
        doneButton->setBounds ((int) (card.getCentreX() + 8.0f), (int) buttonsY, 150, 46);
    }

    // ---- settings ----
    {
        const float fieldW = 380.0f;
        const float fx = card.getX() + juce::jmin (520.0f, card.getWidth() * 0.52f);
        float y = card.getY() + 26.0f;

        artistEditor->setBounds ((int) fx, (int) y, (int) fieldW, 40); y += 58.0f;
        genreEditor->setBounds ((int) fx, (int) y, (int) fieldW, 40); y += 58.0f;
        moodEditor->setBounds ((int) fx, (int) y, (int) fieldW, 40); y += 58.0f;
        clientIdEditor->setBounds ((int) fx, (int) y, (int) fieldW, 40); y += 58.0f;
        ffmpegEditor->setBounds ((int) fx, (int) y, (int) fieldW - 104.0f, 40);
        browseFfmpeg->setBounds ((int) (fx + fieldW - 96.0f), (int) y, 96, 40); y += 58.0f;
        outputEditor->setBounds ((int) fx, (int) y, (int) fieldW - 104.0f, 40);
        chooseOutput->setBounds ((int) (fx + fieldW - 96.0f), (int) y, 96, 40); y += 70.0f;

        signInButton->setBounds ((int) card.getX(), (int) (card.getBottom() - 54.0f), 180, 44);
        signOutButton->setBounds ((int) card.getX() + 192, (int) (card.getBottom() - 52.0f), 100, 42);
        saveSettingsButton->setBounds ((int) card.getRight() - 172, (int) (card.getBottom() - 54.0f), 172, 46);
    }
}

void BeatBridgeEditor::layoutPopover()
{
    const auto card = cardBounds();
    const auto popW = 384.0f, popH = 252.0f;

    const juce::Rectangle<float> pop (card.getX(), card.getBottom() - popH - 12.0f, popW, popH);

    const float rowX = pop.getX() + 22.0f;
    float rowY = pop.getY() + 22.0f;

    for (auto* sw : { switchAudio.get(), switchWaveform.get(), switchCountdown.get() })
    {
        sw->setBounds ((int) (pop.getRight() - 22.0f - 46.0f), (int) rowY + 12, 46, 28);
        rowY += 52.0f;
    }

    const int footY = (int) (pop.getBottom() - 22.0f - 42.0f);
    popoverList->setBounds ((int) rowX, footY, 42, 42);
    popoverCancel->setBounds ((int) rowX + 54, footY, 96, 42);
    popoverRecord->setBounds ((int) pop.getRight() - 22 - 132, footY, 132, 42);
}

void BeatBridgeEditor::layoutRecordBar()
{
    const auto card = cardBounds();
    const auto barW = 322.0f, barH = 62.0f;

    stopButton->setBounds (juce::Rectangle<float> (86.0f, 40.0f)
                               .withCentre ({ card.getCentreX() + barW * 0.5f - 60.0f,
                                              card.getBottom() - barH * 0.5f - 12.0f })
                               .toNearestInt());
}

//==============================================================================
void BeatBridgeEditor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const double dtMs = lastUiUpdate > 0.0 ? now - lastUiUpdate : 16.0;
    lastUiUpdate = now;

    tick ((float) juce::jlimit (0.001, 0.05, dtMs / 1000.0));
    updateFromProcessor();
}

void BeatBridgeEditor::tick (float dt)
{
    pageFade.tick (dt);
    popoverAnim.tick (dt);
    recordAnim.tick (dt);

    pulse += dt;
    waveformClock += dt;

    if (waveformClock > 0.033f)
    {
        waveformClock = 0.0f;

        if (proc.getStage() == BeatBridgeProcessor::Stage::recording)
            liveWave->pushPeak (proc.getMeterPeak() * 3.0f);
    }

    // Fade the page's controls with the page itself.
    const float alpha = theme::motion::easeOut (pageFade.value());

    for (auto* c : pageControls)
        if (c->isVisible())
            c->setAlpha (alpha);

    applyPageVisibility();

    if (proc.getStage() == BeatBridgeProcessor::Stage::rendering
        || proc.getStage() == BeatBridgeProcessor::Stage::uploading)
        progressLine->setProgress (proc.getJobProgress());

    repaint();
}

void BeatBridgeEditor::updateFromProcessor()
{
    const auto stage = proc.getStage();

    if (stage == lastStage)
        return;

    lastStage = stage;

    switch (stage)
    {
        case BeatBridgeProcessor::Stage::recording:
            recordAnim.setTarget (1.0f);
            navSchedule->setBadge (proc.getDraftsCount());
            break;

        case BeatBridgeProcessor::Stage::analysing:
            recordAnim.setTarget (0.0f);
            break;

        case BeatBridgeProcessor::Stage::review:
        {
            recordAnim.setTarget (0.0f);

            const auto analysis = proc.getAnalysis();
            const auto meta = proc.buildMetadata();

            reviewThumb->setImage (CoverArt::render ({}, theme::utf8 (meta.title),
                                                     analysis.bpmText(), analysis.keyText(), 540, 960));
            reviewThumb->setCaption (theme::utf8 (meta.title), analysis.bpmText());

            bpmEditor->setText (analysis.hasBeat ? juce::String ((int) std::lround (analysis.bpm)) : juce::String(),
                                juce::dontSendNotification);
            refreshEditorsFromProcessor();

            setPage (Page::review);
            resized();
            break;
        }

        case BeatBridgeProcessor::Stage::rendering:
        case BeatBridgeProcessor::Stage::uploading:
            progressLine->setProgress (-1.0);
            setPage (Page::post);
            resized();
            break;

        case BeatBridgeProcessor::Stage::done:
        {
            progressLine->setProgress (1.0);

            const auto meta = proc.buildMetadata();
            postedThumb->setImage (CoverArt::render ({}, theme::utf8 (meta.title), {}, {}, 360, 640));
    postedThumb->setBadge (true);
            postedThumb->setCaption ({}, {});

            const auto id = proc.getLastVideoId();
            openResult->setText (id.isNotEmpty() ? "Open" : "Show file");
            openResult->setEnabled (id.isNotEmpty() || proc.getLastVideoFile().existsAsFile());

            setPage (Page::posted);
            resized();
            break;
        }

        case BeatBridgeProcessor::Stage::failed:
            progressLine->setProgress (0.0);
            break;

        case BeatBridgeProcessor::Stage::idle:
        default:
            recordAnim.setTarget (0.0f);
            break;
    }

    applyPageVisibility();
    repaint();
}

//==============================================================================
void BeatBridgeEditor::harnessShowState (const juce::String& name)
{
    popoverOpen = false;
    popoverAnim.snap (0.0f);
    recordAnim.snap (0.0f);

    if (name == "popover" || name == "recording")
    {
        proc.harnessSetStage (name == "recording" ? BeatBridgeProcessor::Stage::recording
                                                  : BeatBridgeProcessor::Stage::idle);

        if (name == "popover")
        {
            popoverOpen = true;
            popoverAnim.snap (1.0f);
        }
        else
        {
            recordAnim.snap (1.0f);
            liveWave->clear();

            for (int i = 0; i < 96; ++i)
            {
                const float wobble = 0.35f + 0.45f * std::sin ((float) i * 0.7f) + 0.18f * std::sin ((float) i * 2.3f);
                liveWave->pushPeak (juce::jlimit (0.12f, 1.0f, wobble * (0.5f + 0.5f * std::sin ((float) i * 0.13f))));
            }
        }

        setPage (Page::home);
    }
    else if (name == "home")
    {
        proc.harnessSetStage (BeatBridgeProcessor::Stage::idle);
        setPage (Page::home);
    }
    else if (name == "review" || name == "post" || name == "posted")
    {
        const auto analysis = proc.getAnalysis();
        const auto meta = proc.buildMetadata();

        reviewThumb->setImage (CoverArt::render ({}, theme::utf8 (meta.title), analysis.bpmText(), analysis.keyText(), 540, 960));
        reviewThumb->setCaption (theme::utf8 (meta.title), analysis.bpmText());
        postedThumb->setImage (CoverArt::render ({}, theme::utf8 (meta.title), {}, {}, 360, 640));
    postedThumb->setBadge (true);
        postedThumb->setCaption ({}, {});

        titleEditor->setText (proc.getTitle(), juce::dontSendNotification);
        tagsEditor->setText (proc.getTags(), juce::dontSendNotification);
        bpmEditor->setText (analysis.hasBeat ? juce::String ((int) std::lround (analysis.bpm)) : juce::String(),
                            juce::dontSendNotification);

        if (name == "review")
        {
            proc.harnessSetStage (BeatBridgeProcessor::Stage::review);
            setPage (Page::review);
        }
        else if (name == "post")
        {
            proc.harnessSetStage (BeatBridgeProcessor::Stage::rendering);
            progressLine->setProgress (-1.0);

            for (int i = 0; i < 40; ++i)
                progressLine->tickFrame (0.02f);
            setPage (Page::post);
        }
        else
        {
            proc.harnessSetStage (BeatBridgeProcessor::Stage::done);
            progressLine->setProgress (1.0);
            openResult->setText ("Open");
            setPage (Page::posted);
        }
    }
    else if (name == "settings")
    {
        proc.harnessSetStage (BeatBridgeProcessor::Stage::idle);
        setPage (Page::settings);
    }

    pageFade.snap (1.0f);
    lastStage = proc.getStage();
    applyPageVisibility();
    resized();

    for (auto* c : pageControls)
        c->setAlpha (1.0f);

    repaint();
}

//==============================================================================
void BeatBridgeEditor::startRecordingFromUi()
{
    if (proc.startRecording())
        navSchedule->setBadge (proc.getDraftsCount());

    applyPageVisibility();
    resized();
    repaint();
}

void BeatBridgeEditor::stopRecordingFromUi()
{
    if (proc.getStage() == BeatBridgeProcessor::Stage::recording)
        proc.stopRecording();

    applyPageVisibility();
    resized();
    repaint();
}

void BeatBridgeEditor::refreshEditorsFromProcessor()
{
    titleEditor->setText (proc.getTitle(), juce::dontSendNotification);
    tagsEditor->setText (proc.getTags(), juce::dontSendNotification);
}

//==============================================================================
void BeatBridgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::windowBg);

    drawRail (g);
    drawHeader (g);

    const auto card = cardBounds();
    g.setColour (theme::cardBg);
    g.fillRoundedRectangle (card, theme::radiusCard);
    g.setColour (theme::border);
    g.drawRoundedRectangle (card.reduced (0.5f), theme::radiusCard, 1.0f);

    const auto eased = theme::motion::easeOut (pageFade.value());
    const float alpha = eased;
    const float offset = (1.0f - eased) * 12.0f;

    switch (page)
    {
        case Page::home:     drawHome (g, alpha, offset); break;
        case Page::review:   drawReview (g, alpha, offset); break;
        case Page::post:     drawPost (g, alpha, offset); break;
        case Page::posted:   drawPosted (g, alpha, offset); break;
        case Page::settings: drawSettings (g, alpha, offset); break;
    }

    drawPopover (g);
    drawRecordBar (g);
}

void BeatBridgeEditor::drawRail (juce::Graphics& g)
{
    const juce::Rectangle<float> rail (0.0f, 0.0f, theme::railWidth, (float) getHeight());
    g.setColour (theme::railBg);
    g.fillRect (rail);
    g.setColour (theme::railBorder);
    g.fillRect (rail.getRight() - 1.0f, 0.0f, 1.0f, rail.getHeight());

    // Logo mark: a small bridge / waveform glyph.
    const auto mark = juce::Rectangle<float> (theme::railWidth * 0.5f - 13.0f, 20.0f, 26.0f, 26.0f);
    g.setColour (theme::textPrimary.withAlpha (0.92f));

    juce::Path p;
    p.startNewSubPath (mark.getX(), mark.getBottom() - 6.0f);
    p.quadraticTo (mark.getCentreX(), mark.getY() - 2.0f, mark.getRight(), mark.getBottom() - 6.0f);
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (theme::accentBlue.withAlpha (0.9f));
    g.fillEllipse (mark.getCentreX() - 2.5f, mark.getBottom() - 8.5f, 5.0f, 5.0f);
}

void BeatBridgeEditor::drawHeader (juce::Graphics& g)
{
    const auto header = contentBounds().reduced (pad, 0.0f).withHeight (theme::headerHeight);

    g.setColour (theme::textPrimary);
    g.setFont (theme::fonts::get (30.0f, theme::fonts::Weight::bold));
    g.drawText (headerTitle(), juce::Rectangle<float> (header.getX(), header.getY(), 150.0f, header.getHeight()).toNearestInt(),
                juce::Justification::centredLeft, false);

    // Avatar: the blue → violet dot from the reference UI.
    const auto avatar = juce::Rectangle<float> (header.getRight() - 34.0f, header.getCentreY() - 17.0f, 34.0f, 34.0f);
    juce::ColourGradient grad (theme::accentBlue, avatar.getX(), avatar.getBottom(),
                               theme::accentViolet, avatar.getRight(), avatar.getY(), false);
    g.setGradientFill (grad);
    g.fillEllipse (avatar);

    const auto channel = proc.youtube().getChannelTitle();

    if (proc.youtube().isSignedIn() && channel.isNotEmpty())
    {
        g.setColour (theme::textTertiary);
        g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::medium));
        g.drawText (channel, juce::Rectangle<float> (avatar.getX() - 180.0f, header.getY(), 170.0f, header.getHeight()).toNearestInt(),
                    juce::Justification::centredRight, true);
    }
}

void BeatBridgeEditor::drawField (juce::Graphics& g, juce::Rectangle<float> r, bool focused)
{
    g.setColour (focused ? theme::fieldBgHover : theme::fieldBg);
    g.fillRoundedRectangle (r, theme::radiusField);
    g.setColour (focused ? theme::borderStrong : theme::border);
    g.drawRoundedRectangle (r.reduced (0.5f), theme::radiusField, 1.0f);
}

void BeatBridgeEditor::drawSectionLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r)
{
    g.setColour (theme::textSecondary);
    g.setFont (theme::fonts::get (12.0f, theme::fonts::Weight::medium));
    g.drawText (text, r.toNearestInt(), juce::Justification::centredLeft, true);
}

//==============================================================================
void BeatBridgeEditor::drawHome (juce::Graphics& g, float alpha, float offsetY)
{
    juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (alpha);

    const auto card = cardBounds().reduced (24.0f, 22.0f);
    auto tile = homeTile.translated (0.0f, offsetY);

    juce::ColourGradient glow (theme::accentBlue.withAlpha (0.16f), tile.getCentreX(), tile.getY(),
                               juce::Colours::transparentBlack, tile.getCentreX(), tile.getBottom() + 70.0f, false);
    g.setGradientFill (glow);
    g.fillRoundedRectangle (tile.expanded (22.0f), 28.0f);

    g.setColour (theme::cardBgRaised);
    g.fillRoundedRectangle (tile, 24.0f);
    g.setColour (theme::borderStrong);
    g.drawRoundedRectangle (tile.reduced (0.5f), 24.0f, 1.2f);

    icons::draw (g, icons::Icon::plus, tile.withSizeKeepingCentre (38.0f, 38.0f).translated (0.0f, -8.0f),
                 theme::textPrimary, 2.2f);

    g.setColour (theme::textSecondary);
    g.setFont (theme::fonts::get (12.5f, theme::fonts::Weight::semiBold));
    g.drawText ("Upload", tile.withHeight (18.0f).withY (tile.getCentreY() + 14.0f).toNearestInt(),
                juce::Justification::centred, false);

    const auto stage = proc.getStage();

    const auto titleRect = juce::Rectangle<float> (card.getX(), tile.getBottom() + 26.0f, card.getWidth(), 24.0f);
    g.setColour (theme::textPrimary);
    g.setFont (theme::fonts::get (17.0f, theme::fonts::Weight::semiBold));
    g.drawText ("Catch the beat straight off your master bus",
                titleRect.toNearestInt(), juce::Justification::centred, true);

    juce::String hint = "Press record, play the beat from the top, then stop. No export.";

    if (stage == BeatBridgeProcessor::Stage::recording)
        hint = "Listening...  " + timerText() + "   press Stop on the pill below";
    else if (stage == BeatBridgeProcessor::Stage::idle && proc.getDraftsCount() > 0)
        hint = juce::String (proc.getDraftsCount()) + " capture(s) in Drafts. Press record for a new one.";

    g.setColour (theme::textSecondary);
    g.setFont (theme::fonts::get (12.5f, theme::fonts::Weight::regular));
    g.drawText (hint, juce::Rectangle<float> (card.getX(), titleRect.getBottom() + 6.0f, card.getWidth(), 20.0f).toNearestInt(),
                juce::Justification::centred, true);

    const auto status = proc.getStatusText();

    if (status.isNotEmpty())
    {
        g.setColour (stage == BeatBridgeProcessor::Stage::failed ? theme::accentRed : theme::textTertiary);
        g.setFont (theme::fonts::get (11.5f, theme::fonts::Weight::medium));
        g.drawFittedText (status,
                          juce::Rectangle<float> (card.getX(), card.getBottom() - 26.0f, card.getWidth(), 18.0f).toNearestInt(),
                          juce::Justification::centred, 2);
    }
}

void BeatBridgeEditor::drawReview (juce::Graphics& g, float alpha, float offsetY)
{
    juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (alpha);

    const auto card = cardBounds().reduced (24.0f, 22.0f);
    const auto analysis = proc.getAnalysis();

    const auto thumb = reviewThumb->getBounds().toFloat();

    juce::ColourGradient glow (theme::accentBlue.withAlpha (0.30f), thumb.getCentreX(), thumb.getCentreY(),
                               juce::Colours::transparentBlack, thumb.getCentreX(), thumb.getBottom() + 40.0f, true);
    g.setGradientFill (glow);
    g.fillRoundedRectangle (thumb.expanded (22.0f), 26.0f);

    const float colX = thumb.getRight() + 36.0f;
    const float colW = juce::jmin (520.0f, card.getRight() - colX);

    // Header line + editable metadata.
    g.setColour (theme::textPrimary);
    g.setFont (theme::fonts::get (18.0f, theme::fonts::Weight::semiBold));
    g.drawText ("Captured " + timerText(),
                juce::Rectangle<float> (colX, card.getY() + 14.0f, colW, 22.0f).toNearestInt(),
                juce::Justification::centredLeft, false);

    drawSectionLabel (g, "Title", { colX, card.getY() + 88.0f, 200.0f, 16.0f });
    drawField (g, titleEditor->getBounds().toFloat(), titleEditor->hasKeyboardFocus (false));

    const juce::String bpm = analysis.hasBeat ? juce::String ((int) std::lround (analysis.bpm)) + " BPM" : juce::String ("BPM ?");
    const juce::String key = analysis.hasKey ? juce::String (analysis.keyText()) : juce::String ("Key ?");
    const juce::String camelot = analysis.hasKey ? juce::String (analysis.camelotText()) : juce::String();

    drawSectionLabel (g, "Tempo (editable)", { colX, card.getY() + 170.0f, 200.0f, 16.0f });
    drawField (g, bpmEditor->getBounds().toFloat(), bpmEditor->hasKeyboardFocus (false));

    g.setColour (theme::textSecondary);
    g.setFont (theme::fonts::get (12.0f, theme::fonts::Weight::medium));
    g.drawText ("Key: " + key + (camelot.isNotEmpty() ? "  (" + camelot + ")" : ""),
                juce::Rectangle<float> (colX + 112.0f, card.getY() + 196.0f, colW - 112.0f, 42.0f).toNearestInt(),
                juce::Justification::centredLeft, true);

    drawSectionLabel (g, "Tags", { colX, card.getY() + 262.0f, 200.0f, 16.0f });
    drawField (g, tagsEditor->getBounds().toFloat(), tagsEditor->hasKeyboardFocus (false));

    // What the generator will send.
    const auto meta = proc.buildMetadata();

    g.setColour (theme::textTertiary);
    g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
    g.drawFittedText (theme::utf8 (meta.title) + "   " + bpm + "   " + key,
                      juce::Rectangle<float> (colX, card.getBottom() - 76.0f, colW, 18.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1);

    const auto status = proc.getStatusText();

    if (status.isNotEmpty())
    {
        g.setColour (theme::textTertiary);
        g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
        g.drawFittedText (status, juce::Rectangle<float> (card.getX(), card.getBottom() - 18.0f, card.getWidth(), 16.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1);
    }
}

void BeatBridgeEditor::drawPost (juce::Graphics& g, float alpha, float offsetY)
{
    juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (alpha);

    const auto card = cardBounds().reduced (24.0f, 22.0f);
    const float colW = juce::jmin (760.0f, card.getWidth());
    const float top = card.getY() + 44.0f;

    g.setColour (theme::textPrimary);
    g.setFont (theme::fonts::get (18.0f, theme::fonts::Weight::semiBold));
    g.drawText ("Post", juce::Rectangle<float> (card.getX(), card.getY(), 200.0f, 22.0f).toNearestInt(),
                juce::Justification::centredLeft, false);

    drawSectionLabel (g, "Where it goes", { card.getX(), card.getY() + 40.0f, 200.0f, 16.0f });

    g.setColour (theme::textSecondary);
    g.setFont (theme::fonts::get (11.5f, theme::fonts::Weight::medium));
    g.drawText ("More", juce::Rectangle<float> (card.getX() + colW - 58.0f, card.getY() + 40.0f, 42.0f, 16.0f).toNearestInt(),
                juce::Justification::centredRight, false);
    icons::draw (g, icons::Icon::chevronDown,
                 { card.getX() + colW - 12.0f, card.getY() + 43.0f, 10.0f, 10.0f }, theme::textSecondary, 1.4f);

    drawSectionLabel (g, "Paid promo", { card.getX(), top + 128.0f, 200.0f, 16.0f });
    g.setColour (theme::textTertiary);
    g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
    g.drawText ("Adds #ad", juce::Rectangle<float> (card.getX(), top + 145.0f, 200.0f, 14.0f).toNearestInt(),
                juce::Justification::centredLeft, false);

    drawSectionLabel (g, "Caption", { card.getX(), top + 198.0f, 160.0f, 18.0f });
    drawField (g, captionEditor->getBounds().toFloat(), captionEditor->hasKeyboardFocus (false));

    drawSectionLabel (g, "When", { card.getX(), top + 251.0f, 160.0f, 18.0f });

    g.setColour (theme::divider);
    g.fillRect (card.getX(), top + 292.0f, colW, 1.0f);

    g.setColour (theme::textTertiary);
    g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::medium));
    g.drawText ("Keep this open", juce::Rectangle<float> (card.getX(), top + 318.0f, colW, 16.0f).toNearestInt(),
                juce::Justification::centred, false);

    const auto status = proc.getStatusText();

    if (status.isNotEmpty())
    {
        g.setColour (proc.getStage() == BeatBridgeProcessor::Stage::failed ? theme::accentRed : theme::textTertiary);
        g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
        g.drawFittedText (status, juce::Rectangle<float> (card.getX(), top + 340.0f, colW, 18.0f).toNearestInt(),
                          juce::Justification::centred, 2);
    }

    const auto footer = juce::Rectangle<float> (card.getX(), card.getBottom() - 46.0f, colW, 46.0f);
    g.setColour (theme::divider);
    g.fillRect (footer.getX(), footer.getY() - 16.0f, footer.getWidth(), 1.0f);
}

void BeatBridgeEditor::drawPosted (juce::Graphics& g, float alpha, float offsetY)
{
    juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (alpha);

    const auto card = cardBounds().reduced (24.0f, 22.0f);
    const auto thumb = postedThumb->getBounds().toFloat();

    juce::ignoreUnused (thumb);

    g.setColour (theme::textPrimary);
    g.setFont (theme::fonts::get (20.0f, theme::fonts::Weight::semiBold));
    g.drawText ("Posted", juce::Rectangle<float> (card.getX(), thumb.getBottom() + 18.0f, card.getWidth(), 26.0f).toNearestInt(),
                juce::Justification::centred, false);

    const bool hasVideo = proc.getLastVideoId().isNotEmpty();
    const auto row = juce::Rectangle<float> (juce::jmin (420.0f, card.getWidth()), 56.0f)
                         .withCentre ({ card.getCentreX(), thumb.getBottom() + 118.0f });

    g.setColour (theme::cardBgRaised);
    g.fillRoundedRectangle (row, 14.0f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (row.reduced (0.5f), 14.0f, 1.0f);

    icons::draw (g, hasVideo ? icons::Icon::youtube : icons::Icon::download,
                 { row.getX() + 16.0f, row.getCentreY() - 10.0f, 20.0f, 20.0f }, theme::textSecondary, 1.6f);

    g.setColour (theme::textPrimary);
    g.setFont (theme::fonts::get (13.0f, theme::fonts::Weight::semiBold));
    g.drawText (hasVideo ? "YouTube" : "Video file",
                juce::Rectangle<float> (row.getX() + 48.0f, row.getY() + 10.0f, 220.0f, 16.0f).toNearestInt(),
                juce::Justification::centredLeft, false);

    g.setColour (theme::textSecondary);
    g.setFont (theme::fonts::get (11.5f, theme::fonts::Weight::regular));
    g.drawText (hasVideo ? ("Posted  " + YouTubeClient::videoUrl (proc.getLastVideoId()))
                         : proc.getLastVideoFile().getFileName(),
                juce::Rectangle<float> (row.getX() + 48.0f, row.getY() + 28.0f, row.getWidth() - 160.0f, 16.0f).toNearestInt(),
                juce::Justification::centredLeft, true);

    const auto status = proc.getStatusText();

    if (status.isNotEmpty())
    {
        g.setColour (theme::textTertiary);
        g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
        g.drawFittedText (status, juce::Rectangle<float> (card.getX(), card.getBottom() - 88.0f, card.getWidth(), 18.0f).toNearestInt(),
                          juce::Justification::centred, 2);
    }
}

void BeatBridgeEditor::drawSettings (juce::Graphics& g, float alpha, float offsetY)
{
    juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (alpha);

    const auto card = cardBounds().reduced (24.0f, 22.0f);
    const float fieldW = 380.0f;
    const float fx = card.getX() + juce::jmin (520.0f, card.getWidth() * 0.52f);

    float y = card.getY() + 26.0f;
    const juce::StringArray labels { "Producer name", "Genre", "Mood", "Google OAuth Client ID", "ffmpeg", "Output folder" };

    for (int i = 0; i < labels.size(); ++i)
    {
        drawSectionLabel (g, labels[i], { card.getX(), y + 12.0f, fx - card.getX() - 20.0f, 18.0f });

        if (i < 4)
            drawField (g, juce::Rectangle<float> (fx, y, fieldW, 40.0f), false);
        else if (i == 4)
            drawField (g, juce::Rectangle<float> (fx, y, fieldW - 104.0f, 40.0f), false);
        else
            drawField (g, juce::Rectangle<float> (fx, y, fieldW - 104.0f, 40.0f), false);

        y += 58.0f;
    }

    // The one thing a new user has to do for YouTube.
    g.setColour (theme::textTertiary);
    g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
    g.drawFittedText ("Free: create a Desktop OAuth client in Google Cloud, paste its Client ID here. "
                      "No secret is stored or shipped.",
                      juce::Rectangle<float> (card.getX(), y - 6.0f, fieldW + (fx - card.getX()) + 96.0f, 34.0f).toNearestInt(),
                      juce::Justification::topLeft, 2);

    const juce::String ffmpegNote = Ffmpeg::findExecutable().existsAsFile()
                                        ? "ffmpeg: " + Ffmpeg::version (Ffmpeg::findExecutable())
                                        : "ffmpeg not found - drop it beside the plugin, or pick it with Choose.";

    g.setColour (theme::textTertiary);
    g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::regular));
    g.drawFittedText (ffmpegNote,
                      juce::Rectangle<float> (card.getX(), card.getBottom() - 116.0f, card.getWidth() - 200.0f, 16.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1);
    g.drawFittedText ("Videos go to " + proc.getOutputFolder().getFullPathName(),
                      juce::Rectangle<float> (card.getX(), card.getBottom() - 96.0f, card.getWidth() - 200.0f, 16.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1);
    g.drawFittedText ("YouTube token: " + bb::credentials::describeStorage(),
                      juce::Rectangle<float> (card.getX(), card.getBottom() - 76.0f, card.getWidth() - 200.0f, 16.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1);

    const auto status = proc.getStatusText();

    if (status.isNotEmpty())
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::fonts::get (11.0f, theme::fonts::Weight::medium));
        g.drawFittedText (status,
                          juce::Rectangle<float> (card.getX(), card.getBottom() - 152.0f, card.getWidth() - 200.0f, 18.0f).toNearestInt(),
                          juce::Justification::centredLeft, 2);
    }
}

//==============================================================================
void BeatBridgeEditor::drawPopover (juce::Graphics& g)
{
    const float t = popoverAnim.value();

    if (t <= 0.01f)
        return;

    const auto card = cardBounds();
    const auto popW = 384.0f, popH = 252.0f;
    const auto base = juce::Rectangle<float> (card.getX(), card.getBottom() - popH - 12.0f, popW, popH);
    const float scale = 0.96f + 0.04f * theme::motion::easeOut (t);
    const auto pop = base.withCentre (base.getCentre())
                         .transformedBy (juce::AffineTransform::scale (scale, scale, base.getCentreX(), base.getCentreY()));

    juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (t);

    g.setColour (juce::Colours::black.withAlpha (0.45f * t));
    g.fillRoundedRectangle (pop.translated (0.0f, 8.0f).expanded (4.0f), theme::radiusPopover + 6.0f);

    g.setColour (theme::popoverBg);
    g.fillRoundedRectangle (pop, theme::radiusPopover);
    g.setColour (theme::border);
    g.drawRoundedRectangle (pop.reduced (0.5f), theme::radiusPopover, 1.0f);

    struct Row { icons::Icon icon; const char* title; const char* subtitle; };

    const Row rows[3] =
    {
        { icons::Icon::waveform, "Audio capture", "Master bus (always on)" },
        { icons::Icon::visuals, "Waveform overlay", "Adds the wave to the video" },
        { icons::Icon::countdown, "Countdown", "3 seconds before recording" }
    };

    float y = pop.getY() + 18.0f;

    for (int i = 0; i < 3; ++i)
    {
        icons::draw (g, rows[i].icon, { pop.getX() + 22.0f, y + 6.0f, 18.0f, 18.0f }, theme::textSecondary, 1.6f);

        g.setColour (theme::textPrimary);
        g.setFont (theme::fonts::get (14.0f, theme::fonts::Weight::medium));
        g.drawText (rows[i].title, juce::Rectangle<float> (pop.getX() + 52.0f, y + 2.0f, 220.0f, 18.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        g.setColour (theme::textSecondary);
        g.setFont (theme::fonts::get (11.5f, theme::fonts::Weight::regular));
        g.drawText (rows[i].subtitle, juce::Rectangle<float> (pop.getX() + 52.0f, y + 20.0f, 220.0f, 14.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        y += 52.0f;
    }

    g.setColour (theme::divider);
    g.fillRect (pop.getX() + 18.0f, pop.getBottom() - 76.0f, pop.getWidth() - 36.0f, 1.0f);
}

void BeatBridgeEditor::drawRecordBar (juce::Graphics& g)
{
    const float t = recordAnim.value();

    if (t <= 0.01f)
        return;

    const auto card = cardBounds();
    const auto barW = 322.0f, barH = 62.0f;
    auto bar = juce::Rectangle<float> (card.getCentreX() - barW * 0.5f, card.getBottom() - barH - 14.0f, barW, barH);
    bar = bar.translated (0.0f, (1.0f - theme::motion::easeOut (t)) * 16.0f);

    juce::Graphics::ScopedSaveState save (g);
    g.setOpacity (t);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (bar.translated (0.0f, 8.0f).expanded (4.0f), barH * 0.5f + 4.0f);

    g.setColour (theme::cardBgRaised);
    g.fillRoundedRectangle (bar, barH * 0.5f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (bar.reduced (0.5f), barH * 0.5f, 1.0f);

    const float pulseAmt = 0.55f + 0.45f * std::sin (pulse * 6.0f);
    const auto dot = juce::Rectangle<float> (bar.getX() + 24.0f, bar.getCentreY() - 5.0f, 10.0f, 10.0f);
    g.setColour (theme::accentRed.withAlpha (0.25f * pulseAmt));
    g.fillEllipse (dot.expanded (5.0f));
    g.setColour (theme::accentRed.withAlpha (pulseAmt));
    g.fillEllipse (dot);

    g.setColour (theme::textPrimary);
    g.setFont (theme::fonts::get (20.0f, theme::fonts::Weight::semiBold));
    g.drawText (timerText(), juce::Rectangle<float> (bar.getX() + 44.0f, bar.getY(), 86.0f, barH).toNearestInt(),
                juce::Justification::centredLeft, false);

    icons::draw (g, icons::Icon::microphone,
                 { bar.getX() + 140.0f, bar.getCentreY() - 9.0f, 18.0f, 18.0f }, theme::textSecondary, 1.6f);
}

} // namespace bb
