#include "fetch.h"
#include "log.h"
#include "shared/update_check.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QStringList>

namespace shared::update_check {

namespace {

// The version that a level 2 heading names: "## [1.2.0] - 2026-01-31", "## v1.2.0 (2026-01-31)".
std::optional<Release> parseHeading(const QString& line) {
    static const QRegularExpression heading(
        QStringLiteral("^##[ \\t]+\\[?([^\\s\\]]+)\\]?(.*)$"));
    static const QRegularExpression date(QStringLiteral("\\b(\\d{4}-\\d{2}-\\d{2})\\b"));
    const auto match = heading.match(line);
    if (!match.hasMatch() || !isValidVersion(match.captured(1))) {
        return std::nullopt;
    }
    Release release;
    release.version = match.captured(1);
    if (release.version.startsWith(u'v') || release.version.startsWith(u'V')) {
        release.version.remove(0, 1);
    }
    release.date =
        QDate::fromString(date.match(match.captured(2)).captured(1), Qt::ISODate);
    return release;
}

// "[1.2.0]: https://...", which Keep a Changelog has at its end, for the headings.
bool isVersionLink(const QString& line) {
    static const QRegularExpression link(QStringLiteral("^\\[([^\\]]+)\\]:\\s"));
    const auto match = link.match(line);
    return match.hasMatch() &&
           (isValidVersion(match.captured(1)) ||
            match.captured(1).compare(u"unreleased", Qt::CaseInsensitive) == 0);
}

}  // namespace

QList<Release> parseChangelog(const QByteArray& markdown) {
    QString text = QString::fromUtf8(markdown);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));

    QList<Release> releases;
    QStringList notes;
    bool inRelease = false;
    QString fence;  // of the code block that a line is in; empty outside
    const auto close = [&] {
        if (inRelease) {
            releases.last().notes = notes.join(u'\n').trimmed();
        }
        inRelease = false;
        notes.clear();
    };
    static const QRegularExpression fenceMark(QStringLiteral("^\\s*(`{3,}|~{3,})(.*)$"));
    static const QRegularExpression section(QStringLiteral("^##?[ \\t]"));
    const QStringList lines = text.split(u'\n');
    for (const QString& line : lines) {
        if (const auto mark = fenceMark.match(line); mark.hasMatch()) {
            const QString found = mark.captured(1);
            if (fence.isEmpty()) {
                if (!found.startsWith(u'`') || !mark.captured(2).contains(u'`')) {
                    fence = found;  // else code within a line: ```like this```
                }
            } else if (found.startsWith(fence) && mark.captured(2).trimmed().isEmpty()) {
                fence.clear();
            }
        } else if (fence.isEmpty() && section.match(line).hasMatch()) {
            close();
            if (const auto release = parseHeading(line)) {
                releases.append(*release);
                inRelease = true;
            }
            continue;
        } else if (fence.isEmpty() && isVersionLink(line)) {
            continue;
        }
        notes.append(line);
    }
    close();
    return releases;
}

QList<Release> releasesSince(const QList<Release>& changelog, QStringView currentVersion,
                             const Update& update) {
    QList<Release> since;
    bool hasUpdate = false;
    for (const Release& release : changelog) {
        const auto toCurrent = compareVersions(release.version, currentVersion);
        const auto toUpdate = compareVersions(release.version, update.version);
        if (!toCurrent || !toUpdate || *toCurrent <= 0 || *toUpdate > 0) {
            continue;
        }
        hasUpdate = hasUpdate || *toUpdate == 0;
        since.append(release);
    }
    if (!hasUpdate && !update.notes.trimmed().isEmpty()) {
        since.prepend({update.version, update.published.toUTC().date(), update.notes.trimmed()});
    }
    return since;
}

QUrl changelogUrl(QStringView owner, QStringView repo) {
    return QUrl(QStringLiteral("https://raw.githubusercontent.com/%1/%2/HEAD/CHANGELOG.md")
                    .arg(owner, repo));
}

Changelog::Changelog(Options options, QObject* parent)
    : QObject(parent), m_options(std::move(options)) {
    m_network = m_options.network ? m_options.network : new QNetworkAccessManager(this);
}

Changelog::~Changelog() { drop(m_reply, this); }

bool Changelog::isRunning() const { return m_reply != nullptr; }

void Changelog::fetch() {
    if (m_reply) {
        qCInfo(lcUpdateCheck) << "the changelog is already being fetched";
        return;
    }
    QNetworkReply* reply =
        get(m_network, m_options.url,
            QStringLiteral("%1/%2").arg(m_options.appName, m_options.currentVersion),
            m_options.timeout, m_options.maxSize);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onReplyFinished(reply); });
}

void Changelog::onReplyFinished(QNetworkReply* reply) {
    reply->deleteLater();
    m_reply = nullptr;

    QString error;
    QList<Release> releases;
    if (const auto body = readBody(reply, m_options.maxSize, &error)) {
        releases = parseChangelog(*body);
        if (releases.isEmpty()) {
            error = QStringLiteral("no versions in it");
        }
    }
    if (!error.isEmpty()) {
        qCWarning(lcUpdateCheck).noquote()
            << "changelog not read:" << m_options.url.toDisplayString() << error;
    }
    emit finished(releases, error);
}

}  // namespace shared::update_check
