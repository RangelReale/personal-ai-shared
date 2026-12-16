#include "InstalledApps.h"

#include <QRegularExpression>

namespace InstalledApps {

QString normalize(const QString &name)
{
    static const QRegularExpression version(
        QStringLiteral(R"(\s+(?:version\s+)?v?\d+(?:\.\d+)+\S*\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    const QString stripped = QString(name).remove(version);
    QString out;
    out.reserve(stripped.size());
    for (const QChar c : stripped) {
        if (c.isLetterOrNumber())
            out.append(c.toLower());
    }
    return out;
}

QString findVersion(const QList<InstalledApp> &installed, const QStringList &names)
{
    for (const QString &name : names) {
        const QString wanted = normalize(name);
        if (wanted.isEmpty())
            continue;
        for (const InstalledApp &app : installed) {
            if (normalize(app.name) == wanted && !app.version.isEmpty())
                return app.version;
        }
    }
    return {};
}

} // namespace InstalledApps
