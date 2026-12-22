#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <functional>
#include <memory>

/** Fragt beim Öffnen höchstens einmal am Tag bei GitHub nach der neuesten Version.
    Liest nur die öffentliche Release-Seite, sendet keine Nutzerdaten und installiert nichts.
    Alle öffentlichen Methoden nur vom Message-Thread aufrufen. */
class UpdateChecker final : private juce::Thread,
                            private juce::AsyncUpdater
{
public:
    UpdateChecker();
    ~UpdateChecker() override;

    std::function<void()> onChange;

    void checkIfDue();

    bool isEnabled() const;
    void setEnabled (bool shouldCheck);

    bool shouldShowBanner() const;   ///< neue Version da und noch nicht weggeklickt
    void dismissBanner();
    juce::String getLatestVersion() const;

    static juce::URL getDownloadPage();
    static juce::String cleanVersion (const juce::String& tag);               ///< "v1.2.0" -> "1.2.0", ungültig -> leer
    static int compareVersions (const juce::String& a, const juce::String& b); ///< < 0: a ist älter als b

private:
    void run() override;
    void handleAsyncUpdate() override;
    void store (const juce::String& key, const juce::var& value);

    mutable juce::PropertiesFile settings;   // gilt für alle FL-Projekte dieses Benutzers

    juce::CriticalSection lock;
    std::shared_ptr<juce::WebInputStream> stream;
    juce::String result;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
};
