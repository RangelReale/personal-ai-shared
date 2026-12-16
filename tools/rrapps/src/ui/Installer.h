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

// Installs or upgrades an app: downloads its file for this platform into rrapps' cache folder
// (not the user's Downloads), checks its size and SHA-256 against update.json, then opens it,
// which runs a Windows setup (asking for elevation as it needs) or mounts a macOS disk image in
// Finder. The user finishes the install in the setup or by dragging the app. Once a scan finds
// the new version installed, the disk image is ejected and the download deleted.
class Installer : public QObject
{
    Q_OBJECT

public:
    // Opens a downloaded file; tests replace it (the default is SetupFile::open).
    using Launcher = std::function<bool(const QString &path)>;
    // Ejects and deletes a download after its install; tests replace it.
    using Cleaner = std::function<void(const QString &path, const QString &mountPoint,
                                       std::function<void(bool cleaned)> done)>;

    Installer(Catalog *catalog, QNetworkAccessManager *network, QObject *parent = nullptr);

    void setLauncher(Launcher launcher) { m_launcher = std::move(launcher); }
    void setCleaner(Cleaner cleaner) { m_cleaner = std::move(cleaner); }
    // For tests: where downloads go instead of the cache folder.
    void setDownloadFolder(const QString &folder) { m_folder = folder; }

    void install(const AppEntry &app);
    void cancel(const QString &id);
    bool isBusy(const QString &id) const { return m_busy.contains(id); }

    // Where the file of `app` is (or would be) downloaded.
    QString downloadPath(const AppEntry &app) const;

    // Whether a download waits for its app's install to be cleaned up.
    bool isPending(const QString &id) const { return m_pending.contains(id); }

signals:
    void busyChanged(const QString &id, bool busy);
    void progress(const QString &id, qint64 received, qint64 total);
    void failed(const QString &id, const QString &error);
    void launched(const QString &id, const QString &path);
    // The new version is installed, and its download ejected and deleted.
    void cleanedUp(const QString &id);

private:
    void download(const AppEntry &app, const QUrl &url);
    void launch(const QString &id, const QString &path);
    void fail(const QString &id, const QString &error);
    void opened(const QString &id, const QString &path, const QString &version,
                const QString &mountPoint, const QString &error);
    // After a scan: cleans up the downloads whose version is now installed.
    void tidy();

    struct Pending {
        QString path;
        QString mountPoint;  // macOS: the disk image's volume, to eject
        QString version;     // the version the download installs
        bool cleaning = false;
    };

    Catalog *m_catalog;
    QNetworkAccessManager *m_network;
    Launcher m_launcher;  // empty: SetupFile::open
    Cleaner m_cleaner;
    QHash<QString, Pending> m_pending;
    QString m_folder;
    QHash<QString, QPointer<Download>> m_busy;  // null while the link is being resolved
};
