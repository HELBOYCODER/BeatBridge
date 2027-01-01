/*
    BeatBridge - youtube/YouTubeClient.cpp
    MIT license - see LICENSE.
*/

#include "youtube/YouTubeClient.h"

#include <juce_cryptography/juce_cryptography.h>
#include <juce_events/juce_events.h>

#include "platform/Credentials.h"

namespace bb
{
namespace
{
constexpr const char* authEndpoint = "https://accounts.google.com/o/oauth2/v2/auth";
constexpr const char* tokenEndpoint = "https://oauth2.googleapis.com/token";
constexpr const char* uploadEndpoint = "https://www.googleapis.com/upload/youtube/v3/videos";
constexpr const char* channelsEndpoint = "https://www.googleapis.com/youtube/v3/channels";
constexpr const char* scope = "https://www.googleapis.com/auth/youtube.upload https://www.googleapis.com/auth/youtube.readonly";
constexpr const char* refreshKey = "youtube-refresh";

juce::String base64Url (const void* data, size_t size)
{
    auto b64 = juce::Base64::toBase64 (data, size);
    b64 = b64.replaceCharacter ('+', '-').replaceCharacter ('/', '_');
    return b64.trimCharactersAtEnd ("=");
}

juce::String randomVerifier()
{
    juce::uint8 bytes[32];
    auto& rng = juce::Random::getSystemRandom();

    for (auto& b : bytes)
        b = (juce::uint8) rng.nextInt (256);

    return base64Url (bytes, sizeof (bytes));
}

juce::String pkceChallenge (const juce::String& verifier)
{
    juce::SHA256 sha (verifier.toRawUTF8(), (size_t) verifier.getNumBytesAsUTF8());
    const auto raw = sha.getRawData();
    return base64Url (raw.getData(), raw.getSize());
}

juce::String headerString (const juce::StringPairArray& headers)
{
    juce::String s;

    for (int i = 0; i < headers.size(); ++i)
        s << headers.getAllKeys()[i] << ": " << headers.getAllValues()[i] << "\r\n";

    return s;
}

juce::String escape (const juce::String& s)
{
    return juce::URL::addEscapeChars (s, false);
}

juce::String formEncode (const juce::StringPairArray& pairs)
{
    juce::String s;

    for (int i = 0; i < pairs.size(); ++i)
        s << (i > 0 ? "&" : "") << escape (pairs.getAllKeys()[i]) << "=" << escape (pairs.getAllValues()[i]);

    return s;
}
} // namespace

//==============================================================================
YouTubeClient::YouTubeClient()
    : juce::Thread ("BeatBridge YouTube auth")
{
    refreshToken = credentials::loadToken (refreshKey);
}

YouTubeClient::~YouTubeClient()
{
    stopListener();
    stopThread (2000);
}

void YouTubeClient::setClientId (const juce::String& id)
{
    clientId = id.trim();
}

juce::String YouTubeClient::getClientId() const
{
    return clientId;
}

bool YouTubeClient::hasClientId() const
{
    return clientId.isNotEmpty();
}

bool YouTubeClient::isSignedIn() const
{
    return refreshToken.isNotEmpty();
}

juce::String YouTubeClient::getChannelTitle() const
{
    return channelTitle;
}

void YouTubeClient::signOut()
{
    accessToken.clear();
    refreshToken.clear();
    channelTitle.clear();
    accessTokenExpiryMs = 0;
    credentials::removeToken (refreshKey);
}

//==============================================================================
YouTubeClient::Reply YouTubeClient::send (const juce::String& method,
                                          const juce::String& urlString,
                                          const juce::String& body,
                                          const juce::StringPairArray& headers,
                                          int timeoutMs)
{
    Reply reply;

    juce::URL url (urlString);

    if (body.isNotEmpty())
        url = url.withPOSTData (body);

    const auto extraHeaders = headers.size() > 0 ? headerString (headers) : juce::String();

    auto options = juce::URL::InputStreamOptions (body.isEmpty() ? juce::URL::ParameterHandling::inAddress
                                                                 : juce::URL::ParameterHandling::inPostData)
                       .withHttpRequestCmd (method)
                       .withConnectionTimeoutMs (timeoutMs)
                       .withNumRedirectsToFollow (5)
                       .withStatusCode (&reply.status)
                       .withResponseHeaders (&reply.headers)
                       .withExtraHeaders (extraHeaders);

    if (auto stream = url.createInputStream (options))
        reply.body = stream->readEntireStreamAsString();

    return reply;
}

YouTubeClient::Reply YouTubeClient::sendChunk (const juce::String& urlString,
                                               const juce::MemoryBlock& chunk,
                                               const juce::String& contentRange,
                                               int timeoutMs)
{
    Reply reply;

    juce::URL url = juce::URL (urlString).withPOSTData (chunk);

    juce::StringPairArray headers;
    headers.set ("Content-Type", "video/mp4");
    headers.set ("Content-Range", contentRange);

    if (accessToken.isNotEmpty())
        headers.set ("Authorization", "Bearer " + accessToken);

    auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                       .withHttpRequestCmd ("PUT")
                       .withConnectionTimeoutMs (timeoutMs)
                       .withStatusCode (&reply.status)
                       .withResponseHeaders (&reply.headers)
                       .withExtraHeaders (headerString (headers));

    if (auto stream = url.createInputStream (options))
        reply.body = stream->readEntireStreamAsString();

    return reply;
}

//==============================================================================
bool YouTubeClient::startListener()
{
    stopListener();

    // Ask the OS for a free port; fall back to a random high port.
    if (! listener.createListener (0, "127.0.0.1"))
    {
        const int port = 49152 + juce::Random::getSystemRandom().nextInt (14000);

        if (! listener.createListener (port, "127.0.0.1"))
            return false;
    }

    listenerPort.store (listener.getBoundPort());

    if (listenerPort.load() <= 0)
        return false;

    listenerShouldStop.store (false);
    authCodeReceived.store (false);

    {
        const juce::ScopedLock sl (authLock);
        authCode.clear();
        authError.clear();
    }

    startThread (juce::Thread::Priority::normal);
    return true;
}

void YouTubeClient::stopListener()
{
    if (! listener.isConnected() && listenerPort.load() <= 0)
        return;

    listenerShouldStop.store (true);

    // Unblock waitForNextConnection() with a throwaway connection.
    {
        juce::StreamingSocket poke;

        if (poke.connect ("127.0.0.1", listenerPort.load(), 300))
            poke.close();
    }

    stopThread (2000);
    listener.close();
    listenerPort.store (0);
}

void YouTubeClient::run()
{
    while (! listenerShouldStop.load() && ! authCodeReceived.load())
    {
        auto* connection = listener.waitForNextConnection();

        if (connection == nullptr)
        {
            wait (50);
            continue;
        }

        std::unique_ptr<juce::StreamingSocket> socket (connection);
        socket->waitUntilReady (true, 3000);

        char buffer[8192] = {};
        const int got = socket->read (buffer, (int) sizeof (buffer) - 1, false);

        if (got <= 0)
            continue;

        const juce::String request (buffer, (size_t) got);
        const auto requestLine = request.upToFirstOccurrenceOf ("\r\n", false, false);
        const auto target = requestLine.fromFirstOccurrenceOf (" ", false, false)
                                       .upToFirstOccurrenceOf (" ", false, false);

        const auto respond = [&socket] (const juce::String& title, const juce::String& message)
        {
            const auto html = "<!doctype html><meta charset=utf-8>"
                              "<title>" + title + "</title>"
                              "<body style=\"background:#17181b;color:#f2f3f5;font-family:system-ui;display:flex;"
                              "align-items:center;justify-content:center;height:100vh;margin:0\">"
                              "<div style=\"text-align:center\"><h2 style=\"font-weight:600\">" + title + "</h2>"
                              "<p style=\"color:#9aa1ab\">" + message + "</p></div></body>";

            const auto response = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                                  "Connection: close\r\nContent-Length: " + juce::String (html.getNumBytesAsUTF8())
                                  + "\r\n\r\n" + html;
            socket->write (response.toRawUTF8(), (int) response.getNumBytesAsUTF8());
            socket->close();
        };

        if (target.startsWith ("/favicon"))
        {
            socket->close();
            continue;
        }

        const int question = target.indexOfChar ('?');
        juce::StringPairArray params;

        if (question >= 0)
        {
            const auto query = target.substring (question + 1);
            juce::StringArray pairs;
            pairs.addTokens (query, "&", "");

            for (const auto& p : pairs)
            {
                const auto key = p.upToFirstOccurrenceOf ("=", false, false);
                const auto value = juce::URL::removeEscapeChars (p.fromFirstOccurrenceOf ("=", false, false));
                params.set (key, value);
            }
        }

        const auto error = params["error"];
        const auto code = params["code"];

        {
            const juce::ScopedLock sl (authLock);

            if (error.isNotEmpty())
                authError = error;
            else if (code.isNotEmpty())
                authCode = code;
        }

        if (error.isNotEmpty())
        {
            respond ("Sign-in cancelled", "You can close this tab and try again from BeatBridge.");
            break;
        }

        if (code.isNotEmpty())
        {
            respond ("BeatBridge is connected", "You can close this tab and go back to your DAW.");
            authCodeReceived.store (true);
            break;
        }

        respond ("BeatBridge", "Waiting for the Google sign-in to finish.");
    }
}

juce::String YouTubeClient::waitForAuthCode()
{
    for (int i = 0; i < 1800; ++i) // up to 180 s at 100 ms
    {
        if (authCodeReceived.load())
            break;

        {
            const juce::ScopedLock sl (authLock);

            if (authError.isNotEmpty())
                return "Google said: " + authError;
        }

        juce::Thread::sleep (100);
    }

    const juce::ScopedLock sl (authLock);

    if (authCode.isEmpty())
        return "Timed out waiting for the browser to come back.";

    return authCode;
}

//==============================================================================
juce::String YouTubeClient::signIn (int timeoutSeconds)
{
    if (! hasClientId())
        return "Add your Google OAuth Client ID in Settings first (docs/YOUTUBE-OAUTH-SETUP.md).";

    if (! startListener())
        return "Could not open a local port for the sign-in redirect.";

    const auto verifier = randomVerifier();
    const auto challenge = pkceChallenge (verifier);
    const auto redirect = "http://127.0.0.1:" + juce::String (listenerPort.load()) + "/";

    juce::StringPairArray query;
    query.set ("client_id", clientId);
    query.set ("redirect_uri", redirect);
    query.set ("response_type", "code");
    query.set ("scope", scope);
    query.set ("code_challenge", challenge);
    query.set ("code_challenge_method", "S256");
    query.set ("access_type", "offline");
    query.set ("prompt", "consent");
    query.set ("include_granted_scopes", "true");

    const auto authUrl = juce::String (authEndpoint) + "?" + formEncode (query);

    if (! juce::URL (authUrl).launchInDefaultBrowser())
    {
        stopListener();
        return "Could not open your browser. Open this URL manually:\n" + authUrl;
    }

    auto code = waitForAuthCode();
    stopListener();

    if (code.startsWith ("Google said:") || code.startsWith ("Timed out"))
        return code;

    juce::StringPairArray form;
    form.set ("grant_type", "authorization_code");
    form.set ("code", code);
    form.set ("client_id", clientId);
    form.set ("redirect_uri", redirect);
    form.set ("code_verifier", verifier);

    juce::StringPairArray headers;
    headers.set ("Content-Type", "application/x-www-form-urlencoded");

    auto reply = send ("POST", tokenEndpoint, formEncode (form), headers, 30000);

    if (! reply.ok())
        return "Token exchange failed (HTTP " + juce::String (reply.status) + "). "
             + reply.body.upToFirstOccurrenceOf ("\n", false, false);

    auto parsed = juce::JSON::parse (reply.body);
    auto* obj = parsed.getDynamicObject();

    if (obj == nullptr)
        return "Google returned something unexpected while exchanging the code.";

    accessToken = obj->getProperty ("access_token").toString();
    refreshToken = obj->getProperty ("refresh_token").toString();
    const auto expiresIn = (juce::int64) obj->getProperty ("expires_in").toString().getDoubleValue();

    if (accessToken.isEmpty())
        return "Google did not return an access token.";

    accessTokenExpiryMs = juce::Time::currentTimeMillis() + expiresIn * 1000 - 60000;

    if (refreshToken.isNotEmpty())
        credentials::saveToken (refreshKey, refreshToken);

    juce::String ignored;
    fetchChannelTitle (ignored);

    return {};
}

bool YouTubeClient::refreshAccessToken (juce::String& errorOut)
{
    if (refreshToken.isEmpty())
    {
        errorOut = "Not signed in to YouTube yet.";
        return false;
    }

    juce::StringPairArray form;
    form.set ("grant_type", "refresh_token");
    form.set ("refresh_token", refreshToken);
    form.set ("client_id", clientId);

    juce::StringPairArray headers;
    headers.set ("Content-Type", "application/x-www-form-urlencoded");

    auto reply = send ("POST", tokenEndpoint, formEncode (form), headers, 30000);

    if (! reply.ok())
    {
        errorOut = "Could not refresh the YouTube session (HTTP " + juce::String (reply.status) + "). Sign in again.";
        return false;
    }

    auto parsed = juce::JSON::parse (reply.body);
    auto* obj = parsed.getDynamicObject();

    if (obj == nullptr)
    {
        errorOut = "Unexpected token refresh response.";
        return false;
    }

    accessToken = obj->getProperty ("access_token").toString();
    const auto expiresIn = (juce::int64) obj->getProperty ("expires_in").toString().getDoubleValue();
    accessTokenExpiryMs = juce::Time::currentTimeMillis() + expiresIn * 1000 - 60000;

    const auto rotated = obj->getProperty ("refresh_token").toString();

    if (rotated.isNotEmpty() && rotated != refreshToken)
    {
        refreshToken = rotated;
        credentials::saveToken (refreshKey, refreshToken);
    }

    return accessToken.isNotEmpty();
}

bool YouTubeClient::ensureAccessToken (juce::String& errorOut)
{
    if (accessToken.isNotEmpty() && juce::Time::currentTimeMillis() < accessTokenExpiryMs)
        return true;

    return refreshAccessToken (errorOut);
}

bool YouTubeClient::fetchChannelTitle (juce::String& errorOut)
{
    juce::StringPairArray headers;
    headers.set ("Authorization", "Bearer " + accessToken);

    auto reply = send ("GET", juce::String (channelsEndpoint) + "?part=snippet&mine=true", {}, headers, 20000);

    if (! reply.ok())
    {
        errorOut = "Could not read your YouTube channel (HTTP " + juce::String (reply.status) + ").";
        return false;
    }

    auto parsed = juce::JSON::parse (reply.body);

    if (auto* obj = parsed.getDynamicObject())
    {
        if (auto* items = obj->getProperty ("items").getArray())
        {
            if (! items->isEmpty())
            {
                if (auto* first = items->getReference (0).getDynamicObject())
                {
                    if (auto* snippet = first->getProperty ("snippet").getDynamicObject())
                        channelTitle = snippet->getProperty ("title").toString();
                }
            }
        }
    }

    return channelTitle.isNotEmpty();
}

//==============================================================================
juce::String YouTubeClient::videoUrl (const juce::String& videoId)
{
    return "https://youtu.be/" + videoId;
}

juce::String YouTubeClient::makePkceVerifier()
{
    return randomVerifier();
}

juce::String YouTubeClient::makePkceChallenge (const juce::String& verifier)
{
    return pkceChallenge (verifier);
}

juce::String YouTubeClient::contentRange (juce::int64 offset, juce::int64 chunkLength, juce::int64 total)
{
    if (chunkLength <= 0 || total <= 0 || offset < 0 || offset >= total)
        return "bytes */" + juce::String (total);

    const auto last = juce::jmin (offset + chunkLength - 1, total - 1);
    return "bytes " + juce::String (offset) + "-" + juce::String (last) + "/" + juce::String (total);
}

juce::String YouTubeClient::harnessLoopbackRoundTrip (const juce::String& fakeCode, int timeoutMs)
{
    if (! startListener())
        return {};

    const int port = listenerPort.load();

    {
        juce::StreamingSocket client;

        if (client.connect ("127.0.0.1", port, 2000))
        {
            const auto request = "GET /?code=" + fakeCode + "&state=test HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
            client.write (request.toRawUTF8(), (int) request.getNumBytesAsUTF8());

            char buffer[2048] = {};
            client.waitUntilReady (true, 1500);
            client.read (buffer, (int) sizeof (buffer) - 1, false);
            client.close();
        }
    }

    for (int i = 0; i < timeoutMs / 20 && ! authCodeReceived.load(); ++i)
        juce::Thread::sleep (20);

    juce::String captured;
    {
        const juce::ScopedLock sl (authLock);
        captured = authCode;
    }

    stopListener();
    return captured;
}

juce::String YouTubeClient::upload (const juce::File& video,
                                    const juce::String& title,
                                    const juce::String& description,
                                    const juce::StringArray& tags,
                                    const juce::String& privacyStatus,
                                    std::function<void (double)> progress,
                                    juce::String& errorOut)
{
    errorOut.clear();

    if (! ensureAccessToken (errorOut))
        return {};

    if (! video.existsAsFile())
    {
        errorOut = "The rendered video is missing.";
        return {};
    }

    const auto totalSize = video.getSize();

    // 1) Initiate the resumable session.
    juce::DynamicObject::Ptr snippet (new juce::DynamicObject());
    snippet->setProperty ("title", title.substring (0, 100));
    snippet->setProperty ("description", description.substring (0, 4900));

    juce::Array<juce::var> tagArray;
    for (const auto& t : tags)
        if (t.isNotEmpty())
            tagArray.add (t);

    snippet->setProperty ("tags", tagArray);
    snippet->setProperty ("categoryId", "10"); // Music

    juce::DynamicObject::Ptr status (new juce::DynamicObject());
    status->setProperty ("privacyStatus", privacyStatus.isNotEmpty() ? privacyStatus : "public");
    status->setProperty ("selfDeclaredMadeForKids", false);

    juce::DynamicObject::Ptr body (new juce::DynamicObject());
    body->setProperty ("snippet", juce::var (snippet.get()));
    body->setProperty ("status", juce::var (status.get()));

    juce::StringPairArray headers;
    headers.set ("Authorization", "Bearer " + accessToken);
    headers.set ("Content-Type", "application/json; charset=UTF-8");
    headers.set ("X-Upload-Content-Type", "video/mp4");
    headers.set ("X-Upload-Content-Length", juce::String (totalSize));

    const auto initiateUrl = juce::String (uploadEndpoint) + "?uploadType=resumable&part=snippet,status";
    auto init = send ("POST", initiateUrl, juce::JSON::toString (juce::var (body.get())), headers, 60000);

    if (! init.ok())
    {
        errorOut = "YouTube refused the upload (HTTP " + juce::String (init.status) + "). "
                 + init.body.upToFirstOccurrenceOf ("\n", false, false).substring (0, 240);
        return {};
    }

    const auto sessionUrl = init.headers["Location"];

    if (sessionUrl.isEmpty())
    {
        errorOut = "YouTube did not return an upload session.";
        return {};
    }

    // 2) Chunked PUTs against the session URL.
    juce::FileInputStream in (video);

    if (! in.openedOk())
    {
        errorOut = "Could not read the rendered video.";
        return {};
    }

    const juce::int64 chunkSize = 16 * 1024 * 1024;
    juce::int64 offset = 0;

    while (offset < totalSize)
    {
        const juce::int64 thisChunk = juce::jmin (chunkSize, totalSize - offset);
        juce::MemoryBlock block ((size_t) thisChunk);

        in.setPosition (offset);
        in.read (block.getData(), (int) thisChunk);

        const auto contentRange = "bytes " + juce::String (offset) + "-"
                                + juce::String (offset + thisChunk - 1) + "/" + juce::String (totalSize);

        auto reply = sendChunk (sessionUrl, block, contentRange);

        if (reply.status == 308)
        {
            offset += thisChunk;

            if (progress != nullptr)
                progress ((double) offset / (double) totalSize);

            continue;
        }

        if (reply.ok())
        {
            if (progress != nullptr)
                progress (1.0);

            auto parsed = juce::JSON::parse (reply.body);

            if (auto* obj = parsed.getDynamicObject())
            {
                const auto id = obj->getProperty ("id").toString();

                if (id.isNotEmpty())
                    return id;
            }

            errorOut = "The upload finished but YouTube did not return a video id.";
            return {};
        }

        errorOut = "Upload failed at byte " + juce::String (offset) + " (HTTP "
                 + juce::String (reply.status) + "). "
                 + reply.body.upToFirstOccurrenceOf ("\n", false, false).substring (0, 240);
        return {};
    }

    errorOut = "The upload ended without a confirmation from YouTube.";
    return {};
}

} // namespace bb
