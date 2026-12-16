#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Apps installed on this computer, to show which version of each listed app is there.
// Best effort: Windows reads the Uninstall keys (what Apps > Installed apps lists), macOS reads
// the Info.plist of each app in /Applications and ~/Applications.
struct InstalledApp {
    QString name;     // DisplayName, or the bundle's name
    QString version;  // DisplayVersion, or CFBundleShortVersionString
};

namespace InstalledApps {

// Platform code: src/platform/InstalledApps_<platform>.cpp.
QList<InstalledApp> scan();

// Lower case, letters and digits only, without a trailing version as Inno Setup adds it:
// "Fav Dir", "favdir" and "FavDir version 1.2.0" all give "favdir".
QString normalize(const QString &name);

// The version of the first installed app whose name matches one of `names`, tried in order;
// empty when none matches.
QString findVersion(const QList<InstalledApp> &installed, const QStringList &names);

} // namespace InstalledApps
