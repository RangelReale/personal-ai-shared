#include "core/InstalledApps.h"

#include <QSettings>

namespace {

void readUninstallKey(const QString &root, QSettings::Format format, QList<InstalledApp> &out)
{
    QSettings key(root + QStringLiteral("\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),
                  format);
    for (const QString &group : key.childGroups()) {
        key.beginGroup(group);
        const QString name = key.value(QStringLiteral("DisplayName")).toString();
        const QString version = key.value(QStringLiteral("DisplayVersion")).toString();
        key.endGroup();
        if (!name.isEmpty())
            out.append({name, version});
    }
}

} // namespace

namespace InstalledApps {

QList<InstalledApp> scan()
{
    QList<InstalledApp> apps;
    // CPack's NSIS setups register under HKLM; per-user installers under HKCU. 32-bit setups
    // land in the WOW6432Node view.
    readUninstallKey(QStringLiteral("HKEY_LOCAL_MACHINE"), QSettings::Registry64Format, apps);
    readUninstallKey(QStringLiteral("HKEY_LOCAL_MACHINE"), QSettings::Registry32Format, apps);
    readUninstallKey(QStringLiteral("HKEY_CURRENT_USER"), QSettings::NativeFormat, apps);
    return apps;
}

} // namespace InstalledApps
