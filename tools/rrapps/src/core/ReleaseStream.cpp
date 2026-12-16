#include "ReleaseStream.h"

#include <QRegularExpression>

namespace ReleaseStream {

std::optional<Tag> parseTag(const QString &tag)
{
    static const QRegularExpression re(
        QStringLiteral(R"(^(?:(.+)/)?[vV](\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?)$)"));
    const QRegularExpressionMatch m = re.match(tag);
    if (!m.hasMatch())
        return std::nullopt;
    return Tag{m.captured(1), m.captured(2)};
}

QString displayName(const QString &repo, const QString &stream, const QStringList &assetNames)
{
    if (!stream.isEmpty())
        return stream.section(QLatin1Char('/'), -1);
    static const QRegularExpression re(QStringLiteral(R"(^(.+?)[-_]v?\d+\.\d+\.\d+)"));
    QString common;
    for (const QString &name : assetNames) {
        const QRegularExpressionMatch m = re.match(name);
        if (!m.hasMatch())
            return repo;
        if (common.isEmpty())
            common = m.captured(1);
        else if (common != m.captured(1))
            return repo;
    }
    return common.isEmpty() ? repo : common;
}

} // namespace ReleaseStream
