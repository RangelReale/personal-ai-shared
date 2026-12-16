#pragma once

#include <shared/update_check.h>

#include <QList>
#include <QString>
#include <QUrl>

#include <optional>

// One app that rrapps lists: the newest release of one release stream of a repository that
// carries update.json. A repository has one stream for its vX.Y.Z tags, and one more for each
// prefix of <prefix>/vX.Y.Z tags (the tools in personal-ai-shared release as rrapps/vX.Y.Z).
// A repository set up with personal-rules but without update.json is listed too, as a project:
// its latest release, if any, with no download to install.
struct AppEntry {
    enum class Status {
        UpdateAvailable,  // installed, and the release is newer
        NotInstalled,     // no installed copy found
        Installed,        // installed and not older than the release (or its version unknown)
        NoAsset,          // no download for this computer (an Android-only app, say): listed only
        NoUpdateCheck,    // a personal-rules repository without update.json: listed only
    };

    QString owner;
    QString repo;
    QString stream;  // the tag prefix without its slash; empty for plain vX.Y.Z tags
    QString name;    // shown name: the stream, else the downloads' common prefix, else the repo
    QString description;
    bool isPrivate = false;
    QUrl repoUrl;
    QString defaultBranch;
    QString tag;
    shared::update_check::Manifest manifest;
    std::optional<shared::update_check::Asset> asset;  // the download for this platform
    QString installedVersion;  // empty: not installed, or not found
    QString stage;             // personal-rules stage (early, established); empty without the file
    bool updateCheck = true;   // false: a project without update.json, whose manifest only holds
                               // the latest release's version, date, page and files by platform
    QStringList clones;        // folders on this computer holding a git clone of the repository

    // owner/repo, plus #stream for a prefixed stream. Stable across refreshes.
    QString id() const;
    Status status() const;
    // owner/repo, plus the stream when there is one.
    QString source() const;
    // The platforms the release has downloads for, from its asset keys, in a fixed order:
    // Windows, macOS, Linux, Android, iOS, then any other key as it is.
    QStringList platforms() const;
};

using AppList = QList<AppEntry>;
