#include "Catalog.h"

#include "Discovery.h"
#include "GitHub.h"
#include "IconCache.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QDir>
#include <QFileInfo>

#include <algorithm>

Catalog::Catalog(QNetworkAccessManager *network, Scanner scanner, QObject *parent)
    : QObject(parent)
    , m_settings(Settings::load())
    , m_github(new GitHub(network, this))
    , m_discovery(new Discovery(m_github, network, this))
    // RRAPPS_CACHE_DIR: another cache folder, for trial runs and tests.
    , m_icons(new IconCache(m_github,
                            qEnvironmentVariableIsEmpty("RRAPPS_CACHE_DIR")
                                ? QString()
                                : qEnvironmentVariable("RRAPPS_CACHE_DIR") + QStringLiteral("/icons"),
                            this))
    , m_cloneScanner(new LocalClones::Scanner(this))
    // Not moved: m_background reads `scanner` after.
    , m_scanner(scanner ? scanner : Scanner(&InstalledApps::scan))
    , m_background(!scanner)
{
    connect(m_discovery, &Discovery::progressChanged, this, &Catalog::progressChanged);
    connect(m_discovery, &Discovery::finished, this,
            [this](const AppList &apps, const QStringList &errors) {
                m_applying = true;
                emit progressChanged();
                scanInstalled([this, apps, errors](const QList<InstalledApp> &installed) {
                    AppList found = apps;
                    applyInstalled(found, installed);
                    applyClones(found);
                    m_apps = found;
                    m_errors = errors;
                    m_lastRefresh = QDateTime::currentDateTime();
                    m_applying = false;
                    emit changed();
                    m_icons->update(m_apps, m_tokens);
                });
            });
    connect(m_icons, &IconCache::iconChanged, this, &Catalog::iconChanged);
    connect(m_cloneScanner, &LocalClones::Scanner::finished, this,
            [this](const LocalClones::Map &clones, const QStringList &errors) {
                m_settings.clones = clones;
                saveSettings();
                applyClones(m_apps);
                emit clonesScanned(int(clones.size()), errors);
                emit changed();
            });
}

void Catalog::saveSettings()
{
    m_settings.save();
}

const AppEntry *Catalog::find(const QString &id) const
{
    for (const AppEntry &app : m_apps) {
        if (app.id() == id)
            return &app;
    }
    return nullptr;
}

bool Catalog::isRefreshing() const
{
    return m_discovery->isRunning() || m_applying;
}

const Discovery::Progress &Catalog::progress() const
{
    return m_discovery->progress();
}

void Catalog::scanInstalled(std::function<void(const QList<InstalledApp> &)> then)
{
    if (!m_background) {
        then(m_scanner());
        return;
    }
    // The watcher is this object's child: if it goes first, the result is dropped. The scan
    // itself touches nothing of the catalog.
    auto *watcher = new QFutureWatcher<QList<InstalledApp>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [watcher, then = std::move(then)] {
        watcher->deleteLater();
        then(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(m_scanner));
}

int Catalog::updateCount() const
{
    return int(std::count_if(m_apps.cbegin(), m_apps.cend(), [](const AppEntry &a) {
        return a.status() == AppEntry::Status::UpdateAvailable;
    }));
}

void Catalog::refresh()
{
    if (isRefreshing())
        return;
    Discovery::Options options;
    options.owners = m_settings.owners;
    options.includeArchived = m_settings.includeArchived;
    m_tokens = Tokens::resolver(m_settings);
    options.tokenFor = m_tokens;
    emit refreshStarted();
    m_discovery->start(options);
}

void Catalog::rescanInstalled()
{
    // A refresh scans anyway, and one scan at a time is enough.
    if (m_rescanning || m_applying)
        return;
    m_rescanning = true;
    scanInstalled([this](const QList<InstalledApp> &installed) {
        m_rescanning = false;
        AppList apps = m_apps;
        applyInstalled(apps, installed);
        bool moved = false;
        for (qsizetype i = 0; i < apps.size(); ++i)
            moved = moved || apps[i].installedVersion != m_apps[i].installedVersion;
        if (!moved)
            return;
        m_apps = apps;
        emit changed();
    });
}

void Catalog::setInstalledName(const QString &id, const QString &name)
{
    if (name.trimmed().isEmpty())
        m_settings.installedNames.remove(id);
    else
        m_settings.installedNames.insert(id, name.trimmed());
    saveSettings();
    scanInstalled([this](const QList<InstalledApp> &installed) {
        AppList apps = m_apps;
        applyInstalled(apps, installed);
        m_apps = apps;
        emit changed();
    });
}

void Catalog::scanClones(const QString &root)
{
    if (!root.isEmpty()) {
        const QString clean = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
        if (!m_settings.cloneRoots.contains(clean, Qt::CaseInsensitive)) {
            m_settings.cloneRoots.append(clean);
            saveSettings();
        }
    }
    if (m_cloneScanner->isRunning() || m_settings.cloneRoots.isEmpty())
        return;
    emit cloneScanStarted();
    m_cloneScanner->start(m_settings.cloneRoots, m_settings.owners);
}

void Catalog::setCloneRoots(const QStringList &roots)
{
    if (roots == m_settings.cloneRoots)
        return;
    m_settings.cloneRoots = roots;
    if (roots.isEmpty()) {
        m_settings.clones.clear();
        saveSettings();
        applyClones(m_apps);
        emit changed();
        return;
    }
    saveSettings();
    scanClones();
}

AppList Catalog::takeNewUpdates()
{
    AppList fresh;
    for (const AppEntry &app : m_apps) {
        if (app.status() != AppEntry::Status::UpdateAvailable)
            continue;
        const QString key = app.id() + QLatin1Char('@') + app.manifest.version;
        if (m_settings.notified.contains(key))
            continue;
        m_settings.notified.append(key);
        fresh.append(app);
    }
    if (!fresh.isEmpty())
        saveSettings();
    return fresh;
}

void Catalog::setApps(const AppList &apps)
{
    scanInstalled([this, apps](const QList<InstalledApp> &installed) {
        m_apps = apps;
        applyInstalled(m_apps, installed);
        applyClones(m_apps);
        m_lastRefresh = QDateTime::currentDateTime();
        emit changed();
    });
}

void Catalog::applyInstalled(AppList &apps, const QList<InstalledApp> &installed) const
{
    const QString self = QCoreApplication::applicationName();
    for (AppEntry &app : apps) {
        // The running copy knows its own version better than any listing.
        if (!self.isEmpty() && InstalledApps::normalize(app.name) == InstalledApps::normalize(self)
            && !m_settings.installedNames.contains(app.id())) {
            app.installedVersion = QCoreApplication::applicationVersion();
            continue;
        }
        QStringList names;
        const QString override = m_settings.installedNames.value(app.id());
        if (!override.isEmpty())
            names << override;
        else
            names << app.name << app.repo;
        app.installedVersion = InstalledApps::findVersion(installed, names);
    }
}

void Catalog::applyClones(AppList &apps) const
{
    for (AppEntry &app : apps) {
        app.clones.clear();
        // A folder moved or deleted since the scan is not offered.
        for (const QString &path : m_settings.clones.value(LocalClones::key(app.owner, app.repo))) {
            if (QFileInfo(path + QStringLiteral("/.git")).isDir())
                app.clones.append(path);
        }
    }
}
