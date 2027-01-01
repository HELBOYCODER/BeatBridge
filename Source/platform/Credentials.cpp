/*
    BeatBridge - platform/Credentials.cpp
    MIT license - see LICENSE.
*/

#include "platform/Credentials.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #include <wincred.h>
#elif JUCE_MAC || JUCE_LINUX
 #include <juce_events/juce_events.h>
#endif

namespace bb::credentials
{
namespace
{
bool runQuietly (const juce::StringArray& command);

constexpr const char* keyPrefix = "BeatBridge/";

juce::String targetName (const juce::String& service)
{
    return juce::String (keyPrefix) + service;
}

#if ! JUCE_WINDOWS && ! JUCE_MAC
juce::File linuxTokenFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("BeatBridge");
    dir.createDirectory();
    return dir.getChildFile ("tokens.dat");
}

juce::StringPairArray readLinuxTokens()
{
    juce::StringPairArray map;
    const auto f = linuxTokenFile();

    if (! f.existsAsFile())
        return map;

    for (const auto& line : juce::StringArray::fromLines (f.loadFileAsString()))
    {
        const auto key = line.upToFirstOccurrenceOf ("=", false, false).trim();
        const auto value = line.fromFirstOccurrenceOf ("=", false, false).trim();

        if (key.isNotEmpty())
            map.set (key, value);
    }

    return map;
}

void writeLinuxTokens (const juce::StringPairArray& map)
{
    juce::String text;

    for (int i = 0; i < map.size(); ++i)
        text << map.getAllKeys()[i] << "=" << map.getAllValues()[i] << "\n";

    const auto f = linuxTokenFile();
    f.replaceWithText (text);

    // Best effort 0600 so only this user can read the token file.
    runQuietly ({ "chmod", "600", f.getFullPathName() });
}
#endif

bool runQuietly (const juce::StringArray& command)
{
   #if JUCE_MAC || JUCE_LINUX
    juce::ChildProcess p;

    if (! p.start (command, 0))
        return false;

    p.waitForProcessToFinish (5000);
    return p.getExitCode() == 0;
   #else
    juce::ignoreUnused (command);
    return false;
   #endif
}

juce::String runAndCapture (const juce::StringArray& command)
{
   #if JUCE_MAC || JUCE_LINUX
    juce::ChildProcess p;

    if (! p.start (command, juce::ChildProcess::wantStdOut))
        return {};

    auto out = p.readAllProcessOutput().trim();
    p.waitForProcessToFinish (5000);
    return out;
   #else
    juce::ignoreUnused (command);
    return {};
   #endif
}
} // namespace

juce::String describeStorage()
{
   #if JUCE_WINDOWS
    return "Windows Credential Manager";
   #elif JUCE_MAC
    return "macOS Keychain";
   #else
    return "a file in your app data folder, readable only by you";
   #endif
}

bool saveToken (const juce::String& service, const juce::String& token)
{
    const auto target = targetName (service);

   #if JUCE_WINDOWS
    std::wstring targetW = target.toWideCharPointer();
    std::wstring userW = L"BeatBridge";
    const auto utf8 = token.toRawUTF8();

    CREDENTIALW cred {};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR> (targetW.c_str());
    cred.UserName = const_cast<LPWSTR> (userW.c_str());
    cred.CredentialBlobSize = (DWORD) token.getNumBytesAsUTF8();
    cred.CredentialBlob = (LPBYTE) utf8;
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;

    return CredWriteW (&cred, 0) == TRUE;

   #elif JUCE_MAC
    runQuietly ({ "/usr/bin/security", "delete-generic-password", "-a", "BeatBridge", "-s", target });
    return runQuietly ({ "/usr/bin/security", "add-generic-password", "-a", "BeatBridge", "-s", target,
                         "-w", token, "-U" });

   #else
    // Linux: a per-user file with owner-only permissions is the portable option
    // (libsecret needs a keyring prompt and a desktop session).
    auto map = readLinuxTokens();
    map.set (target, juce::Base64::toBase64 (token));
    writeLinuxTokens (map);
    return true;
   #endif
}

juce::String loadToken (const juce::String& service)
{
    const auto target = targetName (service);

   #if JUCE_WINDOWS
    std::wstring targetW = target.toWideCharPointer();
    PCREDENTIALW cred = nullptr;

    if (CredReadW (targetW.c_str(), CRED_TYPE_GENERIC, 0, &cred) != TRUE || cred == nullptr)
        return {};

    const juce::String result = juce::String::fromUTF8 ((const char*) cred->CredentialBlob,
                                                        (int) cred->CredentialBlobSize);
    CredFree (cred);
    return result;

   #elif JUCE_MAC
    auto out = runAndCapture ({ "/usr/bin/security", "find-generic-password", "-a", "BeatBridge", "-s", target, "-w" });
    return out;

   #else
    auto map = readLinuxTokens();
    const auto b64 = map[target];

    if (b64.isEmpty())
        return {};

    juce::MemoryOutputStream decoded;
    juce::Base64::convertFromBase64 (decoded, b64);
    return decoded.toString();
   #endif
}

bool removeToken (const juce::String& service)
{
    const auto target = targetName (service);

   #if JUCE_WINDOWS
    std::wstring targetW = target.toWideCharPointer();
    return CredDeleteW (targetW.c_str(), CRED_TYPE_GENERIC, 0) == TRUE;

   #elif JUCE_MAC
    return runQuietly ({ "/usr/bin/security", "delete-generic-password", "-a", "BeatBridge", "-s", target });

   #else
    auto map = readLinuxTokens();
    map.remove (juce::StringRef (target));
    writeLinuxTokens (map);
    return true;
   #endif
}

} // namespace bb::credentials
