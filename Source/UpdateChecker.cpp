#include "UpdateChecker.h"

namespace
{
    const char* const releaseApi  = "https://api.github.com/repos/pocketdigits/fl-video-sync/releases/latest";
    const char* const releasePage = "https://github.com/pocketdigits/fl-video-sync/releases/latest";
    constexpr juce::int64 checkIntervalMs = 24 * 60 * 60 * 1000;

    juce::PropertiesFile::Options getOptions()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "FL Video Sync";
        o.folderName = "FL Video Sync";
        o.filenameSuffix = "settings";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = -1;   // wird in store() gespeichert
        return o;
    }
}

UpdateChecker::UpdateChecker() : juce::Thread ("FL Video Sync Update"), settings (getOptions()) {}

UpdateChecker::~UpdateChecker()
{
    signalThreadShouldExit();
    {
        const juce::ScopedLock sl (lock);
        if (stream != nullptr)
            stream->cancel();   // laufende Verbindung sofort abbrechen
    }
    stopThread (8000);
    cancelPendingUpdate();
}

juce::URL UpdateChecker::getDownloadPage()            { return juce::URL (releasePage); }
bool UpdateChecker::isEnabled() const                 { return settings.getBoolValue ("checkForUpdates", true); }
juce::String UpdateChecker::getLatestVersion() const  { return settings.getValue ("latestVersion"); }

void UpdateChecker::store (const juce::String& key, const juce::var& value)
{
    settings.reload();   // eine andere Plugin-Instanz kann inzwischen gespeichert haben
    settings.setValue (key, value);
    settings.save();
}

void UpdateChecker::setEnabled (bool shouldCheck)
{
    store ("checkForUpdates", shouldCheck);
    checkIfDue();
    if (onChange) onChange();
}

bool UpdateChecker::shouldShowBanner() const
{
    const auto latest = getLatestVersion();
    return isEnabled() && latest.isNotEmpty()
        && compareVersions (JucePlugin_VersionString, latest) < 0
        && settings.getValue ("dismissedVersion") != latest;
}

void UpdateChecker::dismissBanner()
{
    store ("dismissedVersion", getLatestVersion());
    if (onChange) onChange();
}

juce::String UpdateChecker::cleanVersion (const juce::String& tag)
{
    auto v = tag.trim();
    if (v.startsWithIgnoreCase ("v"))
        v = v.substring (1);

    const bool valid = v.isNotEmpty() && v.length() <= 20 && v.containsOnly ("0123456789.")
                    && juce::CharacterFunctions::isDigit (v[0]);
    return valid ? v : juce::String();
}

int UpdateChecker::compareVersions (const juce::String& a, const juce::String& b)
{
    const auto x = juce::StringArray::fromTokens (a, ".", {});
    const auto y = juce::StringArray::fromTokens (b, ".", {});

    for (int i = 0; i < juce::jmax (x.size(), y.size()); ++i)
        if (const int d = x[i].getIntValue() - y[i].getIntValue())   // fehlende Stellen zählen als 0
            return d;

    return 0;
}

void UpdateChecker::checkIfDue()
{
    const auto elapsed = juce::Time::currentTimeMillis() - settings.getValue ("lastCheck").getLargeIntValue();

    if (isEnabled() && ! isThreadRunning() && (elapsed < 0 || elapsed >= checkIntervalMs))
        startThread (juce::Thread::Priority::low);
}

void UpdateChecker::run()
{
    auto s = std::make_shared<juce::WebInputStream> (juce::URL (releaseApi), false);
    s->withExtraHeaders ("User-Agent: FLVideoSync\r\nAccept: application/vnd.github+json");
    s->withConnectionTimeout (6000);

    {
        const juce::ScopedLock sl (lock);
        if (threadShouldExit())
            return;
        stream = s;
    }

    juce::String version;
    if (s->connect (nullptr) && s->getStatusCode() == 200)
    {
        juce::MemoryOutputStream body;
        body.writeFromInputStream (*s, 512 * 1024);
        version = cleanVersion (juce::JSON::parse (body.toUTF8()).getProperty ("tag_name", {}).toString());
    }

    {
        const juce::ScopedLock sl (lock);
        stream.reset();
        result = version;
    }

    if (version.isNotEmpty() && ! threadShouldExit())
        triggerAsyncUpdate();
}

void UpdateChecker::handleAsyncUpdate()
{
    juce::String version;
    {
        const juce::ScopedLock sl (lock);
        version = result;
    }

    store ("latestVersion", version);
    store ("lastCheck", juce::String (juce::Time::currentTimeMillis()));
    if (onChange) onChange();
}
