#include "IconCache.h"

#include "GitHub.h"
#include "IconRules.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

constexpr qint64 MaxTreeSize = 32 * 1024 * 1024;
constexpr qint64 MaxIconSize = 2 * 1024 * 1024;

QString encodePath(const QString &path)
{
    QStringList parts;
    for (const QString &part : path.split(QLatin1Char('/')))
        parts << QString::fromLatin1(QUrl::toPercentEncoding(part));
    return parts.join(QLatin1Char('/'));
}

QString encode(const QString &text)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(text));
}

} // namespace

IconCache::IconCache(GitHub *github, const QString &folder, QObject *parent)
    : QObject(parent)
    , m_github(github)
    , m_folder(folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                                      + QStringLiteral("/icons")
                                : folder)
{
    loadIndex();
}

QString IconCache::iconPath(const QString &id) const
{
    const auto it = m_index.constFind(id);
    if (it == m_index.cend() || it->file.isEmpty())
        return {};
    const QString path = QDir(m_folder).filePath(it->file);
    return QFileInfo::exists(path) ? path : QString();
}

void IconCache::update(const AppList &apps,
                       const std::function<QString(const QString &)> &tokenFor)
{
    for (const AppEntry &app : apps) {
        const QString id = app.id();
        const auto it = m_index.constFind(id);
        const bool known = it != m_index.cend() && it->tag == app.tag
                           && (it->file.isEmpty() || !iconPath(id).isEmpty());
        if (known || m_running.contains(id) || app.defaultBranch.isEmpty())
            continue;
        lookUp(app, tokenFor ? tokenFor(app.owner) : QString());
    }
}

void IconCache::lookUp(const AppEntry &app, const QString &token)
{
    const QString id = app.id();
    m_running.insert(id);
    const QString repoPath = QStringLiteral("/repos/%1/%2").arg(encode(app.owner), encode(app.repo));
    const QString treePath = repoPath + QStringLiteral("/git/trees/%1?recursive=1")
                                            .arg(encode(app.defaultBranch));
    m_github->rest(
        token, treePath, "application/vnd.github+json", MaxTreeSize,
        [this, app, id, token, repoPath](const QByteArray &body, const QString &error) {
            if (!error.isEmpty()) {
                m_running.remove(id);  // tried again at the next refresh
                return;
            }
            QStringList paths;
            const QJsonArray tree = QJsonDocument::fromJson(body).object().value(
                QStringLiteral("tree")).toArray();
            for (const QJsonValue &v : tree) {
                const QJsonObject entry = v.toObject();
                if (entry.value(QStringLiteral("type")).toString() == QLatin1String("blob"))
                    paths << entry.value(QStringLiteral("path")).toString();
            }
            const QString source = IconRules::pick(paths, app.name, app.repo);
            if (source.isEmpty()) {
                m_running.remove(id);
                store(id, {app.tag, {}, {}});
                return;
            }
            const QString contentPath = repoPath + QStringLiteral("/contents/%1?ref=%2")
                                                       .arg(encodePath(source),
                                                            encode(app.defaultBranch));
            m_github->rest(
                token, contentPath, "application/vnd.github.raw", MaxIconSize,
                [this, app, id, source](const QByteArray &data, const QString &error) {
                    m_running.remove(id);
                    if (!error.isEmpty() || data.isEmpty())
                        return;
                    const QString file =
                        QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(),
                                                                     QCryptographicHash::Sha1)
                                                .toHex()
                                                .left(16))
                        + QLatin1Char('.') + QFileInfo(source).suffix().toLower();
                    QDir().mkpath(m_folder);
                    QSaveFile out(QDir(m_folder).filePath(file));
                    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size()
                        || !out.commit())
                        return;
                    store(id, {app.tag, source, file});
                    emit iconChanged(id);
                });
        });
}

void IconCache::store(const QString &id, const Record &record)
{
    m_index.insert(id, record);
    saveIndex();
}

void IconCache::loadIndex()
{
    QFile file(QDir(m_folder).filePath(QStringLiteral("index.json")));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QJsonObject r = it.value().toObject();
        m_index.insert(it.key(), {r.value(QStringLiteral("tag")).toString(),
                                  r.value(QStringLiteral("source")).toString(),
                                  r.value(QStringLiteral("file")).toString()});
    }
}

void IconCache::saveIndex() const
{
    QJsonObject root;
    for (auto it = m_index.cbegin(); it != m_index.cend(); ++it) {
        root.insert(it.key(), QJsonObject{{QStringLiteral("tag"), it->tag},
                                          {QStringLiteral("source"), it->source},
                                          {QStringLiteral("file"), it->file}});
    }
    QDir().mkpath(m_folder);
    QSaveFile file(QDir(m_folder).filePath(QStringLiteral("index.json")));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson());
        file.commit();
    }
}
