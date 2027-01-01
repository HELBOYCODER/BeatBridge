/*
    BeatBridge — unit tests for the JUCE-free core (DSP, metadata, ffmpeg args).
    Build & run:  cmake --build build --target dsp-tests && ctest --test-dir build

    MIT license — see LICENSE.
*/

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "dsp/Analysis.h"
#include "meta/MetadataGenerator.h"
#include "render/FfmpegArgs.h"

namespace
{
int failures = 0;
int checks = 0;

void check (bool ok, const std::string& what)
{
    ++checks;

    if (! ok)
    {
        ++failures;
        std::printf ("  FAIL  %s\n", what.c_str());
    }
}

void checkNear (double value, double expected, double tolerance, const std::string& what)
{
    const bool ok = std::abs (value - expected) <= tolerance;
    ++checks;

    if (! ok)
    {
        ++failures;
        std::printf ("  FAIL  %s (got %.3f, expected %.3f +/- %.3f)\n",
                     what.c_str(), value, expected, tolerance);
    }
}

constexpr double kSampleRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

//==============================================================================
/** Percussive click track: a decaying sine "kick" on every beat. */
std::vector<float> makeClickTrack (double bpm, double seconds, double sampleRate = kSampleRate)
{
    const int total = (int) (seconds * sampleRate);
    std::vector<float> x ((size_t) total, 0.0f);

    const double beatSamples = 60.0 / bpm * sampleRate;

    for (int b = 0; b * beatSamples < (double) total; ++b)
    {
        const int start = (int) ((double) b * beatSamples);
        const int length = (int) (0.09 * sampleRate);

        for (int i = 0; i < length && start + i < total; ++i)
        {
            const double t = (double) i / sampleRate;
            const double env = std::exp (-22.0 * t);
            const double body = std::sin (2.0 * kPi * 62.0 * t) + 0.4 * std::sin (2.0 * kPi * 145.0 * t);
            x[(size_t) (start + i)] += (float) (0.6 * env * body);
        }
    }

    return x;
}

/** A chord or a scale, played as sine partials with a little vibrato-free decay. */
std::vector<float> makeTones (const std::vector<double>& freqs, double seconds, double sampleRate = kSampleRate)
{
    const int total = (int) (seconds * sampleRate);
    std::vector<float> x ((size_t) total, 0.0f);

    for (int i = 0; i < total; ++i)
    {
        const double t = (double) i / sampleRate;
        double s = 0.0;

        for (double f : freqs)
            s += std::sin (2.0 * kPi * f * t) + 0.35 * std::sin (4.0 * kPi * f * t) + 0.15 * std::sin (6.0 * kPi * f * t);

        const double fade = std::min (1.0, t / 0.05);
        x[(size_t) i] = (float) (0.12 * s * fade);
    }

    return x;
}

double hz (int midiNote)
{
    return 440.0 * std::pow (2.0, (midiNote - 69) / 12.0);
}

//==============================================================================
void testFft()
{
    std::printf ("FFT against a known sine\n");

    bb::Fft fft (10); // 1024
    const int n = fft.size();
    std::vector<float> in ((size_t) n, 0.0f), re ((size_t) n, 0.0f), im ((size_t) n, 0.0f);

    const int bin = 64;

    for (int i = 0; i < n; ++i)
        in[(size_t) i] = (float) std::cos (2.0 * kPi * bin * i / n);

    fft.forward (in.data(), re.data(), im.data());

    double magBin = std::sqrt ((double) re[(size_t) bin] * re[(size_t) bin] + (double) im[(size_t) bin] * im[(size_t) bin]) / (double) n;
    double magOther = 0.0;

    for (int k = 0; k < n / 2; ++k)
        if (k != bin)
            magOther = std::max (magOther, std::abs ((double) re[(size_t) k]) / (double) n);

    checkNear (magBin, 0.5, 0.01, "energy lands in the right bin");
    check (magOther < 0.01, "no leakage into other bins");
}

void testTempo()
{
    for (double bpm : { 128.0, 90.0, 174.0 })
    {
        std::printf ("BPM detection at %.0f\n", bpm);

        bb::Analyzer an;
        an.prepare (kSampleRate);

        const auto audio = makeClickTrack (bpm, 12.0);
        an.process (audio.data(), audio.data(), (int) audio.size());

        const auto r = an.analyse();

        check (r.hasBeat, "a click track is detected as having a beat");
        checkNear (r.bpm, bpm, 2.0, "tempo within 2 BPM");
        check (r.bpmConfidence > 0.05, "tempo confidence above the floor");
    }
}

void testKey()
{
    std::printf ("Key detection (C major chord)\n");
    {
        bb::Analyzer an;
        an.prepare (kSampleRate);

        const auto audio = makeTones ({ hz (60), hz (64), hz (67) }, 6.0); // C4 E4 G4
        an.process (audio.data(), audio.data(), (int) audio.size());

        const auto r = an.analyse();
        check (r.hasKey, "C major triad gives a key");
        check (r.keyIndex == 0, "tonic is C");
        check (! r.isMinor, "mode is major");
        check (r.keyText() == "C Maj", "key text is 'C Maj'");
    }

    std::printf ("Key detection (A minor scale)\n");
    {
        bb::Analyzer an;
        an.prepare (kSampleRate);

        // A3 B3 C4 D4 E4 F4 G4
        std::vector<double> scale;
        for (int step : { 0, 2, 3, 5, 7, 8, 10 })
            scale.push_back (hz (57 + step));

        const auto audio = makeTones (scale, 8.0);
        an.process (audio.data(), audio.data(), (int) audio.size());

        const auto r = an.analyse();
        check (r.hasKey, "A minor scale gives a key");
        check (r.keyIndex == 9, "tonic is A");
        check (r.isMinor, "mode is minor");
        check (r.keyText() == "A Min", "key text is 'A Min'");
        check (r.camelotText() == "8A", "camelot for A minor is 8A");
    }
}

void testSilence()
{
    std::printf ("Silence is not mistaken for music\n");

    bb::Analyzer an;
    an.prepare (kSampleRate);

    std::vector<float> silence ((size_t) (kSampleRate * 4.0), 0.0f);
    an.process (silence.data(), silence.data(), (int) silence.size());

    const auto r = an.analyse();
    check (! r.hasBeat, "no BPM from silence");
    check (! r.hasKey, "no key from silence");
    check (r.bpmText().empty(), "BPM text empty for silence");
}

void testMetadata()
{
    std::printf ("Type Beat metadata\n");

    bb::MetadataInput in;
    in.artistName = "HELBOY";
    in.genre = "Trap";
    in.mood = "Dark";
    in.analysis.bpm = 128.0;
    in.analysis.hasBeat = true;
    in.analysis.bpmConfidence = 0.8;
    in.analysis.keyIndex = 6;
    in.analysis.isMinor = true;
    in.analysis.hasKey = true;
    in.analysis.keyConfidence = 0.9;

    const auto m = bb::generateTypeBeatMetadata (in);

    check (m.title.find ("Type Beat") != std::string::npos, "default title mentions Type Beat");
    check (m.title.find ("Dark") != std::string::npos, "default title carries the mood");
    check (m.description.find ("128 BPM") != std::string::npos, "description carries the BPM");
    check (m.description.find ("F# Min") != std::string::npos, "description carries the key");
    check (m.description.find ("11A") != std::string::npos, "description carries the camelot code");
    check (m.tags.find ("128 BPM") != std::string::npos, "tags carry the BPM");
    check (m.tags.size() <= 500, "tags stay inside YouTube's limit");

    in.userTitle = "Midnight Drive";
    const auto m2 = bb::generateTypeBeatMetadata (in);
    check (m2.title == "Midnight Drive", "a typed title is kept as-is");

    std::string huge;
    for (int i = 0; i < 200; ++i)
        huge += "tag" + std::to_string (i) + ",";

    check (bb::limitTags (huge).size() <= 500, "limitTags trims to 500 characters");
}

void testFfmpegArgs()
{
    std::printf ("ffmpeg command line\n");

    bb::VideoRenderOptions o;
    o.coverPath = "/tmp/cover.png";
    o.audioPath = "/tmp/capture.wav";
    o.outputPath = "/tmp/out.mp4";

    const auto args = bb::buildFfmpegArgs (o);
    const auto cmd = bb::buildFfmpegCommandLine (args);

    check (cmd.find ("1080:1920") != std::string::npos, "renders 1080x1920");
    check (cmd.find ("libx264") != std::string::npos, "uses H.264");
    check (cmd.find ("yuv420p") != std::string::npos, "compatible pixel format");
    check (cmd.find ("showwaves") != std::string::npos, "animated waveform overlay");
    check (cmd.find ("+faststart") != std::string::npos, "moov atom moved to the front");
    check (args.back() == "/tmp/out.mp4", "output path is last");

    o.animatedWaveform = false;
    const auto plain = bb::buildFfmpegCommandLine (bb::buildFfmpegArgs (o));
    check (plain.find ("showwaves") == std::string::npos, "static cover when the waveform is off");
}

} // namespace

int main()
{
    std::printf ("BeatBridge core tests\n=====================\n");

    testFft();
    testTempo();
    testKey();
    testSilence();
    testMetadata();
    testFfmpegArgs();

    std::printf ("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
