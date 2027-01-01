/*
    BeatBridge - ffmpeg argument builder.
    MIT license - see LICENSE.
*/

#include "render/FfmpegArgs.h"

#include <sstream>

namespace bb
{

std::vector<std::string> buildFfmpegArgs (const VideoRenderOptions& opts)
{
    const int w = opts.width > 0 ? opts.width : 1080;
    const int h = opts.height > 0 ? opts.height : 1920;
    const int fps = opts.fps > 0 ? opts.fps : 30;

    std::vector<std::string> a;
    auto add = [&a] (const std::string& s) { a.push_back (s); };

    add ("-y");
    add ("-hide_banner");
    add ("-loglevel"); add ("error");
    add ("-progress"); add (opts.progressPath.empty() ? std::string ("pipe:1") : opts.progressPath);
    add ("-nostats");

    // Background: the cover art, looped as a still.
    add ("-loop"); add ("1");
    add ("-framerate"); add (std::to_string (fps));
    add ("-i"); add (opts.coverPath);

    // Audio: the captured beat.
    add ("-i"); add (opts.audioPath);

    const std::string size = std::to_string (w) + ":" + std::to_string (h);
    const std::string bg =
        "[0:v]scale=" + size + ":force_original_aspect_ratio=increase,"
        "crop=" + size + ",setsar=1,format=rgba[bg]";

    std::ostringstream filter;
    filter << bg << ";";

    if (opts.animatedWaveform)
    {
        const int waveH = (int) ((double) h * 0.19);
        const std::string waveW = std::to_string (w - 120);

        filter << "[1:a]showwaves=s=" << waveW << "x" << waveH
               << ":mode=cline:rate=" << fps
               << ":colors=0x9B8BFF|0xFFFFFF[wave];"
               << "[bg][wave]overlay=(W-w)/2:" << (h - waveH - 360)
               << ":shortest=1,format=yuv420p[v]";
    }
    else
    {
        filter << "[bg]format=yuv420p[v]";
    }

    add ("-filter_complex"); add (filter.str());
    add ("-map"); add ("[v]");
    add ("-map"); add ("1:a");

    add ("-c:v"); add ("libx264");
    add ("-preset"); add ("medium");
    add ("-crf"); add ("18");
    add ("-pix_fmt"); add ("yuv420p");
    add ("-r"); add (std::to_string (fps));

    add ("-c:a"); add ("aac");
    add ("-b:a"); add (std::to_string (opts.audioBitrateKbps > 0 ? opts.audioBitrateKbps : 320) + "k");
    add ("-ar"); add ("48000");

    add ("-movflags"); add ("+faststart");

    if (opts.durationSeconds > 0.0)
    {
        std::ostringstream d;
        d.setf (std::ios::fixed);
        d.precision (3);
        d << opts.durationSeconds;
        add ("-t"); add (d.str());
    }

    add ("-shortest");
    add (opts.outputPath);

    return a;
}

std::string buildFfmpegCommandLine (const std::vector<std::string>& args)
{
    std::string out;

    for (const auto& s : args)
    {
        if (! out.empty())
            out += ' ';

        const bool needsQuotes = s.find (' ') != std::string::npos || s.find (';') != std::string::npos;

        if (needsQuotes)
            out += '"' + s + '"';
        else
            out += s;
    }

    return out;
}

} // namespace bb
