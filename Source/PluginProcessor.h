/*
    BeatBridge — PluginProcessor.h
    Master-bus pass-through + capture + analysis + render + YouTube upload.

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <memory>

#include "capture/WavCapture.h"
#include "dsp/Analysis.h"
#include "meta/MetadataGenerator.h"
#include "youtube/YouTubeClient.h"

namespace bb
{

class BeatBridgeProcessor : public juce::AudioProcessor
{
public:
    enum class Stage
    {
        idle,        // nothing captured yet
        recording,   // capturing the master bus
        analysing,   // BPM / key read-out being prepared
        review,      // captured: title & tags editable
        rendering,   // ffmpeg writing the 1080x1920 video
        uploading,   // resumable upload running
        done,        // video posted (or rendered, when uploading was not asked for)
        failed
    };

    BeatBridgeProcessor();
    ~BeatBridgeProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BeatBridge"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    // Capture
    bool startRecording();
    void stopRecording();
    void cancelRecording();

    Stage getStage() const noexcept { return stage.load(); }
    void setStage (Stage s) { stage.store (s); }
    double getRecordedSeconds() const { return capture.getSeconds(); }
    float getMeterPeak() const { return capture.getMeterPeak(); }
    bb::AnalysisResult getAnalysis() const { return capture.getAnalysis(); }
    juce::File getCapturedFile() const { return capture.getFile(); }

    /** Reads the captured WAV back as 12 peak buckets for the UI. */
    std::vector<float> getCapturedWaveform (int buckets = 96) const;

    //==============================================================================
    // Metadata (message thread writes, pipeline thread reads)
    void setTitle (const juce::String& t);
    juce::String getTitle() const;
    void setTags (const juce::String& t);
    juce::String getTags() const;
    void setGenre (const juce::String& g);
    juce::String getGenre() const;
    void setMood (const juce::String& m);
    juce::String getMood() const;
    void setArtist (const juce::String& a);
    juce::String getArtist() const;
    void setBpmOverride (int bpm);
    int getBpmOverride() const;

    /** Title/description/tags that would be sent, with BPM & key filled in. */
    BeatMetadata buildMetadata() const;

    //==============================================================================
    // Rendering & upload
    void renderVideo (bool thenUpload);
    void cancelJob();

    double getJobProgress() const { return jobProgress.load(); }
    juce::String getStatusText() const;
    void setStatusText (const juce::String& text);
    juce::String getLastVideoId() const;
    juce::File getLastVideoFile() const;

    //==============================================================================
    // Settings / YouTube
    YouTubeClient& youtube() { return youTube; }
    juce::PropertiesFile& getSettings() const;

    void saveSettings();
    juce::File getOutputFolder() const;
    void setOutputFolder (const juce::File& f);
    juce::File getCoverImage() const;
    void setCoverImage (const juce::File& f);
    juce::File getFfmpegPath() const;
    void setFfmpegPath (const juce::File& f);
    int getDraftsCount() const;

    juce::File getCapturesFolder() const;

    void signInToYouTube();
    void signOutOfYouTube();

    //==============================================================================
    static const char* stageName (Stage s);

private:
    void loadSettings();
    void runPipeline (bool upload);

    friend class PipelineThread;
    friend class AuthThread;

    WavCapture capture;
    YouTubeClient youTube;

    std::atomic<Stage> stage { Stage::idle };
    std::atomic<double> jobProgress { 0.0 };
    std::atomic<bool> jobCancel { false };

    mutable juce::CriticalSection metaLock;
    juce::String title, tags, genre { "Trap" }, mood { "Dark" }, artist;
    std::atomic<int> bpmOverride { 0 };

    mutable juce::CriticalSection statusLock;
    juce::String statusText;

    mutable juce::CriticalSection resultLock;
    juce::String lastVideoId;
    juce::File lastVideoFile;

    mutable std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::Thread> pipeline;
    std::unique_ptr<juce::Thread> authThread;

    double lastSampleRate = 48000.0;
    int lastBlockSize = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatBridgeProcessor)
};

} // namespace bb
