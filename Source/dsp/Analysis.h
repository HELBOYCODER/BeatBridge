/*
    BeatBridge — Analysis.h
    Pure C++ (no JUCE) music analysis used for the Type Beat metadata:
      * radix-2 FFT
      * streaming onset envelope (spectral flux)
      * BPM estimation from the onset envelope (autocorrelation + tempo prior)
      * chromagram + Krumhansl-Schmuckler key estimation
      * waveform peak summary for the UI

    Kept dependency-free on purpose so tests/ can build and run it anywhere
    (see tests/TestMain.cpp and the `dsp-tests` target).

    MIT license — see LICENSE.
*/

#pragma once

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace bb
{
//==============================================================================
/** In-place iterative radix-2 FFT. size() must be a power of two. */
class Fft
{
public:
    explicit Fft (int order = 11); // 2^11 = 2048

    int size() const noexcept { return n; }

    /** Fills re/im with the transform of input (input is not modified). */
    void forward (const float* input, float* re, float* im) const;

private:
    int n = 2048;
    int order = 11;
    std::vector<float> cosTable, sinTable;
    std::vector<int> bitReverse;
};

//==============================================================================
/** A cheap, streaming "how loud / where are the transients" front end. */
class OnsetEnvelope
{
public:
    OnsetEnvelope() = default;

    /** frameSize and hopSize must be powers of two; frameSize >= 512. */
    void prepare (double sampleRate, int frameSize = 2048, int hopSize = 512);

    /** Feed mono samples. Cheap: one FFT per hop. */
    void process (const float* mono, int numSamples);

    void reset();

    double getSampleRate() const noexcept { return sr; }
    double getFrameRate() const noexcept { return sr / (double) hop; }
    int getHopSize() const noexcept { return hop; }

    const std::vector<float>& getEnvelope() const noexcept { return envelope; }
    const std::vector<float>& getPeaks() const noexcept { return peaks; } // per-hop max |x| for the UI

private:
    double sr = 48000.0;
    int frame = 2048, hop = 512;
    Fft fft { 11 };

    std::vector<float> window;    // Hann
    std::vector<float> frameBuf;  // ring / sliding buffer of hop-sized chunks
    std::vector<float> monoBuf;   // hop-sized copy for FFT
    std::vector<float> frameWork; // windowed frame handed to the FFT
    std::vector<float> prevMag;
    float* re = nullptr;
    float* im = nullptr;
    std::vector<float> reStore, imStore;
    int fill = 0;

    std::vector<float> envelope, peaks;
    float hopPeak = 0.0f;
};

//==============================================================================
struct AnalysisResult
{
    double bpm = 0.0;            // 0 when nothing convincing was found
    double bpmConfidence = 0.0;  // 0..1
    int keyIndex = 0;            // 0 = C, 1 = C#, ... 11 = B
    bool isMinor = false;
    double keyConfidence = 0.0;  // 0..1
    double durationSeconds = 0.0;
    float peak = 0.0f;
    float rms = 0.0f;
    bool hasBeat = false;
    bool hasKey = false;

    /** e.g. "128 BPM", "" when unknown. */
    std::string bpmText() const;
    /** e.g. "F# Min", "" when unknown. */
    std::string keyText() const;
    /** Camelot wheel code for DJs, e.g. "11A"; "" when unknown. */
    std::string camelotText() const;
};

/** Whole-capture analyser. Streaming, so a 10 minute beat never has to sit in RAM twice. */
class Analyzer
{
public:
    void prepare (double sampleRate);
    void process (const float* left, const float* right, int numSamples);
    void processMono (const float* mono, int numSamples);

    /** Runs the (cheap) estimate over everything fed so far. */
    AnalysisResult analyse() const;

    const OnsetEnvelope& getFrontEnd() const noexcept { return frontEnd; }

    /** 12-bin chroma energy (C..B) accumulated so far — exposed for tests/tools. */
    std::vector<double> getChroma() const { return std::vector<double> (chroma, chroma + 12); }

    void reset();

private:
    double sr = 48000.0;
    OnsetEnvelope frontEnd;
    std::vector<float> monoScratch;
    double chroma[12] {};
    double totalSamples = 0.0;
    double sumSquares = 0.0;
    float peak = 0.0f;
    bool prepared = false;
};

//==============================================================================
/** Standalone helpers (exposed for the unit tests). */
double estimateBpmFromEnvelope (const std::vector<float>& envelope,
                                double envelopeRateHz,
                                double* confidenceOut = nullptr,
                                double minBpm = 60.0,
                                double maxBpm = 200.0);

std::string midiNoteName (int pitchClass);
std::string camelotName (int pitchClass, bool minorKey);

} // namespace bb
