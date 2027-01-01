# BeatBridge

**A free, open-source, zero-watermark master-bus plugin for beatmakers.**
Put it on the master bus, press record, play the beat, press stop. BeatBridge
catches the audio as it plays (no export), reads the tempo and the key, writes
the Type Beat title/description/tags, renders a crisp 1080×1920 video and posts
it to your own YouTube channel.

- **Free. MIT. No account needed to use the plugin.** Nothing is sent anywhere
  until *you* connect a YouTube channel and press Post.
- **Your audio is untouched.** The plugin is a bit-transparent pass-through with
  zero added latency: `processBlock` only copies frames into a lock-free ring
  buffer.
- **Zero watermark.** The video is your cover art (or one BeatBridge paints) plus
  an optional animated waveform. No logo, no "made with" badge.
- **Bring your own Google OAuth client.** No client secret is compiled in, no
  shared quota: you create a free Google Cloud OAuth client once and paste the
  ID into Settings. See [docs/YOUTUBE-OAUTH-SETUP.md](docs/YOUTUBE-OAUTH-SETUP.md).

Phase 1 is what you see here. Instagram/TikTok destinations are visible in the
UI but disabled ("soon") — nothing there is faked.

---

## What works in Phase 1

| Feature | State |
| --- | --- |
| Transparent stereo pass-through on the master bus (VST3 / AU / Standalone) | built |
| Lock-free capture into a 24-bit WAV while the DAW plays | built |
| BPM detection (spectral-flux onset envelope + autocorrelation, tempo-octave correction) | built, unit tested |
| Key detection (chromagram + Krumhansl–Schmuckler) with Camelot code | built, unit tested |
| Editable Type Beat title / tags with BPM & key auto-filled | built |
| 1080×1920 H.264 render through ffmpeg (bundled or system) with animated waveform | built |
| YouTube OAuth 2.0 loopback + PKCE sign-in, refresh token in the OS credential store | built (needs your OAuth client ID) |
| Resumable YouTube upload (`uploadType=resumable`, 16 MiB chunks) | built (same) |
| Payments / Stripe | deliberately absent |

What still needs a real machine: loading the VST3 in FL Studio and recording a
live beat, and one end-to-end upload with your own Google OAuth client.

## Install (Windows)

1. Download `BeatBridge-Windows-VST3.zip` from the latest green run of the
   [build workflow](../../actions).
2. Copy `BeatBridge.vst3` to `C:\Program Files\Common Files\VST3`.
3. In FL Studio: *Options → Manage plugins → Find more plugins*, then drop
   **BeatBridge** in the **last slot of the Master mixer track**.
4. `BeatBridge.exe` (Standalone) is included if you want to open the panel and
   look at it without a DAW.

macOS (VST3 + AU) and Linux (VST3) builds are produced by the same workflow.

## Putting ffmpeg in place

BeatBridge looks for `ffmpeg` (or `ffmpeg.exe`) in this order:

1. next to the plugin binary, or in a `tools/` folder beside it,
2. `%APPDATA%\BeatBridge\` (macOS: `~/Library/Application Support/BeatBridge/`),
3. your `PATH`.

If it is not found, the Settings screen says so and lets you pick the file.
Rendering does not use any online service.

## Build from source

```bash
# core tests only (no JUCE download, a few seconds)
cmake -S . -B build -DBEATBRIDGE_BUILD_PLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4 && ctest --test-dir build --output-on-failure

# the plugin (JUCE 8.0.15 is fetched automatically)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
```

The build needs a C++17 compiler and CMake ≥ 3.22. Windows uses Visual Studio
2022, macOS Xcode, Linux the usual `libasound2-dev`/X11/freetype packages.

## Layout

```
Source/
  PluginProcessor.*      master-bus pass-through, capture lifecycle, pipeline
  PluginEditor.*         the panel: rail, header, Upload/Record/Post/Posted
  ui/                    theme tokens, vector icons, animated widgets
  capture/WavCapture.*   lock-free ring buffer → 24-bit WAV + analyser feed
  dsp/Analysis.*         FFT, onset envelope, BPM, chromagram, key  (no JUCE)
  meta/MetadataGenerator.*  Type Beat title/description/tags      (no JUCE)
  render/FfmpegArgs.*    the exact ffmpeg command line             (no JUCE)
  render/Ffmpeg.*        ffmpeg discovery + progress-driven render
  render/CoverArt.*      painted 1080×1920 cover when you have none
  youtube/YouTubeClient.* OAuth loopback PKCE, token refresh, resumable upload
  platform/Credentials.* OS credential store for the refresh token
tests/TestMain.cpp       unit tests for the JUCE-free core
docs/UI-UX-SPEC.md       the frame-by-frame UI/UX spec this panel implements
docs/YOUTUBE-OAUTH-SETUP.md
```

## Renaming

The product name lives in `CMakeLists.txt` (`PRODUCT_NAME`, `PLUGIN_CODE`,
`BUNDLE_ID`) and in `Source/PluginProcessor.h` (`getName()`). Renaming the
repository has no effect on the binary.

## License

MIT — see [LICENSE](LICENSE). The bundled Inter typeface is under the SIL Open
Font License (`Resources/fonts/Inter-LICENSE.txt`).
