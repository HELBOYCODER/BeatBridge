/*
    BeatBridge — capture/WavCapture.h
    Lock-free master-bus capture: the audio thread only writes to a ring buffer,
    a background thread drains it into a 24-bit WAV and feeds the analyser.

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <memory>
#include <vector>

#include "dsp/Analysis.h"

namespace bb
{

class WavCapture : private juce::Thread
{
public:
    WavCapture();
    ~WavCapture() override;

    void prepare (double sampleRate, int maxBlockSize, int numChannels);

    /** Opens destination and starts draining audio into it. Message thread. */
    bool start (const juce::File& destination, int bitsPerSample = 24);

    /** Stops, flushes everything still in the ring, closes the file and runs the
        analysis. Blocks for a few milliseconds. Returns the captured file. */
    juce::File stopAndFinish();

    /** Stops and deletes nothing — the partial file stays for inspection. */
    void cancel();

    /** Audio thread: copy the master bus, never modify it. */
    void pushAudio (const float* const* channels, int numChannels, int numSamples) noexcept;

    bool isActive() const noexcept { return active.load (std::memory_order_relaxed); }
    bool isCapturing() const noexcept { return capturing.load (std::memory_order_relaxed); }

    double getSeconds() const noexcept;
    juce::int64 getTotalSamples() const noexcept { return totalSamples.load (std::memory_order_relaxed); }
    float getMeterPeak() const noexcept { return meterPeak.load (std::memory_order_relaxed); }

    AnalysisResult getAnalysis() const;
    juce::File getFile() const;

private:
    void run() override;
    void drain (bool finalDrain);

    static constexpr int fifoCapacity = 1 << 16;

    juce::AbstractFifo fifo { fifoCapacity };
    std::vector<float> fifoBuffer;   // interleaved, 2 * fifoCapacity
    std::vector<float> drainBuffer;  // interleaved scratch for the writer thread
    std::vector<float> channelPointers;

    std::atomic<bool> active { false };
    std::atomic<bool> capturing { false };
    std::atomic<bool> stopping { false };
    std::atomic<juce::int64> totalSamples { 0 };
    std::atomic<float> meterPeak { 0.0f };

    double sampleRate = 48000.0;
    int numChannels = 2;
    int bits = 24;

    std::unique_ptr<juce::FileOutputStream> stream;
    std::unique_ptr<juce::AudioFormatWriter> writer;
    juce::WavAudioFormat wavFormat;

    Analyzer analyzer;
    mutable juce::CriticalSection analysisLock;
    AnalysisResult analysis;
    bool analysisReady = false;

    juce::File file;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavCapture)
};

} // namespace bb
