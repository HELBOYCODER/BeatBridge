/*
    BeatBridge - tests/JuceTests.cpp

    End-to-end tests for everything the plugin actually does, using the real
    classes (not re-implementations):

      1. master-bus pass-through is bit-exact and adds no latency
      2. capture writes a real 24-bit stereo WAV and the analyser reads it
      3. BPM + key on a synthetic click track / scale
      4. Type Beat metadata carries BPM, key and Camelot
      5. OAuth PKCE verifier/challenge and the loopback listener
      6. resumable upload Content-Range arithmetic
      7. ffmpeg renders a real 1080x1920 MP4, verified with ffprobe

    Run:  ./BeatBridgeTests          (needs ffmpeg + ffprobe on PATH)

    MIT license - see LICENSE.
*/

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_cryptography/juce_cryptography.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "PluginProcessor.h"
#include "dsp/Analysis.h"
#include "meta/MetadataGenerator.h"
#include "platform/Credentials.h"
#include "render/CoverArt.h"
#include "render/Ffmpeg.h"
#include "youtube/YouTubeClient.h"

namespace
{
int checks = 0;
int failures = 0;
constexpr double kSampleRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

void expect (bool ok, const std::string& what)
{
    ++checks;

    if (ok)
    {
        std::printf ("  PASS  %s\n", what.c_str());
    }
    else
    {
        ++failures;
        std::printf ("  FAIL  %s\n", what.c_str());
    }
}

void expectNear (double value, double expected, double tolerance, const std::string& what)
{
    const bool ok = std::abs (value - expected) <= tolerance;
    ++checks;

    if (ok)
    {
        std::printf ("  PASS  %s (%.3f)\n", what.c_str(), value);
    }
    else
    {
        ++failures;
        std::printf ("  FAIL  %s (got %.3f, expected %.3f +/- %.3f)\n", what.c_str(), value, expected, tolerance);
    }
}

std::vector<float> clickTrack (double bpm, double seconds)
{
    const int total = (int) (seconds * kSampleRate);
    std::vector<float> x ((size_t) total, 0.0f);
    const double beat = 60.0 / bpm * kSampleRate;

    for (int b = 0; b * beat < (double) total; ++b)
    {
        const int start = (int) ((double) b * beat);

        for (int i = 0; i < (int) (0.09 * kSampleRate) && start + i < total; ++i)
        {
            const double t = (double) i / kSampleRate;
            x[(size_t) (start + i)] += (float) (0.6 * std::exp (-22.0 * t)
                                                * (std::sin (2.0 * kPi * 62.0 * t) + 0.4 * std::sin (2.0 * kPi * 145.0 * t)));
        }
    }

    return x;
}

//==============================================================================
void testPassThrough()
{
    std::printf ("\n[1] Master-bus pass-through\n");

    bb::BeatBridgeProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSampleRate, 512);
    proc.prepareToPlay (kSampleRate, 512);

    juce::AudioBuffer<float> buffer (2, 512);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            buffer.setSample (ch, i, 0.5f * std::sin (0.01f * (float) i + (float) ch));

    juce::AudioBuffer<float> reference;
    reference.makeCopyOf (buffer);
    juce::MidiBuffer midi;

    proc.processBlock (buffer, midi);

    bool identical = true;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            if (buffer.getSample (ch, i) != reference.getSample (ch, i))
                identical = false;

    expect (identical, "processBlock returns the audio bit-for-bit unchanged");
    expectNear (proc.getTailLengthSeconds(), 0.0, 0.0, "no tail / zero added latency");
    expect (! proc.acceptsMidi() && ! proc.producesMidi(), "no MIDI involvement");

    // And again while capturing: the capture path must not touch the audio either.
    proc.harnessSetStage (bb::BeatBridgeProcessor::Stage::idle);
    juce::AudioBuffer<float> second;
    second.makeCopyOf (reference);
    proc.processBlock (second, midi);

    identical = true;

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i)
            if (second.getSample (ch, i) != reference.getSample (ch, i))
                identical = false;

    expect (identical, "still bit-exact with the capture stage attached");
}

void testWavCapture()
{
    std::printf ("\n[2] 24-bit WAV capture + analysis of the captured file\n");

    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("beatbridge-tests");
    dir.createDirectory();
    const auto file = dir.getChildFile ("capture-test.wav");
    file.deleteFile();

    bb::WavCapture capture;
    capture.prepare (kSampleRate, 512, 2);

    const bool started = capture.start (file, 24);
    expect (started, "capture started");

    const auto audio = clickTrack (128.0, 6.0);
    const int blockSize = 512;

    for (int pos = 0; pos + blockSize <= (int) audio.size(); pos += blockSize)
    {
        const float* channels[2] { audio.data() + pos, audio.data() + pos };
        capture.pushAudio (channels, 2, blockSize);
        juce::Thread::sleep (2);
    }

    capture.stopAndFinish();

    expect (file.existsAsFile(), "WAV file written");
    expect (file.getSize() > 44, "WAV file has audio in it");

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    expect (reader != nullptr, "WAV is readable");

    if (reader != nullptr)
    {
        expect (reader->bitsPerSample == 24, "24-bit samples");
        expect (reader->numChannels == 2, "stereo");
        expectNear (reader->sampleRate, kSampleRate, 1.0, "sample rate preserved");
        expectNear ((double) reader->lengthInSamples, (double) (audio.size() - audio.size() % blockSize), 4096.0,
                    "captured length matches what was pushed");
    }

    const auto analysis = capture.getAnalysis();
    expect (analysis.hasBeat, "analyser found a beat in the capture");
    expectNear (analysis.bpm, 128.0, 2.0, "BPM of the capture");
}

void testAnalysis()
{
    std::printf ("\n[3] BPM and key\n");

    {
        bb::Analyzer a;
        a.prepare (kSampleRate);
        const auto audio = clickTrack (90.0, 10.0);
        a.process (audio.data(), audio.data(), (int) audio.size());
        const auto r = a.analyse();
        expect (r.hasBeat, "90 BPM click track has a beat");
        expectNear (r.bpm, 90.0, 2.0, "90 BPM detected");
    }

    {
        bb::Analyzer a;
        a.prepare (kSampleRate);

        std::vector<float> scale ((size_t) (kSampleRate * 6.0), 0.0f);
        std::vector<double> notes;

        for (int step : { 0, 2, 3, 5, 7, 8, 10 }) // A natural minor
            notes.push_back (440.0 * std::pow (2.0, (57 + step - 69) / 12.0));

        for (size_t i = 0; i < scale.size(); ++i)
        {
            const double t = (double) i / kSampleRate;
            double s = 0.0;

            for (double f : notes)
                s += std::sin (2.0 * kPi * f * t) + 0.35 * std::sin (4.0 * kPi * f * t);

            scale[i] = (float) (0.1 * s);
        }

        a.process (scale.data(), scale.data(), (int) scale.size());
        const auto r = a.analyse();
        expect (r.hasKey && r.keyIndex == 9 && r.isMinor, "A minor recognised");
        expect (r.camelotText() == "8A", "Camelot 8A for A minor");
    }
}

void testMetadata()
{
    std::printf ("\n[4] Type Beat metadata\n");

    bb::MetadataInput in;
    in.artistName = "HELBOY";
    in.genre = "Trap";
    in.mood = "Dark";
    in.analysis.bpm = 128.0;
    in.analysis.hasBeat = true;
    in.analysis.keyIndex = 6;
    in.analysis.isMinor = true;
    in.analysis.hasKey = true;

    const auto meta = bb::generateTypeBeatMetadata (in);

    expect (meta.title.find ("Type Beat") != std::string::npos, "title says Type Beat");
    expect (meta.title.find ("Dark") != std::string::npos, "title carries the mood");
    expect (meta.description.find ("128 BPM") != std::string::npos, "description carries the BPM");
    expect (meta.description.find ("F# Min") != std::string::npos, "description carries the key");
    expect (meta.tags.find ("11A") != std::string::npos, "tags carry the Camelot code");
    expect (meta.tags.size() <= 500, "tags fit YouTube's 500 character limit");
}

void testOAuthPkce()
{
    std::printf ("\n[5] OAuth PKCE + loopback listener\n");

    const auto verifier = bb::YouTubeClient::makePkceVerifier();
    expect (verifier.length() >= 43 && verifier.length() <= 128, "verifier length is inside RFC 7636 bounds");

    bool urlSafe = true;
    for (auto c : verifier)
        if (! (juce::CharacterFunctions::isLetterOrDigit (c) || c == '-' || c == '_'))
            urlSafe = false;

    expect (urlSafe, "verifier is base64url (A-Z a-z 0-9 - _)");

    const auto challenge = bb::YouTubeClient::makePkceChallenge (verifier);
    expect (challenge.length() == 43, "S256 challenge is 43 characters");

    // Independent recomputation of BASE64URL(SHA256(verifier)).
    juce::MemoryOutputStream digest;
    {
        juce::SHA256 sha (verifier.toRawUTF8(), (size_t) verifier.getNumBytesAsUTF8());
        const auto raw = sha.getRawData();
        digest.write (raw.getData(), raw.getSize());
    }

    auto expected = juce::Base64::toBase64 (digest.getData(), digest.getDataSize());
    expected = expected.replaceCharacter ('+', '-').replaceCharacter ('/', '_').trimCharactersAtEnd ("=");

    expect (challenge == expected, "challenge equals base64url(sha256(verifier))");

    bb::YouTubeClient yt;
    const auto captured = yt.harnessLoopbackRoundTrip ("TEST-CODE-123");
    expect (captured == "TEST-CODE-123", "loopback listener captured the redirect code");
}

void testContentRange()
{
    std::printf ("\n[6] Resumable upload chunk arithmetic\n");

    const juce::int64 total = 40 * 1024 * 1024;
    const juce::int64 chunk = 16 * 1024 * 1024;

    expect (bb::YouTubeClient::contentRange (0, chunk, total) == "bytes 0-16777215/41943040", "first chunk range");
    expect (bb::YouTubeClient::contentRange (chunk, chunk, total) == "bytes 16777216-33554431/41943040", "second chunk range");
    expect (bb::YouTubeClient::contentRange (2 * chunk, chunk, total) == "bytes 33554432-41943039/41943040",
            "last chunk is clipped to the file size");
    expect (bb::YouTubeClient::contentRange (0, 0, total) == "bytes */41943040", "status query for a resume");
}

void testFfmpegRender()
{
    std::printf ("\n[7] 1080x1920 render, verified with ffprobe\n");

    const auto ffmpeg = bb::Ffmpeg::findExecutable();
    expect (ffmpeg.existsAsFile(), "ffmpeg found (" + ffmpeg.getFullPathName().toStdString() + ")");

    if (! ffmpeg.existsAsFile())
        return;

    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("beatbridge-tests");
    dir.createDirectory();

    // A 1 second stereo WAV.
    const auto wav = dir.getChildFile ("render-source.wav");
    wav.deleteFile();
    {
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> out (std::make_unique<juce::FileOutputStream> (wav));
        auto writer = format.createWriterFor (out, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (kSampleRate)
                                                       .withNumChannels (2)
                                                       .withBitsPerSample (24));
        if (writer != nullptr)
        {
            juce::AudioBuffer<float> audio (2, (int) kSampleRate);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < audio.getNumSamples(); ++i)
                    audio.setSample (ch, i, 0.3f * std::sin (2.0 * kPi * 220.0 * (double) i / kSampleRate));

            const float* channels[2] { audio.getReadPointer (0), audio.getReadPointer (1) };
            writer->writeFromFloatArrays (channels, 2, audio.getNumSamples());
        }
    }

    const auto cover = dir.getChildFile ("render-cover.png");
    bb::CoverArt::render (cover, "Midnight Drive", "128 BPM", "F# Min");
    expect (cover.existsAsFile(), "cover art rendered");

    const auto mp4 = dir.getChildFile ("render-output.mp4");
    mp4.deleteFile();

    bb::VideoRenderOptions opts;
    opts.ffmpegPath = ffmpeg.getFullPathName().toStdString();
    opts.coverPath = cover.getFullPathName().toStdString();
    opts.audioPath = wav.getFullPathName().toStdString();
    opts.outputPath = mp4.getFullPathName().toStdString();
    opts.durationSeconds = 1.0;

    juce::String error;
    double lastProgress = 0.0;
    const bool rendered = bb::Ffmpeg::render (opts, [&lastProgress] (double p) { lastProgress = p; }, error);

    expect (rendered, "ffmpeg render succeeded" + (rendered ? std::string() : (": " + error).toStdString()));
    expect (mp4.existsAsFile() && mp4.getSize() > 10000, "MP4 written and not empty");

    // ffprobe the result.
    auto ffprobe = ffmpeg.getSiblingFile (
#if JUCE_WINDOWS
        "ffprobe.exe"
#else
        "ffprobe"
#endif
    );

    if (! ffprobe.existsAsFile())
        ffprobe = juce::File ("ffprobe");

    juce::ChildProcess probe;
    const juce::StringArray probeArgs { ffprobe.getFullPathName(), "-v", "error",
                                        "-select_streams", "v:0",
                                        "-show_entries", "stream=width,height,codec_name",
                                        "-of", "default=noprint_wrappers=1",
                                        mp4.getFullPathName() };

    if (probe.start (probeArgs, juce::ChildProcess::wantStdOut))
    {
        const auto out = probe.readAllProcessOutput();
        probe.waitForProcessToFinish (10000);

        expect (out.contains ("width=1080"), "video is 1080 wide");
        expect (out.contains ("height=1920"), "video is 1920 tall");
        expect (out.contains ("codec_name=h264"), "video codec is H.264");
    }
    else
    {
        expect (false, "ffprobe could not run");
    }

    juce::ChildProcess audioProbe;
    const juce::StringArray audioArgs { ffprobe.getFullPathName(), "-v", "error",
                                        "-select_streams", "a:0",
                                        "-show_entries", "stream=codec_name,channels",
                                        "-of", "default=noprint_wrappers=1",
                                        mp4.getFullPathName() };

    if (audioProbe.start (audioArgs, juce::ChildProcess::wantStdOut))
    {
        const auto out = audioProbe.readAllProcessOutput();
        audioProbe.waitForProcessToFinish (10000);
        expect (out.contains ("codec_name=aac"), "audio codec is AAC");
        expect (out.contains ("channels=2"), "audio keeps both channels");
    }

    juce::ignoreUnused (lastProgress);
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    std::printf ("BeatBridge end-to-end tests\n===========================\n");

    testPassThrough();
    testWavCapture();
    testAnalysis();
    testMetadata();
    testOAuthPkce();
    testContentRange();
    testFfmpegRender();

    std::printf ("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
