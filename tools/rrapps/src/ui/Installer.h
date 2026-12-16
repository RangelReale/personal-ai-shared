#pragma once

#include "core/AppEntry.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class Catalog;
class Download;
class QNetworkAccessManager;

// Installs or upgrades an app: downloads its file for this platform into the cache, checks its
// size and SHA-256 against update.json, then opens it, which runs a Windows setup (asking for
// elevation as it needs) or mounts a macOS disk image in Finder. The user finishes the install
// in the setup or by dragging the app; rrapps notices the new version on its next scan.
class Installer : public QObject
{
    Q_OBJECT

public:
    // Opens a downloaded file; tests replace it.
    using Launcher = std::function<bool(const QString &path)>;

    Installer(Catalog *catalog, QNetworkAccessManager *network, QObject *parent = nullptr);

    void setLauncher(Launcher launcher) { m_launcher = std::move(launcher); }
    // For tests: where downloads go instead of the cache folder.
    void setDownloadFolder(const QString &folder) { m_folder = folder; }

    void install(const AppEntry &app);
    void cancel(const QString &id);
    bool isBusy(const QString &id) const { return m_busy.contains(id); }

    // Where the file of `app` is (or would be) downloaded.
    QString downloadPath(const AppEntry &app) const;

    static bool openFile(const QString &path);

signals:
    void busyChanged(const QString &id, bool busy);
    void progress(const QString &id, qint64 received, qint64 total);
    void failed(const QString &id, const QString &error);
    void launched(const QString &id, const QString &path);

private:
    void download(const AppEntry &app, const QUrl &url);
    void launch(const QString &id, const QString &path);
    void fail(const QString &id, const QString &error);

    Catalog *m_catalog;
    QNetworkAccessManager *m_network;
    Launcher m_launcher = &Installer::openFile;
    QString m_folder;
    QHash<QString, QPointer<Download>> m_busy;  // null while the link is being resolved
};
