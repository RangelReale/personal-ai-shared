#pragma once

#include <QString>
#include <QStringList>

#include <optional>

// Release tags and the names rrapps shows for them.
namespace ReleaseStream {

struct Tag {
    QString stream;   // "" for v1.2.0, "rrapps" for rrapps/v1.2.0, "a/b" for a/b/v1.2.0
    QString version;  // without the v
};

// Splits [<prefix>/]vX.Y.Z[-pre][+build]; nullopt for any other tag.
std::optional<Tag> parseTag(const QString &tag);

// The shown name: the stream's last part when there is a stream, else the prefix that every
// download shares before -<version> (favdir-1.2.0-win64.exe gives favdir; a -setup or
// -installer before the version is dropped), else the repository.
QString displayName(const QString &repo, const QString &stream, const QStringList &assetNames);

} // namespace ReleaseStream
