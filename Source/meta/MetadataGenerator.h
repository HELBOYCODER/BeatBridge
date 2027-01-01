/*
    BeatBridge — Type Beat metadata (pure C++, unit-testable).
    MIT license — see LICENSE.
*/

#pragma once

#include <string>
#include <vector>

#include "dsp/Analysis.h"

namespace bb
{

struct MetadataInput
{
    std::string userTitle;    // what the producer typed, may be empty
    std::string artistName;   // e.g. "HELBOY"
    std::string genre;        // e.g. "Trap"
    std::string mood;         // e.g. "Dark"
    std::string extraTags;    // comma or space separated, optional
    std::string purchaseUrl;  // optional
    std::string year = "2027";
    AnalysisResult analysis;
    bool includeCamelot = true;
};

struct BeatMetadata
{
    std::string title;
    std::string description;
    std::string tags; // comma separated, trimmed to YouTube's 500 character limit
};

/** Title / description / tags for a Type Beat upload, with BPM & key auto-filled. */
BeatMetadata generateTypeBeatMetadata (const MetadataInput& in);

/** "FREE" + genre + "Type Beat" style title used when the producer typed nothing. */
std::string defaultTypeBeatTitle (const MetadataInput& in);

/** Trim a comma separated tag list so YouTube accepts it (<= 500 characters). */
std::string limitTags (const std::string& tags, std::size_t maxChars = 500);

} // namespace bb
