#pragma once

#include "AppEntry.h"

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QUrl>

#include <functional>

class GitHub;
class QNetworkAccessManager;

// Finds the apps: lists each owner's repositories with GraphQL, takes the newest release of each
// release stream, and reads the update.json of those that have one. A repository with
// .github/personal-rules.yml and no update.json becomes a project, listed with its latest release.
class Discovery : public QObject
{
    Q_OBJECT

public:
    struct Options {
        QStringList owners;
        std::function<QString(const QString &owner)> tokenFor;
        bool includeArchived = false;
        shared::update_check::Platform platform = shared::update_check::currentPlatform();
    };

    // A release with update.json, before its manifest is read.
    struct Candidate {
        AppEntry entry;  // owner, repo, stream, tag, description, isPrivate, repoUrl
        QUrl manifestUrl;
    };
    struct Page {
        QList<Candidate> candidates;
        AppList projects;  // personal-rules repositories without update.json, complete
        bool hasNextPage = false;
        QString endCursor;
        int totalCount = 0;  // the owner's repositories, archived ones included
        int read = 0;        // repositories on this page, archived ones included
        QString error;  // the owner does not exist, say
    };

    // How far a scan is: repositories listed, and release files (update.json) read. The totals
    // grow as pages arrive.
    struct Progress {
        int repositories = 0;
        int repositoriesTotal = 0;
        int releases = 0;
        int releasesTotal = 0;
    };

    // The query that parsePage reads; variables login and cursor.
    static QString query();
    // Reads one page of the query's data. Per repository and stream, only the newest release
    // that is neither a draft nor a prerelease counts; it is a candidate when it has update.json.
    static Page parsePage(const QJsonObject &data, const QString &owner, bool includeArchived);
    // The stage line of a .github/personal-rules.yml (early, established), or empty.
    static QString stageOf(const QString &rules);
    // The update.json platform key a release file is for, from its name (an .apk is android,
    // an .ipa ios...), or empty for checksums, sources and the like.
    static QString platformOf(const QString &fileName);
    // Fills a candidate's entry from its update.json; false with *error when it is not valid.
    static bool applyManifest(AppEntry &entry, const QByteArray &json,
                              const shared::update_check::Platform &platform, QString *error);

    Discovery(GitHub *github, QNetworkAccessManager *network, QObject *parent = nullptr);

    // Starts a scan; ignored while one runs. finished() follows from the event loop.
    void start(const Options &options);
    const Progress &progress() const { return m_progress; }
    bool isRunning() const { return m_running; }

signals:
    // The apps sorted by name, and one message per problem (an owner, a manifest).
    void finished(const AppList &apps, const QStringList &errors);
    // progress() moved.
    void progressChanged();

private:
    void fetchPage(const QString &owner, const QString &cursor);
    void fetchManifest(const Candidate &candidate);
    void done();

    GitHub *m_github;
    QNetworkAccessManager *m_network;
    Options m_options;
    bool m_running = false;
    int m_pending = 0;
    AppList m_apps;
    QStringList m_errors;
    Progress m_progress;
};
