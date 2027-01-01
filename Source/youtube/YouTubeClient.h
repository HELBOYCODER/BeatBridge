/*
    BeatBridge — youtube/YouTubeClient.h

    YouTube Data API v3 with the OAuth 2.0 *installed app* flow:
      • sign-in happens in the user's own browser,
      • the code comes back to http://127.0.0.1:<random port>/,
      • the exchange uses PKCE (S256) so no client secret is needed or shipped,
      • the refresh token lives in the OS credential store,
      • uploads use videos.insert with uploadType=resumable and chunked PUTs.

    No client ID is compiled in: the user creates their own Google Cloud OAuth
    client (free) and pastes the ID into Settings — see docs/YOUTUBE-OAUTH-SETUP.md.

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_core/juce_core.h>

#include <functional>

namespace bb
{

class YouTubeClient : private juce::Thread
{
public:
    YouTubeClient();
    ~YouTubeClient() override;

    void setClientId (const juce::String& id);
    juce::String getClientId() const;

    bool hasClientId() const;

    /** True once a refresh token is available (and exchangeable). */
    bool isSignedIn() const;

    juce::String getChannelTitle() const;

    /** Blocking sign-in: opens the browser and waits for the loopback redirect.
        Returns an empty string on success, or a human readable error. */
    juce::String signIn (int timeoutSeconds = 180);

    void signOut();

    /** Ensures a valid access token, refreshing it when needed. */
    bool ensureAccessToken (juce::String& errorOut);

    /** Uploads an MP4. Returns the video id, or an empty string with errorOut set. */
    juce::String upload (const juce::File& video,
                         const juce::String& title,
                         const juce::String& description,
                         const juce::StringArray& tags,
                         const juce::String& privacyStatus,
                         std::function<void (double)> progress,
                         juce::String& errorOut);

    /** URL of an uploaded video. */
    static juce::String videoUrl (const juce::String& videoId);

    //==============================================================================
    // Test hooks (used by tests/JuceTests.cpp). They exercise the same code the
    // sign-in flow uses, without touching Google.
    static juce::String makePkceVerifier();
    static juce::String makePkceChallenge (const juce::String& verifier);
    static juce::String contentRange (juce::int64 offset, juce::int64 chunkLength, juce::int64 total);

    /** Starts the loopback listener, feeds it one fake redirect, returns the code
        it captured (empty when nothing arrived in time). */
    juce::String harnessLoopbackRoundTrip (const juce::String& fakeCode, int timeoutMs = 5000);

private:
    void run() override;

    // Loopback listener -------------------------------------------------------
    bool startListener();
    void stopListener();
    juce::String waitForAuthCode();

    // HTTP --------------------------------------------------------------------
    struct Reply
    {
        int status = 0;
        juce::String body;
        juce::StringPairArray headers;
        bool ok() const noexcept { return status >= 200 && status < 300; }
    };

    Reply send (const juce::String& method,
                const juce::String& url,
                const juce::String& body,
                const juce::StringPairArray& headers,
                int timeoutMs = 30000);

    Reply sendChunk (const juce::String& url,
                     const juce::MemoryBlock& chunk,
                     const juce::String& contentRange,
                     int timeoutMs = 300000);

    bool refreshAccessToken (juce::String& errorOut);
    bool fetchChannelTitle (juce::String& errorOut);

    juce::String clientId;
    juce::String accessToken, refreshToken, channelTitle;
    juce::int64 accessTokenExpiryMs = 0;

    // Auth loopback state
    juce::StreamingSocket listener;
    std::atomic<int> listenerPort { 0 };
    std::atomic<bool> authCodeReceived { false };
    std::atomic<bool> listenerShouldStop { false };
    juce::String authCode, authError;
    juce::CriticalSection authLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YouTubeClient)
};

} // namespace bb
