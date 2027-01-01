/*
    BeatBridge — Type Beat metadata generator.
    MIT license — see LICENSE.
*/

#include "meta/MetadataGenerator.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace bb
{
namespace
{
std::string trim (const std::string& s)
{
    std::size_t a = 0, b = s.size();

    while (a < b && std::isspace ((unsigned char) s[a]))
        ++a;
    while (b > a && std::isspace ((unsigned char) s[b - 1]))
        --b;

    return s.substr (a, b - a);
}

std::string lower (std::string s)
{
    std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return s;
}

std::vector<std::string> splitTags (const std::string& raw)
{
    std::vector<std::string> out;
    std::string cur;

    for (char c : raw)
    {
        if (c == ',' || c == '\n' || c == ';')
        {
            const auto t = trim (cur);
            if (! t.empty())
                out.push_back (t);
            cur.clear();
        }
        else
        {
            cur += c;
        }
    }

    const auto t = trim (cur);
    if (! t.empty())
        out.push_back (t);

    return out;
}

void addTag (std::vector<std::string>& tags, const std::string& tag)
{
    if (tag.empty())
        return;

    const auto l = lower (tag);

    for (const auto& existing : tags)
        if (lower (existing) == l)
            return;

    tags.push_back (tag);
}
} // namespace

std::string defaultTypeBeatTitle (const MetadataInput& in)
{
    std::ostringstream os;
    os << "[FREE] ";

    if (! in.mood.empty())
        os << trim (in.mood) << ' ';

    if (! in.genre.empty())
        os << trim (in.genre) << ' ';

    os << "Type Beat";

    if (! in.artistName.empty())
        os << " | " << trim (in.artistName);

    if (! in.year.empty())
        os << " | " << trim (in.year);

    return os.str();
}

std::string limitTags (const std::string& tags, std::size_t maxChars)
{
    auto list = splitTags (tags);
    std::string out;

    for (const auto& t : list)
    {
        const std::string candidate = out.empty() ? t : out + ", " + t;

        if (candidate.size() > maxChars)
            break;

        out = candidate;
    }

    return out;
}

BeatMetadata generateTypeBeatMetadata (const MetadataInput& in)
{
    BeatMetadata out;

    const std::string title = trim (in.userTitle);
    out.title = title.empty() ? defaultTypeBeatTitle (in) : title;

    const std::string bpm = in.analysis.bpmText();
    const std::string key = in.analysis.keyText();
    const std::string camelot = in.analysis.camelotText();

    std::ostringstream desc;

    if (! in.artistName.empty())
        desc << trim (in.artistName) << " — ";
    desc << out.title << "\n\n";

    if (! bpm.empty() || ! key.empty())
    {
        desc << "Tempo: ";
        desc << (bpm.empty() ? "—" : bpm);

        if (! key.empty())
        {
            desc << "   ·   Key: " << key;

            if (in.includeCamelot && ! camelot.empty())
                desc << " (" << camelot << ")";
        }

        desc << "\n";
    }

    if (! in.genre.empty())
        desc << "Style: " << trim (in.genre) << (in.mood.empty() ? "" : (" / " + trim (in.mood))) << "\n";

    desc << "\n";

    if (! in.purchaseUrl.empty())
        desc << "Lease / buy: " << trim (in.purchaseUrl) << "\n";

    desc << "Free to use for non-profit work — credit the producer and link this video.\n";
    desc << "Made with BeatBridge (free, open source): https://github.com/HELBOYCODER/BeatBridge\n\n";

    std::vector<std::string> tags;
    for (const auto& t : splitTags (in.extraTags))
        addTag (tags, t);

    addTag (tags, "type beat");
    addTag (tags, "free type beat");

    if (! in.genre.empty())
    {
        addTag (tags, trim (in.genre) + " type beat");
        addTag (tags, trim (in.genre) + " instrumental");
    }

    if (! in.mood.empty())
        addTag (tags, trim (in.mood) + " " + (in.genre.empty() ? "beat" : trim (in.genre) + " beat"));

    if (! bpm.empty())
    {
        addTag (tags, bpm);
        addTag (tags, bpm + " type beat");
    }

    if (! key.empty())
        addTag (tags, key + " type beat");

    if (in.includeCamelot && ! camelot.empty())
        addTag (tags, camelot);

    if (! in.artistName.empty())
        addTag (tags, trim (in.artistName));

    if (! in.year.empty())
        addTag (tags, trim (in.year) + " type beat");

    addTag (tags, "fl studio");
    addTag (tags, "beat");

    std::string tagLine;
    for (const auto& t : tags)
        tagLine += (tagLine.empty() ? "" : ", ") + t;

    out.tags = limitTags (tagLine);

    if (! out.tags.empty())
        desc << "Tags: " << out.tags << "\n";

    out.description = desc.str();
    return out;
}

} // namespace bb
