/*
    BeatBridge - tools/ShotsMain.cpp

    Renders the *real* editor component into PNG files, one per UI state, so the
    README and the docs show the actual plugin rather than a mockup.

    It builds the same BeBeatBridgeProcessor + BeatBridgeEditor the plugin uses,
    asks the panel for a named state (harnessShowState), and snapshots the
    component tree with JUCE's software renderer at 2x for crisp text.

    On Linux this needs a display for JUCE's GUI init, so run it under xvfb:
        xvfb-run -a ./BeatBridgeShots --out docs/screenshots

    MIT license - see LICENSE.
*/

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "dsp/Analysis.h"

namespace
{
struct StateSpec
{
    const char* id;
    const char* file;
};

const StateSpec kStates[] =
{
    { "home",      "home.png" },
    { "popover",   "record-popover.png" },
    { "recording", "recording.png" },
    { "review",    "review.png" },
    { "post",      "post.png" },
    { "posted",    "posted.png" },
    { "settings",  "settings-youtube.png" }
};

void writePng (const juce::Image& image, const juce::File& file)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();

    juce::FileOutputStream stream (file);

    if (! stream.openedOk())
    {
        std::printf ("could not open %s\n", file.getFullPathName().toRawUTF8());
        return;
    }

    juce::PNGImageFormat png;
    png.writeImageToStream (image, stream);
    std::printf ("wrote %s (%d x %d, %lld bytes)\n",
                 file.getFullPathName().toRawUTF8(),
                 image.getWidth(), image.getHeight(),
                 (long long) file.getSize());
}
} // namespace

static void step (const char* what)
{
    std::printf ("[shots] %s\n", what);
    std::fflush (stdout);
}

int main (int argc, char* argv[])
{
    step ("starting JUCE GUI");

    juce::ScopedJuceInitialiser_GUI juceInit;

    step ("JUCE GUI ready");

    juce::File outDir ("docs/screenshots");

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);

        if (arg == "--out" && i + 1 < argc)
            outDir = juce::File (juce::String (argv[++i]));
    }

    if (outDir.getFullPathName().isEmpty())
        outDir = juce::File::getCurrentWorkingDirectory();

    const auto path = outDir.getFullPathName();

    if (! (path.startsWithChar ('/') || path.contains (":\\") || path.contains (":/")))
        outDir = juce::File::getCurrentWorkingDirectory().getChildFile (path);

    bb::BeatBridgeProcessor proc;
    step ("processor created");

    proc.prepareToPlay (48000.0, 512);
    step ("processor prepared");

    // A representative "captured beat": 128 BPM, F# minor, 34 s.
    bb::AnalysisResult analysis;
    analysis.bpm = 128.0;
    analysis.bpmConfidence = 0.94;
    analysis.hasBeat = true;
    analysis.keyIndex = 6;
    analysis.isMinor = true;
    analysis.hasKey = true;
    analysis.keyConfidence = 0.82;
    analysis.durationSeconds = 34.0;
    analysis.rms = 0.14f;
    analysis.peak = 0.93f;

    proc.harnessSetPreview (analysis, 34.0, 0.46f);
    proc.setArtist ("HELBOY");
    proc.setGenre ("Trap");
    proc.setMood ("Dark");
    proc.setTitle ({}); // the generator fills in "[FREE] Dark Trap Type Beat | HELBOY | 2027"

    bb::BeatBridgeEditor editor (proc);
    step ("editor constructed");

    editor.setSize (bb::theme::defaultWidth, bb::theme::defaultHeight);
    step ("editor sized");

    juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
    step ("dispatch loop settled");

    for (const auto& spec : kStates)
    {
        step (spec.id);
        editor.harnessShowState (spec.id);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);

        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
        writePng (image, outDir.getChildFile (spec.file));
    }

    std::printf ("done\n");
    return 0;
}
