#include "IconRules.h"

#include "InstalledApps.h"

#include <QRegularExpression>

namespace IconRules {

namespace {

// The pixel size a path states: name-256.png, icon_128.png, mipmap-xxxhdpi; -1 if none.
int statedSize(const QString &dir, const QString &base)
{
    static const QRegularExpression suffix(QStringLiteral(R"([-_@](\d{2,4})(?:x\d{2,4})?$)"));
    const QRegularExpressionMatch m = suffix.match(base);
    if (m.hasMatch())
        return m.captured(1).toInt();
    static const QList<std::pair<QString, int>> densities{
        {QStringLiteral("mipmap-xxxhdpi"), 192}, {QStringLiteral("mipmap-xxhdpi"), 144},
        {QStringLiteral("mipmap-xhdpi"), 96},    {QStringLiteral("mipmap-hdpi"), 72},
        {QStringLiteral("mipmap-mdpi"), 48}};
    for (const auto &[folder, size] : densities) {
        if (dir.endsWith(folder))
            return size;
    }
    return -1;
}

// The name without its size suffix: pianomachine-256 -> pianomachine.
QString stem(const QString &base)
{
    static const QRegularExpression suffix(QStringLiteral(R"([-_@]\d{2,4}(?:x\d{2,4})?$)"));
    return QString(base).remove(suffix);
}

} // namespace

int score(const QString &path, const QString &appName, const QString &repo)
{
    const QString lower = path.toLower();
    const bool png = lower.endsWith(QLatin1String(".png"));
    const bool ico = lower.endsWith(QLatin1String(".ico"));
    if (!png && !ico)
        return -1;

    static const QRegularExpression excluded(QStringLiteral(
        R"((^|/)(tests?|testdata|fixtures?|screenshots?|node_modules|vendor|third[-_]?party|)"
        R"(\.github|drawable[^/]*|build/intermediates)(/|$)|)"
        R"(tray|mono|foreground|background|badge|splash|screenshot|banner|favicon|[-_]bar\b|stream)"));
    if (excluded.match(lower).hasMatch())
        return -1;

    const qsizetype slash = lower.lastIndexOf(QLatin1Char('/'));
    const QString dir = slash < 0 ? QString() : lower.left(slash);
    const QString file = lower.mid(slash + 1);
    const QString base = file.left(file.lastIndexOf(QLatin1Char('.')));
    const QString name = InstalledApps::normalize(stem(base));
    const QString app = InstalledApps::normalize(appName);
    const QString repoName = InstalledApps::normalize(repo);

    int s = 0;
    if (!app.isEmpty() && name == app)
        s += 100;
    else if (!repoName.isEmpty() && name == repoName)
        s += 90;
    else if (name == QLatin1String("icon") || name == QLatin1String("appicon"))
        s += 60;
    else if (name == QLatin1String("app"))
        s += 55;
    else if (name == QLatin1String("iclauncher"))
        s += 50;
    else if (name == QLatin1String("logo"))
        s += 40;
    else
        return -1;

    // Folders that hold icons, and folders named after the app.
    const QStringList parts = dir.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    static const QStringList iconFolders{QStringLiteral("icon"), QStringLiteral("icons"),
                                         QStringLiteral("resources"), QStringLiteral("assets"),
                                         QStringLiteral("res"), QStringLiteral("images")};
    for (const QString &part : parts) {
        if (iconFolders.contains(part) || part.startsWith(QLatin1String("mipmap-")))
            s += 5;
        const QString folder = InstalledApps::normalize(part);
        if (!app.isEmpty() && folder == app)
            s += 20;
    }
    s -= 2 * int(parts.size());

    const int size = statedSize(dir, base);
    if (size >= 128 && size <= 512)
        s += 25 + (size == 256 ? 2 : size > 256 ? 1 : 0);  // 256: sharp and still small
    else if (size >= 64 && size < 128)
        s += 15;
    else if (size > 512)
        s += 10;
    else if (size < 0)
        s += ico ? 20 : 8;  // an .ico holds every size
    return s;
}

QString pick(const QStringList &paths, const QString &appName, const QString &repo)
{
    QString best;
    int bestScore = -1;
    for (const QString &path : paths) {
        const int s = score(path, appName, repo);
        // Ties go to the shorter path, then to the first in alphabetical order.
        if (s > bestScore || (s == bestScore && s >= 0
                              && (path.size() < best.size()
                                  || (path.size() == best.size() && path < best)))) {
            best = path;
            bestScore = s;
        }
    }
    return bestScore >= 0 ? best : QString();
}

} // namespace IconRules
