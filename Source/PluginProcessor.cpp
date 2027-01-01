/*
    BeatBridge - PluginProcessor.cpp
    MIT license - see LICENSE.
*/

#include "PluginProcessor.h"

#include <juce_events/juce_events.h>

#include "PluginEditor.h"
#include "ui/Theme.h"
#include "platform/Credentials.h"
#include "render/CoverArt.h"
#include "render/Ffmpeg.h"

namespace bb
{
namespace
{
juce::File appDataFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("BeatBridge");
    dir.createDirectory();
    return dir;
}

constexpr int captureSampleFormat = 24;
} // namespace

//==============================================================================
class PipelineThread : public juce::Thread
{
public:
    PipelineThread (BeatBridgeProcessor& o, bool shouldUpload)
        : juce::Thread ("BeatBridge render"), owner (o), upload (shouldUpload) {}

    void run() override { owner.runPipeline (upload); }

private:
    BeatBridgeProcessor& owner;
    bool upload;
};

class AuthThread : public juce::Thread
{
public:
    explicit AuthThread (BeatBridgeProcessor& o)
        : juce::Thread ("BeatBridge YouTube sign-in"), owner (o) {}

    void run() override
    {
        owner.setStatusText ("Waiting for the browser...");
        const auto error = owner.youtube().signIn();

        if (error.isNotEmpty())
            owner.setStatusText (error);
        else
            owner.setStatusText ("Connected to " + (owner.youtube().getChannelTitle().isNotEmpty()
                                                        ? owner.youtube().getChannelTitle()
                                                        : juce::String ("YouTube")));
    }

private:
    BeatBridgeProcessor& owner;
};

//==============================================================================
BeatBridgeProcessor::BeatBridgeProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    loadSettings();
}

BeatBridgeProcessor::~BeatBridgeProcessor()
{
    if (pipeline != nullptr)
    {
        pipeline->signalThreadShouldExit();
        pipeline->stopThread (4000);
        pipeline.reset();
    }

    capture.cancel();
}

//==============================================================================
void BeatBridgeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    lastSampleRate = sampleRate;
    lastBlockSize = samplesPerBlock;
    capture.prepare (sampleRate, samplesPerBlock, 2);
}

void BeatBridgeProcessor::releaseResources()
{
}

void BeatBridgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midi);

    // Pure pass-through: the master bus is never touched. The only work done here
    // is copying a few frames into a lock-free ring buffer for the capture thread.
    if (capture.isActive())
    {
        const int numChannels = buffer.getNumChannels();

        if (numChannels > 0)
        {
            const float* channels[2] { buffer.getReadPointer (0),
                                       numChannels > 1 ? buffer.getReadPointer (1) : buffer.getReadPointer (0) };
            capture.pushAudio (channels, numChannels, buffer.getNumSamples());
        }
    }
}

//==============================================================================
bool BeatBridgeProcessor::startRecording()
{
    if (capture.isActive())
        return false;

    const auto target = getCapturesFolder()
                            .getChildFile ("capture-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + ".wav");

    if (capture.start (target, captureSampleFormat))
    {
        setStage (Stage::recording);
        setStatusText ("Listening to the master bus...");
        return true;
    }

    setStage (Stage::failed);
    setStatusText ("Could not open a file for the capture. Check the app data folder permissions.");
    return false;
}

void BeatBridgeProcessor::stopRecording()
{
    if (! capture.isActive())
        return;

    setStage (Stage::analysing);
    setStatusText ("Reading tempo and key...");

    capture.stopAndFinish();

    const auto result = capture.getAnalysis();

    {
        const juce::ScopedLock sl (metaLock);

        if (title.isEmpty())
            title = {}; // keep the auto title; the metadata builder fills it in
    }

    setStage (Stage::review);
    setStatusText (result.hasBeat ? "Captured - check the title and tags, then post."
                                  : "Captured - tempo/key could not be read confidently, type them if you know them.");
}

void BeatBridgeProcessor::cancelRecording()
{
    capture.cancel();
    setStage (Stage::idle);
    setStatusText ({});
}

double BeatBridgeProcessor::getRecordedSeconds() const
{
    if (harnessActive.load())
        return harnessSeconds.load();

    return capture.getSeconds();
}

float BeatBridgeProcessor::getMeterPeak() const
{
    if (harnessActive.load())
        return harnessPeak.load();

    return capture.getMeterPeak();
}

AnalysisResult BeatBridgeProcessor::getAnalysis() const
{
    if (harnessActive.load())
    {
        const juce::ScopedLock sl (harnessLock);
        return harnessAnalysis;
    }

    return capture.getAnalysis();
}

std::vector<float> BeatBridgeProcessor::getCapturedWaveform (int buckets) const
{
    std::vector<float> peaks ((size_t) juce::jmax (1, buckets), 0.0f);

    const auto file = capture.getFile();

    if (! file.existsAsFile())
        return peaks;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->lengthInSamples <= 0)
        return peaks;

    const auto total = reader->lengthInSamples;
    const auto perBucket = juce::jmax ((juce::int64) 1, total / buckets);

    juce::AudioBuffer<float> chunk ((int) juce::jmin ((juce::int64) 16384, juce::jmax ((juce::int64) 1, perBucket)), 1);

    for (int b = 0; b < (int) peaks.size(); ++b)
    {
        const auto start = (juce::int64) b * perBucket;

        if (start >= total)
            break;

        const auto count = (int) juce::jmin (perBucket, total - start);

        if (count <= 0 || count > chunk.getNumSamples())
            continue;

        reader->read (&chunk, 0, count, start, true, false);
        peaks[(size_t) b] = chunk.getMagnitude (0, 0, count);
    }

    // Normalise so quiet beats still show a shape.
    const auto maxPeak = *std::max_element (peaks.begin(), peaks.end());

    if (maxPeak > 0.0001f)
        for (auto& p : peaks)
            p = juce::jlimit (0.0f, 1.0f, p / maxPeak);

    return peaks;
}

//==============================================================================
void BeatBridgeProcessor::setTitle (const juce::String& t)
{
    const juce::ScopedLock sl (metaLock);
    title = t;
}

juce::String BeatBridgeProcessor::getTitle() const
{
    const juce::ScopedLock sl (metaLock);
    return title;
}

void BeatBridgeProcessor::setTags (const juce::String& t)
{
    const juce::ScopedLock sl (metaLock);
    tags = t;
}

juce::String BeatBridgeProcessor::getTags() const
{
    const juce::ScopedLock sl (metaLock);
    return tags;
}

void BeatBridgeProcessor::setGenre (const juce::String& g)
{
    const juce::ScopedLock sl (metaLock);
    genre = g;
}

juce::String BeatBridgeProcessor::getGenre() const
{
    const juce::ScopedLock sl (metaLock);
    return genre;
}

void BeatBridgeProcessor::setMood (const juce::String& m)
{
    const juce::ScopedLock sl (metaLock);
    mood = m;
}

juce::String BeatBridgeProcessor::getMood() const
{
    const juce::ScopedLock sl (metaLock);
    return mood;
}

void BeatBridgeProcessor::setArtist (const juce::String& a)
{
    const juce::ScopedLock sl (metaLock);
    artist = a;
}

juce::String BeatBridgeProcessor::getArtist() const
{
    const juce::ScopedLock sl (metaLock);
    return artist;
}

void BeatBridgeProcessor::setBpmOverride (int bpm)
{
    bpmOverride.store (juce::jlimit (0, 400, bpm));
}

int BeatBridgeProcessor::getBpmOverride() const
{
    return bpmOverride.load();
}

BeatMetadata BeatBridgeProcessor::buildMetadata() const
{
    MetadataInput in;
    in.userTitle = getTitle().toStdString();
    in.artistName = getArtist().toStdString();
    in.genre = getGenre().toStdString();
    in.mood = getMood().toStdString();
    in.extraTags = getTags().toStdString();
    in.analysis = capture.getAnalysis();

    const int bpm = getBpmOverride();

    if (bpm > 0)
    {
        in.analysis.bpm = (double) bpm;
        in.analysis.hasBeat = true;
        in.analysis.bpmConfidence = 1.0;
    }

    return generateTypeBeatMetadata (in);
}

//==============================================================================
void BeatBridgeProcessor::renderVideo (bool thenUpload)
{
    if (pipeline != nullptr && pipeline->isThreadRunning())
        return;

    if (! capture.getFile().existsAsFile())
    {
        setStage (Stage::failed);
        setStatusText ("Record the beat first - there is no audio to render.");
        return;
    }

    if (! Ffmpeg::findExecutable().existsAsFile() && ! getFfmpegPath().existsAsFile())
    {
        setStage (Stage::failed);
        setStatusText ("ffmpeg not found. Open Settings to see where to put it.");
        return;
    }

    jobCancel.store (false);
    jobProgress.store (0.0);
    setStage (Stage::rendering);

    pipeline = std::make_unique<PipelineThread> (*this, thenUpload);
    pipeline->startThread();
}

void BeatBridgeProcessor::cancelJob()
{
    jobCancel.store (true);
}

void BeatBridgeProcessor::runPipeline (bool upload)
{
    const auto capturedFile = capture.getFile();
    const auto analysis = capture.getAnalysis();
    const double seconds = getRecordedSeconds();

    const auto metadata = buildMetadata();

    auto outputFolder = getOutputFolder();
    outputFolder.createDirectory();

    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
    const auto videoFile = outputFolder.getChildFile ("BeatBridge-" + stamp + ".mp4");

    // 1) Cover art: the producer's own image, or one painted here (no watermark).
    juce::File cover = getCoverImage();

    if (! cover.existsAsFile())
    {
        cover = appDataFolder().getChildFile ("cover-" + stamp + ".png");
        CoverArt::render (cover, theme::utf8 (metadata.title), analysis.bpmText(), analysis.keyText());
    }

    if (jobCancel.load())
    {
        setStage (Stage::review);
        setStatusText ("Cancelled.");
        return;
    }

    // 2) ffmpeg.
    setStatusText ("Rendering the 1080x1920 video...");

    VideoRenderOptions opts;
    opts.ffmpegPath = getFfmpegPath().existsAsFile() ? getFfmpegPath().getFullPathName().toStdString()
                                                    : Ffmpeg::findExecutable().getFullPathName().toStdString();
    opts.coverPath = cover.getFullPathName().toStdString();
    opts.audioPath = capturedFile.getFullPathName().toStdString();
    opts.outputPath = videoFile.getFullPathName().toStdString();
    opts.durationSeconds = seconds;
    opts.titleText = metadata.title;

    juce::String error;

    const bool rendered = Ffmpeg::render (opts, [this] (double p)
    {
        jobProgress.store (juce::jlimit (0.0, 0.95, p * 0.95));
    }, error);

    if (! rendered)
    {
        setStage (Stage::failed);
        setStatusText ("Render failed: " + error);
        return;
    }

    {
        const juce::ScopedLock sl (resultLock);
        lastVideoFile = videoFile;
    }

    if (jobCancel.load())
    {
        setStage (Stage::review);
        setStatusText ("Cancelled after the render - the video file is kept.");
        return;
    }

    if (! upload)
    {
        jobProgress.store (1.0);
        setStage (Stage::done);
        setStatusText ("Video ready: " + videoFile.getFileName());
        return;
    }

    // 3) YouTube.
    setStage (Stage::uploading);
    setStatusText ("Uploading to YouTube...");

    juce::StringArray tagList;
    tagList.addTokens (metadata.tags, ",", "");
    tagList.trim();

    juce::String uploadError;
    const auto videoId = youTube.upload (videoFile,
                                         metadata.title,
                                         metadata.description,
                                         tagList,
                                         upload ? "public" : "unlisted",
                                         [this] (double p) { jobProgress.store (juce::jlimit (0.95, 1.0, 0.95 + p * 0.05)); },
                                         uploadError);

    if (videoId.isEmpty())
    {
        setStage (Stage::failed);
        setStatusText ("Upload failed: " + uploadError + " (the video file is saved next to your output folder).");
        return;
    }

    {
        const juce::ScopedLock sl (resultLock);
        lastVideoId = videoId;
    }

    jobProgress.store (1.0);
    setStage (Stage::done);
    setStatusText ("Posted to YouTube.");
}

juce::String BeatBridgeProcessor::getStatusText() const
{
    const juce::ScopedLock sl (statusLock);
    return statusText;
}

void BeatBridgeProcessor::setStatusText (const juce::String& text)
{
    {
        const juce::ScopedLock sl (statusLock);
        statusText = text;
    }
}

juce::String BeatBridgeProcessor::getLastVideoId() const
{
    const juce::ScopedLock sl (resultLock);
    return lastVideoId;
}

juce::File BeatBridgeProcessor::getLastVideoFile() const
{
    const juce::ScopedLock sl (resultLock);
    return lastVideoFile;
}

//==============================================================================
const char* BeatBridgeProcessor::stageName (Stage s)
{
    switch (s)
    {
        case Stage::idle:      return "Idle";
        case Stage::recording: return "Recording";
        case Stage::analysing: return "Analysing";
        case Stage::review:    return "Review";
        case Stage::rendering: return "Rendering";
        case Stage::uploading: return "Uploading";
        case Stage::done:      return "Done";
        case Stage::failed:    return "Failed";
    }

    return "Idle";
}

//==============================================================================
juce::File BeatBridgeProcessor::getCapturesFolder() const
{
    auto dir = appDataFolder().getChildFile ("captures");
    dir.createDirectory();
    return dir;
}

void BeatBridgeProcessor::loadSettings()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "BeatBridge";
    options.filenameSuffix = ".xml";
    options.folderName = "BeatBridge";
    options.osxLibrarySubFolder = "Application Support";

    settings = std::make_unique<juce::PropertiesFile> (appDataFolder().getChildFile ("settings.xml"), options);

    const juce::ScopedLock sl (metaLock);
    genre = settings->getValue ("genre", "Trap");
    mood = settings->getValue ("mood", "Dark");
    artist = settings->getValue ("artist", "");
    bpmOverride.store (settings->getIntValue ("bpmOverride", 0));

    youTube.setClientId (settings->getValue ("youtubeClientId", {}));
}

void BeatBridgeProcessor::saveSettings()
{
    if (settings == nullptr)
        return;

    {
        const juce::ScopedLock sl (metaLock);
        settings->setValue ("genre", genre);
        settings->setValue ("mood", mood);
        settings->setValue ("artist", artist);
        settings->setValue ("bpmOverride", bpmOverride.load());
    }

    settings->setValue ("youtubeClientId", youTube.getClientId());
    settings->saveIfNeeded();
}

juce::PropertiesFile& BeatBridgeProcessor::getSettings() const
{
    if (settings == nullptr)
        const_cast<BeatBridgeProcessor*> (this)->loadSettings();

    return *settings;
}

juce::File BeatBridgeProcessor::getOutputFolder() const
{
    const auto custom = getSettings().getValue ("outputFolder");

    if (custom.isNotEmpty())
        return juce::File (custom);

    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("BeatBridge");
}

void BeatBridgeProcessor::setOutputFolder (const juce::File& f)
{
    getSettings().setValue ("outputFolder", f.getFullPathName());
    getSettings().saveIfNeeded();
}

juce::File BeatBridgeProcessor::getCoverImage() const
{
    const auto custom = getSettings().getValue ("coverImage");

    if (custom.isNotEmpty() && juce::File (custom).existsAsFile())
        return juce::File (custom);

    return {};
}

void BeatBridgeProcessor::setCoverImage (const juce::File& f)
{
    getSettings().setValue ("coverImage", f.existsAsFile() ? f.getFullPathName() : juce::String());
    getSettings().saveIfNeeded();
}

juce::File BeatBridgeProcessor::getFfmpegPath() const
{
    const auto custom = getSettings().getValue ("ffmpegPath");

    if (custom.isNotEmpty() && juce::File (custom).existsAsFile())
        return juce::File (custom);

    return {};
}

void BeatBridgeProcessor::setFfmpegPath (const juce::File& f)
{
    getSettings().setValue ("ffmpegPath", f.existsAsFile() ? f.getFullPathName() : juce::String());
    getSettings().saveIfNeeded();
}

int BeatBridgeProcessor::getDraftsCount() const
{
    auto folder = getCapturesFolder();
    return folder.getNumberOfChildFiles (juce::File::findFiles, "*.wav");
}

void BeatBridgeProcessor::signInToYouTube()
{
    if (authThread != nullptr && authThread->isThreadRunning())
        return;

    if (authThread != nullptr)
        authThread->stopThread (1000);

    authThread = std::make_unique<AuthThread> (*this);
    authThread->startThread();
}

void BeatBridgeProcessor::harnessSetPreview (const AnalysisResult& analysis, double seconds, float peak)
{
    {
        const juce::ScopedLock sl (harnessLock);
        harnessAnalysis = analysis;
    }

    harnessSeconds.store (seconds);
    harnessPeak.store (peak);
    harnessActive.store (true);
}

void BeatBridgeProcessor::harnessClearPreview()
{
    harnessActive.store (false);
    harnessSeconds.store (0.0);
    harnessPeak.store (0.0f);
}

void BeatBridgeProcessor::signOutOfYouTube()
{
    youTube.signOut();
    setStatusText ("Signed out of YouTube.");
}

//==============================================================================
juce::AudioProcessorEditor* BeatBridgeProcessor::createEditor()
{
    return new BeatBridgeEditor (*this);
}

//==============================================================================
void BeatBridgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::DynamicObject::Ptr obj (new juce::DynamicObject());
    obj->setProperty ("title", getTitle());
    obj->setProperty ("tags", getTags());
    obj->setProperty ("genre", getGenre());
    obj->setProperty ("mood", getMood());
    obj->setProperty ("artist", getArtist());
    obj->setProperty ("bpmOverride", bpmOverride.load());
    obj->setProperty ("youtubeClientId", youTube.getClientId());

    const auto json = juce::JSON::toString (juce::var (obj.get()));
    destData.replaceAll (json.toRawUTF8(), json.getNumBytesAsUTF8());
}

void BeatBridgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto json = juce::String::fromUTF8 (static_cast<const char*> (data), sizeInBytes);
    const auto parsed = juce::JSON::parse (json);

    if (auto* obj = parsed.getDynamicObject())
    {
        setTitle (obj->getProperty ("title").toString());
        setTags (obj->getProperty ("tags").toString());
        setGenre (obj->getProperty ("genre").toString());
        setMood (obj->getProperty ("mood").toString());
        setArtist (obj->getProperty ("artist").toString());
        setBpmOverride ((int) obj->getProperty ("bpmOverride"));
        youTube.setClientId (obj->getProperty ("youtubeClientId").toString());
    }
}

} // namespace bb

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new bb::BeatBridgeProcessor();
}
