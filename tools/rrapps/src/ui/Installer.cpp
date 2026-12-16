#include "Installer.h"

#include "SetupFile.h"

#include "core/Catalog.h"
#include "core/Download.h"
#include "core/GitHub.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

Installer::Installer(Catalog *catalog, QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_catalog(catalog)
    , m_network(network)
{
    m_cleaner = [this](const QString &path, const QString &mountPoint,
                       std::function<void(bool)> done) {
        SetupFile::cleanUp(path, mountPoint, this, std::move(done));
    };
    connect(m_catalog, &Catalog::changed, this, &Installer::tidy);
}

QString Installer::downloadPath(const AppEntry &app) const
{
    const QString folder = m_folder.isEmpty()
                               ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                                     + QStringLiteral("/downloads")
                               : m_folder;
    QString name = app.asset ? app.asset->name : QString();
    if (name.isEmpty() && app.asset)
        name = QFileInfo(app.asset->url.path()).fileName();
    // Only a plain file name from update.json: never a path that leaves the folder.
    name = QFileInfo(name).fileName();
    if (name.isEmpty() || name.startsWith(QLatin1Char('.')))
        name = app.name + QStringLiteral("-") + app.manifest.version;
    return QDir(folder).filePath(app.owner + QLatin1Char('/') + name);
}

void Installer::install(const AppEntry &app)
{
    const QString id = app.id();
    if (isBusy(id) || !app.asset)
        return;
    // A new install replaces whatever waited to be cleaned up for this app.
    if (!m_pending.value(id).cleaning)
        m_pending.remove(id);
    m_busy.insert(id, nullptr);
    emit busyChanged(id, true);

    // A file downloaded before that still checks out is used again.
    const QString path = downloadPath(app);
    if (QFileInfo::exists(path) && !app.asset->sha256.isEmpty()
        && Download::sha256Of(path).compare(app.asset->sha256, Qt::CaseInsensitive) == 0) {
        QMetaObject::invokeMethod(this, [this, id, path] { launch(id, path); }, Qt::QueuedConnection);
        return;
    }

    if (!app.isPrivate) {
        download(app, app.asset->url);
        return;
    }
    // A private repository's download link needs a sign-in; GitHub hands out a short-lived
    // one instead.
    const QString token = Tokens::resolver(m_catalog->settings())(app.owner);
    m_catalog->github()->releaseAssetUrl(
        token, app.owner, app.repo, app.tag, app.asset->name,
        [this, app, id](const QUrl &url, const QString &error) {
            if (!m_busy.contains(id))
                return;  // cancelled meanwhile
            if (!error.isEmpty())
                fail(id, error);
            else
                download(app, url);
        });
}

void Installer::download(const AppEntry &app, const QUrl &url)
{
    const QString id = app.id();
    auto *download = new Download(m_network, url, downloadPath(app),
                                  {app.asset->size, app.asset->sha256}, this);
    m_busy.insert(id, download);
    connect(download, &Download::progress, this,
            [this, id](qint64 received, qint64 total) { emit progress(id, received, total); });
    connect(download, &Download::finished, this, [this, id, download](const QString &error) {
        download->deleteLater();
        if (!error.isEmpty())
            fail(id, error);
        else
            launch(id, download->path());
    });
    download->start();
}

void Installer::launch(const QString &id, const QString &path)
{
    if (!m_busy.contains(id))
        return;
    m_busy.remove(id);
    emit busyChanged(id, false);
    const AppEntry *app = m_catalog->find(id);
    const QString version = app ? app->manifest.version : QString();
    if (m_launcher) {
        const bool ok = m_launcher(path);
        opened(id, path, version, {}, ok ? QString() : tr("the system could not open it"));
        return;
    }
    SetupFile::open(path, this, [this, id, path, version](const QString &mountPoint,
                                                          const QString &error) {
        opened(id, path, version, mountPoint, error);
    });
}

void Installer::opened(const QString &id, const QString &path, const QString &version,
                       const QString &mountPoint, const QString &error)
{
    if (!error.isEmpty()) {
        emit failed(id, tr("cannot open %1: %2").arg(QDir::toNativeSeparators(path), error));
        return;
    }
    m_pending.insert(id, {path, mountPoint, version});
    emit launched(id, path);
}

void Installer::tidy()
{
    // By id: a cleaner may answer at once, and its answer changes m_pending.
    const QStringList ids = m_pending.keys();
    for (const QString &id : ids) {
        Pending &p = m_pending[id];
        const AppEntry *app = m_catalog->find(id);
        if (p.cleaning || !app || app->installedVersion.isEmpty())
            continue;
        const std::optional<int> cmp =
            shared::update_check::compareVersions(p.version, app->installedVersion);
        if (!cmp || *cmp > 0)
            continue;  // not installed yet
        p.cleaning = true;
        m_cleaner(p.path, p.mountPoint, [this, id](bool cleaned) {
            auto found = m_pending.find(id);
            if (found == m_pending.end())
                return;
            if (!cleaned) {
                found->cleaning = false;  // in use still: the next scan tries again
                return;
            }
            m_pending.erase(found);
            emit cleanedUp(id);
        });
    }
}

void Installer::cancel(const QString &id)
{
    if (!m_busy.contains(id))
        return;
    QPointer<Download> download = m_busy.take(id);
    if (download) {
        download->disconnect(this);
        download->abort();
        download->deleteLater();
    }
    emit busyChanged(id, false);
}

void Installer::fail(const QString &id, const QString &error)
{
    m_busy.remove(id);
    emit busyChanged(id, false);
    emit failed(id, error);
}
