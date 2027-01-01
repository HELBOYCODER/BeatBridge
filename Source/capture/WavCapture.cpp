/*
    BeatBridge — capture/WavCapture.cpp
    MIT license — see LICENSE.
*/

#include "capture/WavCapture.h"

namespace bb
{

WavCapture::WavCapture()
    : juce::Thread ("BeatBridge capture")
{
    fifoBuffer.assign ((size_t) (fifoCapacity * 2), 0.0f);
    drainBuffer.assign ((size_t) (fifoCapacity * 2), 0.0f);
}

WavCapture::~WavCapture()
{
    cancel();
    stopThread (2000);
}

void WavCapture::prepare (double newSampleRate, int /*maxBlockSize*/, int newNumChannels)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    numChannels = juce::jlimit (1, 2, newNumChannels);
    analyzer.prepare (sampleRate);
}

bool WavCapture::start (const juce::File& destination, int bitsPerSample)
{
    if (active.load())
        return false;

    bits = bitsPerSample == 16 ? 16 : 24;

    destination.getParentDirectory().createDirectory();
    destination.deleteFile();

    stream = std::make_unique<juce::FileOutputStream> (destination);

    if (! stream->openedOk())
    {
        stream.reset();
        return false;
    }

    std::unique_ptr<juce::OutputStream> out (stream.release());

    writer = wavFormat.createWriterFor (out,
                                       juce::AudioFormatWriterOptions{}
                                           .withSampleRate (sampleRate)
                                           .withNumChannels (numChannels)
                                           .withBitsPerSample (bits));

    if (writer == nullptr)
    {
        stream.reset();
        return false;
    }

    file = destination;
    fifo.reset();
    totalSamples.store (0);
    meterPeak.store (0.0f);

    {
        const juce::ScopedLock sl (analysisLock);
        analysis = AnalysisResult();
        analysisReady = false;
    }

    analyzer.prepare (sampleRate);

    stopping.store (false);
    capturing.store (true);
    active.store (true);

    startThread (juce::Thread::Priority::normal);
    return true;
}

void WavCapture::pushAudio (const float* const* channels, int numInputChannels, int numSamples) noexcept
{
    if (! active.load (std::memory_order_relaxed) || numSamples <= 0 || numInputChannels <= 0)
        return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo.prepareToWrite (numSamples, start1, size1, start2, size2);

    const int channelsToCopy = juce::jmin (numChannels, numInputChannels);
    float peak = meterPeak.load (std::memory_order_relaxed);

    auto copyInto = [&] (int fifoStart, int count, int sampleOffset)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* src = channels[juce::jmin (ch, channelsToCopy - 1)];
            float* dst = fifoBuffer.data() + (size_t) (fifoStart * numChannels + ch);

            for (int i = 0; i < count; ++i)
            {
                const float v = src != nullptr ? src[sampleOffset + i] : 0.0f;
                dst[(size_t) (i * numChannels)] = v;
                peak = juce::jmax (peak, std::abs (v));
            }
        }
    };

    if (size1 > 0)
        copyInto (start1, size1, 0);
    if (size2 > 0)
        copyInto (start2, size2, size1);

    fifo.finishedWrite (size1 + size2);
    meterPeak.store (peak, std::memory_order_relaxed);
}

void WavCapture::run()
{
    while (! threadShouldExit())
    {
        drain (false);

        if (stopping.load() && fifo.getNumReady() == 0)
            break;

        wait (20);
    }

    drain (true);

    if (writer != nullptr)
        writer->flush();

    writer.reset();
    stream.reset();

    capturing.store (false);

    {
        const juce::ScopedLock sl (analysisLock);
        analysis = analyzer.analyse();
        analysisReady = true;
    }

    active.store (false);
}

void WavCapture::drain (bool finalDrain)
{
    int remaining = fifo.getNumReady();

    while (remaining > 0 || finalDrain)
    {
        const int toRead = juce::jmin (remaining, fifoCapacity);

        if (toRead <= 0)
            break;

        // Let the analyser see the audio (cheap enough for this thread).
        std::vector<float> left ((size_t) toRead), right ((size_t) toRead);

        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToRead (toRead, start1, size1, start2, size2);

        auto readInto = [&] (int fifoStart, int count, int offset)
        {
            for (int i = 0; i < count; ++i)
            {
                const float* frame = fifoBuffer.data() + (size_t) ((fifoStart + i) * numChannels);
                left[(size_t) (offset + i)] = frame[0];
                right[(size_t) (offset + i)] = numChannels > 1 ? frame[1] : frame[0];
            }
        };

        if (size1 > 0)
        {
            readInto (start1, size1, 0);
            fifo.finishedRead (size1);
        }

        if (size2 > 0)
        {
            readInto (start2, size2, size1);
            fifo.finishedRead (size2);
        }

        const int got = size1 + size2;

        if (got <= 0)
            break;

        if (writer != nullptr)
        {
            const float* const channelsToWrite[] = { left.data(), right.data() };
            writer->writeFromFloatArrays (channelsToWrite, numChannels, got);
        }

        analyzer.process (left.data(), right.data(), got);
        totalSamples.fetch_add ((juce::int64) got, std::memory_order_relaxed);

        remaining = fifo.getNumReady();
        finalDrain = false;
    }
}

juce::File WavCapture::stopAndFinish()
{
    if (! active.load())
        return file;

    stopping.store (true);
    notify();
    stopThread (5000);

    // The thread already closed the file and ran the analysis.
    return file;
}

void WavCapture::cancel()
{
    if (! active.load())
        return;

    stopping.store (true);
    capturing.store (false);
    notify();
    stopThread (3000);
    active.store (false);
}

double WavCapture::getSeconds() const noexcept
{
    return sampleRate > 0.0 ? (double) totalSamples.load (std::memory_order_relaxed) / sampleRate : 0.0;
}

AnalysisResult WavCapture::getAnalysis() const
{
    const juce::ScopedLock sl (analysisLock);
    return analysisReady ? analysis : AnalysisResult();
}

juce::File WavCapture::getFile() const
{
    return file;
}

} // namespace bb
