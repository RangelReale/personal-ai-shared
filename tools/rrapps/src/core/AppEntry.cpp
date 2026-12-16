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

AppEntry::Status AppEntry::status() const
{
    if (installedVersion.isEmpty())
        return asset ? Status::NotInstalled : Status::NoAsset;
    const std::optional<int> cmp = uc::compareVersions(manifest.version, installedVersion);
    if (cmp && *cmp > 0)
        return asset ? Status::UpdateAvailable : Status::NoAsset;
    return Status::Installed;
}
