#pragma once

#include "AppEntry.h"
#include "InstalledApps.h"
#include "Settings.h"

#include <QDateTime>
#include <QObject>
#include <QStringList>

#include <functional>

class Discovery;
class IconCache;
class GitHub;
class QNetworkAccessManager;

// The list rrapps shows: the apps Discovery found, each with the version installed here.
class Catalog : public QObject
{
    Q_OBJECT

public:
    using Scanner = std::function<QList<InstalledApp>()>;

    // `scanner` lists the installed apps; tests pass their own.
    Catalog(QNetworkAccessManager *network, Scanner scanner = InstalledApps::scan,
            QObject *parent = nullptr);

    Settings &settings() { return m_settings; }
    void saveSettings();

    GitHub *github() const { return m_github; }
    IconCache *icons() const { return m_icons; }
    const AppList &apps() const { return m_apps; }
    const AppEntry *find(const QString &id) const;
    QStringList errors() const { return m_errors; }
    QDateTime lastRefresh() const { return m_lastRefresh; }
    bool isRefreshing() const;
    int updateCount() const;

    // Scans GitHub again; changed() follows.
    void refresh();
    // Reads the installed versions again (no network); changed() follows when one moved.
    void rescanInstalled();

    // The name to match an entry against installed apps; empty clears the override.
    void setInstalledName(const QString &id, const QString &name);
    QString installedName(const QString &id) const { return m_settings.installedNames.value(id); }

    // Updates not notified yet; marks them notified.
    AppList takeNewUpdates();

    // For tests: replaces the list as if a refresh had found it.
    void setApps(const AppList &apps);

signals:
    void refreshStarted();
    void iconChanged(const QString &id);
    void changed();

private:
    void applyInstalled(AppList &apps, const QList<InstalledApp> &installed) const;

    Settings m_settings;
    GitHub *m_github;
    Discovery *m_discovery;
    IconCache *m_icons;
    std::function<QString(const QString &)> m_tokens;
    Scanner m_scanner;
    AppList m_apps;
    QStringList m_errors;
    QDateTime m_lastRefresh;
};
