#include "Discovery.h"

#include "GitHub.h"
#include "ReleaseStream.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSet>

#include <algorithm>

namespace uc = shared::update_check;

namespace {

constexpr qint64 MaxManifestSize = 1024 * 1024;

QJsonArray nodes(const QJsonObject &object, const QString &field)
{
    return object.value(field).toObject().value(QStringLiteral("nodes")).toArray();
}

} // namespace

QString Discovery::query()
{
    // 50 repositories with their 20 newest releases, the personal-rules file and the latest
    // release's files cost a few dozen points of the 5000 an hour.
    return QStringLiteral(
        "query($login:String!,$cursor:String){"
        "repositoryOwner(login:$login){"
        "repositories(first:50,after:$cursor,ownerAffiliations:[OWNER],"
        "orderBy:{field:PUSHED_AT,direction:DESC}){"
        "totalCount pageInfo{hasNextPage endCursor}"
        "nodes{name isPrivate isArchived url description defaultBranchRef{name} "
        "rules:object(expression:\"HEAD:.github/personal-rules.yml\"){...on Blob{text}} "
        "latestRelease{tagName publishedAt url "
        "files:releaseAssets(first:30){nodes{name url size}}} "
        "releases(first:20,orderBy:{field:CREATED_AT,direction:DESC}){"
        "nodes{tagName isDraft isPrerelease "
        "releaseAssets(first:1,name:\"update.json\"){nodes{url}}}}}}}}");
}

QString Discovery::stageOf(const QString &rules)
{
    static const QRegularExpression stage(QStringLiteral(R"(^stage:\s*([A-Za-z-]+))"),
                                          QRegularExpression::MultilineOption);
    return stage.match(rules).captured(1).toLower();
}

QString Discovery::platformOf(const QString &fileName)
{
    const QString f = fileName.toLower();
    if (f.endsWith(QLatin1String(".apk")) || f.endsWith(QLatin1String(".aab")))
        return QStringLiteral("android");
    if (f.endsWith(QLatin1String(".ipa")))
        return QStringLiteral("ios");
    if (f.endsWith(QLatin1String(".exe")) || f.endsWith(QLatin1String(".msi")))
        return QStringLiteral("windows-x86_64");
    if (f.endsWith(QLatin1String(".dmg")) || f.endsWith(QLatin1String(".pkg")))
        return QStringLiteral("macos");
    if (f.endsWith(QLatin1String(".deb")) || f.endsWith(QLatin1String(".rpm"))
        || f.endsWith(QLatin1String(".appimage")))
        return QStringLiteral("linux");
    return {};
}

Discovery::Page Discovery::parsePage(const QJsonObject &data, const QString &owner,
                                     bool includeArchived)
{
    Page page;
    const QJsonValue ownerValue = data.value(QStringLiteral("repositoryOwner"));
    if (!ownerValue.isObject()) {
        page.error = tr("%1: no such user or organisation").arg(owner);
        return page;
    }
    const QJsonObject repos = ownerValue.toObject().value(QStringLiteral("repositories")).toObject();
    const QJsonObject pageInfo = repos.value(QStringLiteral("pageInfo")).toObject();
    page.hasNextPage = pageInfo.value(QStringLiteral("hasNextPage")).toBool();
    page.endCursor = pageInfo.value(QStringLiteral("endCursor")).toString();
    page.totalCount = repos.value(QStringLiteral("totalCount")).toInt();
    page.read = int(repos.value(QStringLiteral("nodes")).toArray().size());

    for (const QJsonValue &repoValue : repos.value(QStringLiteral("nodes")).toArray()) {
        const QJsonObject repo = repoValue.toObject();
        if (!includeArchived && repo.value(QStringLiteral("isArchived")).toBool())
            continue;
        const QString stage = stageOf(repo.value(QStringLiteral("rules"))
                                          .toObject()
                                          .value(QStringLiteral("text"))
                                          .toString());
        const qsizetype before = page.candidates.size();
        QSet<QString> seenStreams;
        for (const QJsonValue &releaseValue : nodes(repo, QStringLiteral("releases"))) {
            const QJsonObject release = releaseValue.toObject();
            if (release.value(QStringLiteral("isDraft")).toBool()
                || release.value(QStringLiteral("isPrerelease")).toBool())
                continue;
            const QString tagName = release.value(QStringLiteral("tagName")).toString();
            const std::optional<ReleaseStream::Tag> tag = ReleaseStream::parseTag(tagName);
            if (!tag || seenStreams.contains(tag->stream))
                continue;
            // The newest release decides, so a release without update.json hides older ones.
            seenStreams.insert(tag->stream);
            const QJsonArray assets = nodes(release, QStringLiteral("releaseAssets"));
            if (assets.isEmpty())
                continue;
            Candidate c;
            c.entry.owner = owner;
            c.entry.repo = repo.value(QStringLiteral("name")).toString();
            c.entry.stream = tag->stream;
            c.entry.tag = tagName;
            c.entry.description = repo.value(QStringLiteral("description")).toString();
            c.entry.isPrivate = repo.value(QStringLiteral("isPrivate")).toBool();
            c.entry.repoUrl = QUrl(repo.value(QStringLiteral("url")).toString());
            c.entry.defaultBranch = repo.value(QStringLiteral("defaultBranchRef"))
                                        .toObject()
                                        .value(QStringLiteral("name"))
                                        .toString();
            c.entry.name = c.entry.stream.isEmpty() ? c.entry.repo : c.entry.stream;
            c.entry.stage = stage;
            c.manifestUrl = QUrl(assets.first().toObject().value(QStringLiteral("url")).toString());
            page.candidates.append(c);
        }
        if (page.candidates.size() > before || !repo.value(QStringLiteral("rules")).isObject())
            continue;

        // A personal-rules repository without update.json: list it with its latest release.
        AppEntry p;
        p.owner = owner;
        p.repo = repo.value(QStringLiteral("name")).toString();
        p.name = p.repo;
        p.description = repo.value(QStringLiteral("description")).toString();
        p.isPrivate = repo.value(QStringLiteral("isPrivate")).toBool();
        p.repoUrl = QUrl(repo.value(QStringLiteral("url")).toString());
        p.defaultBranch = repo.value(QStringLiteral("defaultBranchRef"))
                              .toObject()
                              .value(QStringLiteral("name"))
                              .toString();
        p.stage = stage;
        p.updateCheck = false;
        p.manifest.url = QUrl(p.repoUrl.toString() + QStringLiteral("/releases"));
        const QJsonObject latest = repo.value(QStringLiteral("latestRelease")).toObject();
        if (!latest.isEmpty()) {
            p.tag = latest.value(QStringLiteral("tagName")).toString();
            const std::optional<ReleaseStream::Tag> tag = ReleaseStream::parseTag(p.tag);
            static const QRegularExpression leadingV(QStringLiteral("^[vV]"));
            p.manifest.version = tag ? tag->version : QString(p.tag).remove(leadingV);
            p.manifest.tag = p.tag;
            p.manifest.published = QDateTime::fromString(
                latest.value(QStringLiteral("publishedAt")).toString(), Qt::ISODate);
            p.manifest.url = QUrl(latest.value(QStringLiteral("url")).toString());
            for (const QJsonValue &fileValue : nodes(latest, QStringLiteral("files"))) {
                const QJsonObject file = fileValue.toObject();
                const QString name = file.value(QStringLiteral("name")).toString();
                const QString key = platformOf(name);
                if (key.isEmpty() || p.manifest.assets.count(key))
                    continue;  // the first file of a platform stands for it
                p.manifest.assets[key] =
                    uc::Asset{key, name, QUrl(file.value(QStringLiteral("url")).toString()),
                              qint64(file.value(QStringLiteral("size")).toDouble(-1)), {}};
            }
        }
        page.projects.append(p);
    }
    return page;
}

bool Discovery::applyManifest(AppEntry &entry, const QByteArray &json,
                              const uc::Platform &platform, QString *error)
{
    std::optional<uc::Manifest> manifest = uc::parseManifest(json, error);
    if (!manifest)
        return false;
    entry.manifest = *manifest;
    entry.asset = uc::findAsset(*manifest, platform);
    QStringList names;
    for (const auto &[key, asset] : manifest->assets) {
        Q_UNUSED(key);
        if (!asset.name.isEmpty())
            names.append(asset.name);
    }
    entry.name = ReleaseStream::displayName(entry.repo, entry.stream, names);
    return true;
}

Discovery::Discovery(GitHub *github, QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_github(github)
    , m_network(network)
{
}

void Discovery::start(const Options &options)
{
    if (m_running)
        return;
    m_running = true;
    m_options = options;
    m_apps.clear();
    m_errors.clear();
    m_progress = {};
    emit progressChanged();
    m_pending = 1;  // held until every owner's first request is out
    for (const QString &owner : options.owners)
        fetchPage(owner, {});
    QMetaObject::invokeMethod(this, &Discovery::done, Qt::QueuedConnection);
}

void Discovery::fetchPage(const QString &owner, const QString &cursor)
{
    ++m_pending;
    QJsonObject vars{{QStringLiteral("login"), owner}};
    vars.insert(QStringLiteral("cursor"), cursor.isEmpty() ? QJsonValue() : QJsonValue(cursor));
    const QString token = m_options.tokenFor ? m_options.tokenFor(owner) : QString();
    const bool first = cursor.isEmpty();
    m_github->query(token, query(), vars,
                    [this, owner, first](const QJsonObject &data, const QString &error) {
                        if (!error.isEmpty())
                            m_errors.append(QStringLiteral("%1: %2").arg(owner, error));
                        if (!data.isEmpty()) {
                            const Page page = parsePage(data, owner, m_options.includeArchived);
                            if (!page.error.isEmpty())
                                m_errors.append(page.error);
                            m_apps.append(page.projects);
                            if (first)
                                m_progress.repositoriesTotal += page.totalCount;
                            m_progress.repositories += page.read;
                            m_progress.releasesTotal += int(page.candidates.size());
                            emit progressChanged();
                            for (const Candidate &c : page.candidates)
                                fetchManifest(c);
                            if (page.hasNextPage && !page.endCursor.isEmpty())
                                fetchPage(owner, page.endCursor);
                        }
                        done();
                    });
}

void Discovery::fetchManifest(const Candidate &candidate)
{
    ++m_pending;
    // A pre-signed link: no token goes with it.
    QNetworkReply *reply = m_network->get(GitHub::request(candidate.manifestUrl));
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > MaxManifestSize)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, candidate] {
        reply->deleteLater();
        const QString where = candidate.entry.owner + QLatin1Char('/') + candidate.entry.repo
                              + QLatin1Char(' ') + candidate.entry.tag;
        if (reply->error() != QNetworkReply::NoError) {
            m_errors.append(tr("%1: update.json: %2").arg(where, reply->errorString()));
        } else {
            AppEntry entry = candidate.entry;
            QString error;
            if (applyManifest(entry, reply->readAll(), m_options.platform, &error))
                m_apps.append(entry);
            else
                m_errors.append(tr("%1: update.json: %2").arg(where, error));
        }
        ++m_progress.releases;
        emit progressChanged();
        done();
    });
}

void Discovery::done()
{
    if (--m_pending > 0)
        return;
    std::sort(m_apps.begin(), m_apps.end(), [](const AppEntry &a, const AppEntry &b) {
        const int byName = a.name.compare(b.name, Qt::CaseInsensitive);
        return byName != 0 ? byName < 0 : a.id() < b.id();
    });
    m_running = false;
    emit finished(m_apps, m_errors);
}
