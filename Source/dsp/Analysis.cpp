/*
    BeatBridge — Analysis.cpp
    MIT license — see LICENSE.
*/

#include "dsp/Analysis.h"

#include <algorithm>
#include <cstring>

namespace bb
{
namespace { constexpr double kPi = 3.14159265358979323846; }


//==============================================================================
Fft::Fft (int orderIn)
    : order (orderIn)
{
    n = 1 << order;
    cosTable.resize ((size_t) n / 2);
    sinTable.resize ((size_t) n / 2);
    bitReverse.resize ((size_t) n);

    for (int i = 0; i < n / 2; ++i)
    {
        const double a = 2.0 * kPi * (double) i / (double) n;
        cosTable[(size_t) i] = (float) std::cos (a);
        sinTable[(size_t) i] = (float) std::sin (a);
    }

    int bits = 0;
    while ((1 << bits) < n)
        ++bits;

    for (int i = 0; i < n; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if ((i & (1 << b)) != 0)
                r |= 1 << (bits - 1 - b);

        bitReverse[(size_t) i] = r;
    }
}

void Fft::forward (const float* input, float* re, float* im) const
{
    for (int i = 0; i < n; ++i)
    {
        re[i] = input[bitReverse[(size_t) i]];
        im[i] = 0.0f;
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const int half = len >> 1;
        const int step = n / len;

        for (int i = 0; i < n; i += len)
        {
            for (int j = 0; j < half; ++j)
            {
                const float wr = cosTable[(size_t) (j * step)];
                const float wi = -sinTable[(size_t) (j * step)];

                const float ur = re[i + j];
                const float ui = im[i + j];
                const float vr = re[i + j + half] * wr - im[i + j + half] * wi;
                const float vi = re[i + j + half] * wi + im[i + j + half] * wr;

                re[i + j] = ur + vr;
                im[i + j] = ui + vi;
                re[i + j + half] = ur - vr;
                im[i + j + half] = ui - vi;
            }
        }
    }
}

//==============================================================================
void OnsetEnvelope::prepare (double sampleRate, int frameSize, int hopSize)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    frame = std::max (512, frameSize);
    hop = std::max (128, hopSize);

    int bits = 0;
    while ((1 << bits) < frame)
        ++bits;

    if ((1 << bits) != frame)
        frame = 1 << bits;

    fft = Fft (bits);

    window.resize ((size_t) frame);
    for (int i = 0; i < frame; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) (frame - 1)));

    reStore.assign ((size_t) frame, 0.0f);
    imStore.assign ((size_t) frame, 0.0f);
    re = reStore.data();
    im = imStore.data();

    frameBuf.assign ((size_t) frame, 0.0f);
    monoBuf.assign ((size_t) hop, 0.0f);
    frameWork.assign ((size_t) frame, 0.0f);
    prevMag.assign ((size_t) frame / 2, 0.0f);

    reset();
}

void OnsetEnvelope::reset()
{
    envelope.clear();
    peaks.clear();
    fill = 0;
    hopPeak = 0.0f;
    std::fill (frameBuf.begin(), frameBuf.end(), 0.0f);
    std::fill (prevMag.begin(), prevMag.end(), 0.0f);
}

void OnsetEnvelope::process (const float* mono, int numSamples)
{
    if (mono == nullptr || numSamples <= 0 || hop <= 0 || frame <= 0)
        return;

    int pos = 0;

    while (pos < numSamples)
    {
        const int take = std::min (hop - fill, numSamples - pos);

        for (int i = 0; i < take; ++i)
        {
            const float x = mono[pos + i];
            monoBuf[(size_t) (fill + i)] = x;
            hopPeak = std::max (hopPeak, std::abs (x));
        }

        fill += take;
        pos += take;

        if (fill < hop)
            continue;

        // Slide the analysis frame by one hop and append the new hop.
        std::memmove (frameBuf.data(), frameBuf.data() + hop,
                      sizeof (float) * (size_t) (frame - hop));
        std::memcpy (frameBuf.data() + (frame - hop), monoBuf.data(),
                     sizeof (float) * (size_t) hop);

        fill = 0;
        peaks.push_back (hopPeak);
        hopPeak = 0.0f;

        // Spectral flux on the windowed frame.
        for (int i = 0; i < frame; ++i)
            frameWork[(size_t) i] = frameBuf[(size_t) i] * window[(size_t) i];

        fft.forward (frameWork.data(), re, im);

        const int bins = frame / 2;
        float flux = 0.0f;

        for (int k = 1; k < bins; ++k)
        {
            const float mag = std::log1p (std::sqrt (re[k] * re[k] + im[k] * im[k]));
            const float diff = mag - prevMag[(size_t) k];

            if (diff > 0.0f)
                flux += diff;

            prevMag[(size_t) k] = mag;
        }

        envelope.push_back (flux);
    }
}

//==============================================================================
double estimateBpmFromEnvelope (const std::vector<float>& envelope,
                                double envelopeRateHz,
                                double* confidenceOut,
                                double minBpm,
                                double maxBpm)
{
    if (confidenceOut != nullptr)
        *confidenceOut = 0.0;

    const int numFrames = (int) envelope.size();

    if (numFrames < 16 || envelopeRateHz <= 0.0)
        return 0.0;

    const int lagMin = std::max (2, (int) std::floor (60.0 * envelopeRateHz / maxBpm));
    const int lagMax = std::min (numFrames - 2, (int) std::ceil (60.0 * envelopeRateHz / minBpm));

    if (lagMax <= lagMin + 1)
        return 0.0;

    // De-mean and normalise the envelope.
    std::vector<float> env ((size_t) numFrames);
    double mean = 0.0;
    for (float v : envelope)
        mean += (double) v;
    mean /= (double) numFrames;

    double energy = 0.0;
    for (int i = 0; i < numFrames; ++i)
    {
        env[(size_t) i] = (float) ((double) envelope[(size_t) i] - mean);
        energy += (double) env[(size_t) i] * (double) env[(size_t) i];
    }

    if (energy < 1.0e-9)
        return 0.0;

    // Autocorrelation of the onset envelope over the plausible lag range,
    // normalised by the envelope energy so the values sit in [-1, 1].
    std::vector<double> acf ((size_t) (lagMax + 2), 0.0);
    const double energy0 = energy;

    for (int lag = lagMin; lag <= lagMax; ++lag)
    {
        double acc = 0.0;
        const int count = numFrames - lag;

        for (int i = 0; i < count; ++i)
            acc += (double) env[(size_t) i] * (double) env[(size_t) (i + lag)];

        acf[(size_t) lag] = count > 0 ? acc / energy0 : 0.0;
    }

    // Pick the strongest autocorrelation peak. No tempo prior here: a prior on
    // the tempo would quietly halve fast trap beats, so the octave question is
    // settled below by looking at the half lag directly.
    int bestLag = lagMin;
    double bestAcf = -1.0e30;

    for (int lag = lagMin; lag <= lagMax; ++lag)
    {
        if (acf[(size_t) lag] > bestAcf)
        {
            bestAcf = acf[(size_t) lag];
            bestLag = lag;
        }
    }

    if (bestAcf <= 0.0)
        return 0.0;

    // Tempo octave resolution: if half the lag is nearly as periodic, the beat
    // was most likely counted half-time — take the faster reading. Producers
    // count trap and drill at the faster tempo, and the UI lets them correct it.
    for (int pass = 0; pass < 2; ++pass)
    {
        const int half = (int) std::lround ((double) bestLag * 0.5);
        int candidate = -1;
        double candidateAcf = -1.0e30;

        for (int lag = half - 2; lag <= half + 2; ++lag)
        {
            if (lag < lagMin || lag > lagMax)
                continue;

            if (acf[(size_t) lag] > candidateAcf)
            {
                candidateAcf = acf[(size_t) lag];
                candidate = lag;
            }
        }

        if (candidate > 0 && candidateAcf > 0.85 * acf[(size_t) bestLag])
        {
            bestLag = candidate;
            bestAcf = candidateAcf;
        }
        else
        {
            break;
        }
    }

    // Sub-lag refinement with a parabola through the three ACF points.
    double refinedLag = (double) bestLag;

    if (bestLag > lagMin && bestLag < lagMax)
    {
        const double y0 = acf[(size_t) (bestLag - 1)];
        const double y1 = acf[(size_t) bestLag];
        const double y2 = acf[(size_t) (bestLag + 1)];
        const double denom = (y0 - 2.0 * y1 + y2);

        if (std::abs (denom) > 1.0e-12)
        {
            const double delta = 0.5 * (y0 - y2) / denom;

            if (delta > -1.0 && delta < 1.0)
                refinedLag = (double) bestLag + delta;
        }
    }

    if (confidenceOut != nullptr)
    {
        const double bestR = acf[(size_t) bestLag];
        *confidenceOut = std::min (1.0, std::max (0.0, (bestR - 0.12) / 0.5));
    }

    if (acf[(size_t) bestLag] < 0.12)
        return 0.0;

    return 60.0 * envelopeRateHz / refinedLag;
}

//==============================================================================
void Analyzer::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    frontEnd.prepare (sr, 2048, 512);
    reset();
    prepared = true;
}

void Analyzer::reset()
{
    frontEnd.reset();
    std::fill (chroma, chroma + 12, 0.0);
    totalSamples = 0.0;
    sumSquares = 0.0;
    peak = 0.0f;
}

void Analyzer::process (const float* left, const float* right, int numSamples)
{
    if (numSamples <= 0)
        return;

    if (! prepared)
        prepare (sr);

    // Mono sum for both the onset front end and the chroma.
    if ((int) monoScratch.size() < numSamples)
        monoScratch.resize ((size_t) numSamples);

    auto* mono = monoScratch.data();

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left != nullptr ? left[i] : 0.0f;
        const float r = right != nullptr ? right[i] : l;
        const float m = 0.5f * (l + r);

        mono[(size_t) i] = m;
        peak = std::max (peak, std::abs (m));
        sumSquares += (double) m * (double) m;
    }

    totalSamples += (double) numSamples;

    processMono (mono, numSamples);
}

void Analyzer::processMono (const float* mono, int numSamples)
{
    if (numSamples <= 0)
        return;

    if (! prepared)
        prepare (sr);

    // Chromagram: a small FFT per ~46 ms block, energy folded onto pitch classes.
    const int block = 4096;
    static thread_local Fft chromaFft (12);
    static thread_local std::vector<float> win, buf, reBuf, imBuf;

    if ((int) win.size() != block)
    {
        win.resize ((size_t) block);
        buf.assign ((size_t) block, 0.0f);
        reBuf.assign ((size_t) block, 0.0f);
        imBuf.assign ((size_t) block, 0.0f);

        for (int i = 0; i < block; ++i)
            win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) (block - 1)));
    }

    const int hopSize = block / 4;
    int pos = 0;

    while (pos + block <= numSamples)
    {
        for (int i = 0; i < block; ++i)
            buf[(size_t) i] = mono[pos + i] * win[(size_t) i];

        chromaFft.forward (buf.data(), reBuf.data(), imBuf.data());

        const double binHz = sr / (double) block;

        for (int k = 2; k < block / 2; ++k)
        {
            const double f = (double) k * binHz;

            if (f < 55.0 || f > 2500.0)
                continue;

            const double mag = std::sqrt ((double) reBuf[(size_t) k] * (double) reBuf[(size_t) k]
                                          + (double) imBuf[(size_t) k] * (double) imBuf[(size_t) k]);

            if (mag <= 0.0)
                continue;

            // Continuous pitch class, A4 = 440 Hz -> class 9.
            double pc = 12.0 * std::log2 (f / 440.0) + 9.0;
            pc = std::fmod (pc, 12.0);
            if (pc < 0.0)
                pc += 12.0;

            const int lo = (int) std::floor (pc);
            const double frac = pc - (double) lo;
            const int a = lo % 12;
            const int b = (lo + 1) % 12;

            // Fundamentals carry the key: power-weight the magnitudes and tilt
            // the spectrum towards the bass so harmonics do not vote twice.
            const double tilt = f > 110.0 ? (110.0 / f) : 1.0;
            const double e = std::pow (mag, 1.75) * tilt;

            chroma[a] += e * (1.0 - frac);
            chroma[b] += e * frac;
        }

        pos += hopSize;
    }

    frontEnd.process (mono, numSamples);
}

AnalysisResult Analyzer::analyse() const
{
    AnalysisResult r;

    r.durationSeconds = sr > 0.0 ? totalSamples / sr : 0.0;
    r.peak = peak;
    r.rms = totalSamples > 0.0 ? (float) std::sqrt (sumSquares / totalSamples) : 0.0f;

    double bpmConf = 0.0;
    const double bpm = estimateBpmFromEnvelope (frontEnd.getEnvelope(), frontEnd.getFrameRate(), &bpmConf);

    // Reject absurd or silent results.
    const bool loudEnough = r.rms > 0.0015f;

    if (bpm > 0.0 && bpmConf > 0.02 && loudEnough)
    {
        r.bpm = bpm;
        r.bpmConfidence = bpmConf;
        r.hasBeat = true;
    }

    // Krumhansl-Schmuckler key finding over the chromagram.
    static const double majorProfile[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minorProfile[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    double chromaSum = 0.0;
    for (int i = 0; i < 12; ++i)
        chromaSum += chroma[i];

    if (chromaSum > 1.0e-6 && loudEnough)
    {
        std::vector<double> c (12, 0.0);
        for (int i = 0; i < 12; ++i)
            c[(size_t) i] = chroma[i] / chromaSum;

        auto correlate = [&c] (const double* profile, int tonic)
        {
            // Pearson correlation between the chroma and the rotated profile.
            double mp = 0.0, mc = 0.0;
            for (int i = 0; i < 12; ++i)
            {
                mp += profile[i];
                mc += c[(size_t) ((i + tonic) % 12)];
            }
            mp /= 12.0;
            mc /= 12.0;

            double num = 0.0, dp = 0.0, dc = 0.0;
            for (int i = 0; i < 12; ++i)
            {
                const double p = profile[i] - mp;
                const double v = c[(size_t) ((i + tonic) % 12)] - mc;
                num += p * v;
                dp += p * p;
                dc += v * v;
            }

            if (dp <= 1.0e-12 || dc <= 1.0e-12)
                return 0.0;

            return num / std::sqrt (dp * dc);
        };

        double best = -2.0, second = -2.0;
        int bestTonic = 0;
        bool bestMinor = false;

        for (int tonic = 0; tonic < 12; ++tonic)
        {
            for (int mode = 0; mode < 2; ++mode)
            {
                const double score = correlate (mode == 0 ? majorProfile : minorProfile, tonic);

                if (score > best)
                {
                    second = best;
                    best = score;
                    bestTonic = tonic;
                    bestMinor = (mode == 1);
                }
                else if (score > second)
                {
                    second = score;
                }
            }
        }

        if (best > 0.35)
        {
            r.keyIndex = bestTonic;
            r.isMinor = bestMinor;
            r.hasKey = true;
            r.keyConfidence = std::min (1.0, std::max (0.0, (best - second) * 2.0));
        }
    }

    return r;
}

//==============================================================================
std::string midiNoteName (int pitchClass)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int pc = ((pitchClass % 12) + 12) % 12;
    return names[pc];
}

std::string camelotName (int pitchClass, bool minorKey)
{
    // Camelot wheel: 8B = C major, 8A = A minor.
    static const char* majorCodes[12] = { "8B", "3B", "10B", "5B", "12B", "7B", "2B", "9B", "4B", "11B", "6B", "1B" };
    static const char* minorCodes[12] = { "5A", "12A", "7A", "2A", "9A", "4A", "11A", "6A", "1A", "8A", "3A", "10A" };
    const int pc = ((pitchClass % 12) + 12) % 12;
    return minorKey ? minorCodes[pc] : majorCodes[pc];
}

std::string AnalysisResult::bpmText() const
{
    if (! hasBeat || bpm <= 0.0)
        return {};

    const int rounded = (int) std::lround (bpm);
    return std::to_string (rounded) + " BPM";
}

std::string AnalysisResult::keyText() const
{
    if (! hasKey)
        return {};

    return midiNoteName (keyIndex) + (isMinor ? " Min" : " Maj");
}

std::string AnalysisResult::camelotText() const
{
    if (! hasKey)
        return {};

    return camelotName (keyIndex, isMinor);
}

} // namespace bb
