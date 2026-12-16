#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

#include <functional>

// Opens a downloaded setup for the user, and tidies up after the install. Each platform has its
// own file: macOS mounts a disk image itself, so it knows the volume to eject afterwards;
// elsewhere the file is opened as it is.
namespace SetupFile {

// Gets the mount point of an opened disk image (empty when none was mounted), or an error.
using Opened = std::function<void(const QString &mountPoint, const QString &error)>;

// Opens `path`: runs a Windows setup, or on macOS attaches a disk image and opens its volume in
// Finder for the user to drag the app. Calls `opened` once, from the event loop, while
// `context` lives.
void open(const QString &path, QObject *context, Opened opened);

// Once the app is installed: ejects `mountPoint` when set, then deletes `path`. Best effort:
// a volume or file still in use stays, and `done` gets false, for a later try. Calls `done`
// once, from the event loop, while `context` lives.
void cleanUp(const QString &path, const QString &mountPoint, QObject *context,
             std::function<void(bool cleaned)> done);

// The first mount point in the property list `hdiutil attach -plist` prints, or empty.
QString mountPointFromPlist(const QByteArray &plist);

} // namespace SetupFile
