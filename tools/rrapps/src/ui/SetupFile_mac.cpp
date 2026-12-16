// macOS: a disk image is attached with hdiutil, so its volume can be ejected after the install.
#include "SetupFile.h"

#include <QDesktopServices>
#include <QFile>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QUrl>

namespace SetupFile {

namespace {

constexpr int DetachTimeoutMs = 15000;

void openWithFinder(const QString &path, QObject *context, const Opened &opened)
{
    const bool ok = QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    QTimer::singleShot(0, context, [ok, opened] {
        opened({}, ok ? QString() : QObject::tr("Finder could not open it"));
    });
}

} // namespace

void open(const QString &path, QObject *context, Opened opened)
{
    if (!path.endsWith(QLatin1String(".dmg"), Qt::CaseInsensitive)) {
        openWithFinder(path, context, opened);
        return;
    }
    auto *process = new QProcess(context);
    QObject::connect(process, &QProcess::finished, context,
                     [process, path, context, opened](int code, QProcess::ExitStatus status) {
                         process->deleteLater();
                         const QString point = status == QProcess::NormalExit && code == 0
                                                   ? mountPointFromPlist(process->readAllStandardOutput())
                                                   : QString();
                         if (point.isEmpty()) {
                             // Let Finder mount it then; there is just nothing to eject later.
                             openWithFinder(path, context, opened);
                             return;
                         }
                         QDesktopServices::openUrl(QUrl::fromLocalFile(point));
                         opened(point, {});
                     });
    QObject::connect(process, &QProcess::errorOccurred, context,
                     [process, path, context, opened](QProcess::ProcessError error) {
                         if (error != QProcess::FailedToStart)
                             return;
                         process->deleteLater();
                         openWithFinder(path, context, opened);
                     });
    // -plist: the mount point to eject afterwards. No -nobrowse: the volume shows in Finder.
    process->start(QStringLiteral("/usr/bin/hdiutil"),
                   {QStringLiteral("attach"), QStringLiteral("-plist"), path});
}

void cleanUp(const QString &path, const QString &mountPoint, QObject *context,
             std::function<void(bool cleaned)> done)
{
    const auto removeFile = [path, done] { done(!QFile::exists(path) || QFile::remove(path)); };
    if (mountPoint.isEmpty() || !QFile::exists(mountPoint)) {
        QTimer::singleShot(0, context, removeFile);
        return;
    }
    // Not forced: a volume still in use (the app running from it, say) stays mounted.
    auto *detach = new QProcess(context);
    auto *timeout = new QTimer(detach);
    timeout->setSingleShot(true);
    QObject::connect(timeout, &QTimer::timeout, detach, [detach] { detach->kill(); });
    QObject::connect(detach, &QProcess::finished, context,
                     [detach, done, removeFile](int code, QProcess::ExitStatus status) {
                         detach->deleteLater();
                         if (status == QProcess::NormalExit && code == 0)
                             removeFile();
                         else
                             done(false);
                     });
    QObject::connect(detach, &QProcess::errorOccurred, context,
                     [detach, done](QProcess::ProcessError error) {
                         if (error != QProcess::FailedToStart)
                             return;
                         detach->deleteLater();
                         done(false);
                     });
    detach->start(QStringLiteral("/usr/bin/hdiutil"), {QStringLiteral("detach"), mountPoint});
    timeout->start(DetachTimeoutMs);
}

} // namespace SetupFile
