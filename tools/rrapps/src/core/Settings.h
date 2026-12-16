#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

class QSettings;

// What rrapps remembers, in QSettings (the registry on Windows, a plist on macOS). Tokens are
// not here: they live in SecretStore.
struct Settings {
    QStringList owners{QStringLiteral("RangelReale"), QStringLiteral("rrgmc")};
    bool useGhCli = true;          // fall back to `gh auth token` when no token is stored
    bool includeArchived = false;
    int refreshMinutes = 60;
    bool notify = true;            // a tray notification for each new version, once
    QMap<QString, QString> installedNames;  // AppEntry::id() -> installed app name to match
    QStringList notified;          // "<id>@<version>" already notified
    QStringList cloneRoots;        // folders scanned for git clones, scanned again on a rescan
    QMap<QString, QStringList> clones;  // "owner/repo" (lower case) -> folders it is cloned in

    // RRAPPS_SETTINGS_FILE points at an .ini file instead, for trial runs and tests.
    static std::unique_ptr<QSettings> open();
    static Settings load();
    void save() const;
};

namespace Tokens {

// The SecretStore key of an owner's token.
QString ownerKey(const QString &owner);

// The GitHub CLI's token (`gh auth token`), or empty when gh is missing or signed out.
QString ghCliToken();

// The token for an owner: its own, else the GitHub CLI's when allowed.
// Reads each source at most once.
std::function<QString(const QString &owner)> resolver(const Settings &settings);

} // namespace Tokens
