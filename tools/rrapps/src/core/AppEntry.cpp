#include "AppEntry.h"

namespace uc = shared::update_check;

QString AppEntry::id() const
{
    QString id = owner + QLatin1Char('/') + repo;
    if (!stream.isEmpty())
        id += QLatin1Char('#') + stream;
    return id;
}

QString AppEntry::source() const
{
    QString text = owner + QLatin1Char('/') + repo;
    if (!stream.isEmpty())
        text += QStringLiteral(" · ") + stream;
    return text;
}

QStringList AppEntry::platforms() const
{
    static const QList<std::pair<QString, QString>> known{
        {QStringLiteral("windows"), QStringLiteral("Windows")},
        {QStringLiteral("macos"), QStringLiteral("macOS")},
        {QStringLiteral("linux"), QStringLiteral("Linux")},
        {QStringLiteral("android"), QStringLiteral("Android")},
        {QStringLiteral("ios"), QStringLiteral("iOS")}};
    QStringList found;
    QStringList others;
    for (const auto &[key, asset] : manifest.assets) {
        Q_UNUSED(asset);
        const QString os = key.section(QLatin1Char('-'), 0, 0);
        bool isKnown = false;
        for (const auto &[prefix, name] : known)
            isKnown = isKnown || prefix == os;
        if (!isKnown && !others.contains(key))
            others << key;
    }
    for (const auto &[prefix, name] : known) {
        for (const auto &[key, asset] : manifest.assets) {
            Q_UNUSED(asset);
            if (key.section(QLatin1Char('-'), 0, 0) == prefix) {
                found << name;
                break;
            }
        }
    }
    return found + others;
}

AppEntry::Status AppEntry::status() const
{
    if (!updateCheck)
        return Status::NoUpdateCheck;
    if (installedVersion.isEmpty())
        return asset ? Status::NotInstalled : Status::NoAsset;
    const std::optional<int> cmp = uc::compareVersions(manifest.version, installedVersion);
    if (cmp && *cmp > 0)
        return asset ? Status::UpdateAvailable : Status::NoAsset;
    return Status::Installed;
}
