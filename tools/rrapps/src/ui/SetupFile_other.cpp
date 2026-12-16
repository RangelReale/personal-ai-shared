// Windows and others: the file opens as it is, and is deleted once the app is installed.
#include "SetupFile.h"

#include <QDesktopServices>
#include <QFile>
#include <QTimer>
#include <QUrl>

namespace SetupFile {

void open(const QString &path, QObject *context, Opened opened)
{
    const bool ok = QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    QTimer::singleShot(0, context, [ok, opened = std::move(opened)] {
        opened({}, ok ? QString() : QObject::tr("the system could not open it"));
    });
}

void cleanUp(const QString &path, const QString &, QObject *context,
             std::function<void(bool cleaned)> done)
{
    // A setup still showing its last page keeps its file: that one waits for the next scan.
    const bool cleaned = !QFile::exists(path) || QFile::remove(path);
    QTimer::singleShot(0, context, [cleaned, done = std::move(done)] { done(cleaned); });
}

} // namespace SetupFile
