#pragma once

#include "AppEntry.h"
#include "Discovery.h"
#include "InstalledApps.h"
#include "LocalClones.h"
#include "Settings.h"

#include <QDateTime>
#include <QObject>
#include <QStringList>

#include <functional>

class IconCache;
class GitHub;
class QNetworkAccessManager;

// The list rrapps shows: the apps Discovery found, each with the version installed here.
class Catalog : public QObject
{
    Q_OBJECT

public:
    using Scanner = std::function<QList<InstalledApp>()>;

    // `scanner` lists the installed apps; tests pass their own, which runs at once. The default,
    // InstalledApps::scan, runs on a worker thread: reading the registry or every app bundle
    // takes seconds on a slow computer, and would freeze the window.
    explicit Catalog(QNetworkAccessManager *network, Scanner scanner = {},
                     QObject *parent = nullptr);

    Settings &settings() { return m_settings; }
    void saveSettings();

    GitHub *github() const { return m_github; }
    IconCache *icons() const { return m_icons; }
    const AppList &apps() const { return m_apps; }
    const AppEntry *find(const QString &id) const;
    QStringList errors() const { return m_errors; }
    QDateTime lastRefresh() const { return m_lastRefresh; }
    // True from refresh() until changed() has the new list, the installed scan included.
    bool isRefreshing() const;
    // How far the running refresh is; isCheckingInstalled() says whether only the installed scan is left.
    const Discovery::Progress &progress() const;
    bool isCheckingInstalled() const { return m_applying; }
    int updateCount() const;

    // Scans GitHub again; changed() follows.
    void refresh();
    // Reads the installed versions again (no network); changed() follows when one moved.
    void rescanInstalled();

    // The name to match an entry against installed apps; empty clears the override.
    void setInstalledName(const QString &id, const QString &name);
    QString installedName(const QString &id) const { return m_settings.installedNames.value(id); }

    // Adds `root` (when not empty) to the folders scanned for git clones, and scans them all
    // again off the UI thread; clonesScanned() follows, then changed().
    void scanClones(const QString &root = {});
    // Replaces the scanned folders and scans them again (or forgets every clone, for none).
    void setCloneRoots(const QStringList &roots);
    bool isScanningClones() const { return m_cloneScanner->isRunning(); }

    // Updates not notified yet; marks them notified.
    AppList takeNewUpdates();

    // For tests: replaces the list as if a refresh had found it.
    void setApps(const AppList &apps);

signals:
    void refreshStarted();
    void progressChanged();
    void cloneScanStarted();
    // `count`: the repositories found cloned; `errors`: folders that could not be read.
    void clonesScanned(int count, const QStringList &errors);
    void iconChanged(const QString &id);
    void changed();

private:
    void applyInstalled(AppList &apps, const QList<InstalledApp> &installed) const;
    // Lists the installed apps, on a worker thread for the default scanner, then calls `then`
    // on this object's thread.
    void scanInstalled(std::function<void(const QList<InstalledApp> &)> then);
    void applyClones(AppList &apps) const;

    Settings m_settings;
    GitHub *m_github;
    Discovery *m_discovery;
    IconCache *m_icons;
    LocalClones::Scanner *m_cloneScanner;
    std::function<QString(const QString &)> m_tokens;
    Scanner m_scanner;
    bool m_background = false;  // the scanner runs on a worker thread
    bool m_applying = false;    // a refresh's installed scan is running
    bool m_rescanning = false;
    AppList m_apps;
    QStringList m_errors;
    QDateTime m_lastRefresh;
};
