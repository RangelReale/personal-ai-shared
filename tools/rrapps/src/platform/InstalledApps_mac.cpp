#include "core/InstalledApps.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace InstalledApps {

QList<InstalledApp> scan()
{
    QList<InstalledApp> apps;
    const QStringList folders{QStringLiteral("/Applications"),
                              QDir::homePath() + QStringLiteral("/Applications")};
    for (const QString &folder : folders) {
        const QFileInfoList bundles = QDir(folder).entryInfoList({QStringLiteral("*.app")},
                                                                  QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &bundle : bundles) {
            // On macOS QSettings reads a property list file in its native format.
            const QSettings plist(bundle.filePath() + QStringLiteral("/Contents/Info.plist"),
                                  QSettings::NativeFormat);
            const QString version = plist.value(QStringLiteral("CFBundleShortVersionString")).toString();
            if (version.isEmpty())
                continue;
            // CMake's bundles name themselves after the target; the folder name is what Finder
            // shows. List both, so either matches.
            apps.append(InstalledApp{bundle.completeBaseName(), version});
            const QString bundleName = plist.value(QStringLiteral("CFBundleName")).toString();
            if (!bundleName.isEmpty() && bundleName != bundle.completeBaseName())
                apps.append(InstalledApp{bundleName, version});
        }
    }
    return apps;
}

} // namespace InstalledApps
