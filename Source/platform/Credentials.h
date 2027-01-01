/*
    BeatBridge — platform/Credentials.h
    The OAuth refresh token never goes into a config file.
      Windows : Credential Manager (CredWrite/CredRead)
      macOS   : Keychain (via the `security` CLI)
      Linux   : libsecret (`secret-tool`) when present, else a 0600 file the user is told about

    MIT license — see LICENSE.
*/

#pragma once

#include <juce_core/juce_core.h>

namespace bb::credentials
{
/** Stores (or replaces) the token for a service key such as "youtube-refresh". */
bool saveToken (const juce::String& service, const juce::String& token);

/** Empty when nothing is stored. */
juce::String loadToken (const juce::String& service);

bool removeToken (const juce::String& service);

/** Where the value is kept, for the Settings screen ("Windows Credential Manager"). */
juce::String describeStorage();
} // namespace bb::credentials
