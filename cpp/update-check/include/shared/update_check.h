// update-check: tells an app when a newer release is out, from the update.json manifest that
// personal-ai-rules releases attach. Notify-only and without UI: the app shows its own notice.
// The contract, shared with the other languages, is spec/update-check/README.md.
#pragma once

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringView>
#include <QUrl>

#include <chrono>
#include <functional>
#include <map>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

namespace shared::update_check {

// What the app persists between runs (QSettings, a config file); the module takes it and
// returns the new state, and never stores anything itself.
struct State {
    bool enabled = true;           // automatic checks on or off; a manual check ignores it
    QDateTime lastCheck;           // when a manifest was last read; invalid = never
    QString skippedVersion;        // a version the user chose to skip; empty = none
};

enum class Trigger {
    Automatic,  // at start-up or on a timer: throttled to once in 24 h, honours enabled and skip
    Manual,     // the user asked: always runs, ignores enabled and skippedVersion
};

// The running system, in the manifest's vocabulary.
struct Platform {
    QString os;    // windows | macos | linux
    QString arch;  // x86_64 | aarch64 | x86 | universal
};

// One download from the manifest's assets.
struct Asset {
    QString key;     // the assets key it came from, for example windows-x86_64
    QString name;    // file name, may be empty
    QUrl url;        // always http or https
    qint64 size = -1;  // -1 = not given
    QString sha256;  // lowercase hex, may be empty
};

// What a release says about itself (update.json, schema 1).
struct Manifest {
    QString version;
    QString tag;
    QDateTime published;  // invalid when not given
    QString notes;        // Markdown; empty when GitHub generated the notes (link url instead)
    QUrl url;             // the release page
    std::map<QString, Asset> assets;
};

// One version's section of a changelog.
struct Release {
    QString version;
    QDate date;     // invalid when not given
    QString notes;  // Markdown, without the heading of the version
};

// A newer version the app should tell the user about.
struct Update {
    QString version;
    QString notes;
    QDateTime published;
    QUrl url;                    // the release page
    std::optional<Asset> asset;  // the download for this platform, if the release has one
    // What changed since the running version, newest first: every version in between with
    // Checker::Options::changelogUrl, else only this one, from notes. Empty without notes.
    QList<Release> releases;
};

struct Result {
    enum class Outcome {
        NotDue,           // throttled or disabled: nothing was fetched
        Failed,           // offline, HTTP error, bad manifest...: see error; never show it
        UpToDate,         // read the manifest; nothing newer (or the newer one is skipped)
        UpdateAvailable,  // see update
    };
    Outcome outcome = Outcome::NotDue;
    std::optional<Update> update;
    QString error;
    State state;  // the state to persist: lastCheck is set after a manifest was read
};

// Semantic Versioning 2.0 precedence: -1, 0 or 1, or nullopt when either version is invalid.
// One leading v or V is stripped; build metadata is ignored.
std::optional<int> compareVersions(QStringView a, QStringView b);
bool isValidVersion(QStringView version);

// Reads update.json; nullopt (with *error set) when it is not a schema 1 manifest.
std::optional<Manifest> parseManifest(const QByteArray& json, QString* error = nullptr);

// The platform this build runs on, from QSysInfo.
Platform currentPlatform();

// The asset for a platform: <os>-<arch>, then macos-universal on macOS, then <os>.
std::optional<Asset> findAsset(const Manifest& manifest, const Platform& platform);

// Whether a check should fetch at all (24 h throttle, enabled flag, manual bypass).
bool isDue(const State& state, const QDateTime& now, Trigger trigger);

// The update to show for a read manifest, or nullopt (not newer, skipped, invalid current).
std::optional<Update> evaluate(const Manifest& manifest, QStringView currentVersion,
                               const State& state, Trigger trigger, const Platform& platform);

// https://github.com/<owner>/<repo>/releases/latest/download/update.json
QUrl manifestUrl(QStringView owner, QStringView repo);

// The versions of a changelog in the Keep a Changelog format, in its order (newest first). A
// section that is not of a version ("Unreleased") is left out.
QList<Release> parseChangelog(const QByteArray& markdown);

// Those of a changelog after currentVersion, up to and with the update's version. The update's
// own notes stand in for its version where the changelog does not have it.
QList<Release> releasesSince(const QList<Release>& changelog, QStringView currentVersion,
                             const Update& update);

// https://raw.githubusercontent.com/<owner>/<repo>/HEAD/CHANGELOG.md, of the default branch
QUrl changelogUrl(QStringView owner, QStringView repo);

// Fetches a whole changelog without blocking, for a window with the history of versions: fetch()
// returns at once and finished() follows from the event loop, exactly once per fetch(). A fetch()
// while one is running is ignored.
class Changelog : public QObject {
    Q_OBJECT

public:
    struct Options {
        QString appName;         // for the User-Agent: <appName>/<currentVersion>
        QString currentVersion;  // the running version
        QUrl url;                // changelogUrl(owner, repo), or a file:// or local URL in tests
        // Optional: the app's own manager; else the changelog makes one.
        QNetworkAccessManager* network = nullptr;
        std::chrono::milliseconds timeout{15000};
        qint64 maxSize = 4 * 1024 * 1024;  // bytes; a larger changelog fails
    };

    explicit Changelog(Options options, QObject* parent = nullptr);
    ~Changelog() override;

    void fetch();
    bool isRunning() const;

signals:
    // Without releases it failed, and error says why. Unlike a check, the user asked for this.
    void finished(const QList<shared::update_check::Release>& releases, const QString& error);

private:
    void onReplyFinished(QNetworkReply* reply);

    Options m_options;
    QNetworkAccessManager* m_network = nullptr;
    QNetworkReply* m_reply = nullptr;
};

// Fetches and evaluates the manifest without blocking: check() returns at once and finished()
// follows from the event loop, exactly once per check(). A check() while one is running is
// ignored.
class Checker : public QObject {
    Q_OBJECT

public:
    struct Options {
        QString appName;         // for the User-Agent: <appName>/<currentVersion>
        QString currentVersion;  // the running version, semver
        QUrl manifestUrl;        // manifestUrl(owner, repo), or a file:// or local URL in tests
        // Optional: the app's own manager; else the checker makes one.
        QNetworkAccessManager* network = nullptr;
        std::chrono::milliseconds timeout{15000};
        qint64 maxSize = 1024 * 1024;  // bytes; a larger manifest fails the check
        // Opt-in: changelogUrl(owner, repo) also fetches the changelog, only once there is an
        // update to tell of, for the versions between in Update::releases. A changelog that
        // cannot be read never fails the check. Empty = off.
        QUrl changelogUrl;
        // For tests: the time now and the platform. Defaults: the clock and currentPlatform().
        std::function<QDateTime()> clock;
        std::optional<Platform> platform;
    };

    explicit Checker(Options options, QObject* parent = nullptr);
    ~Checker() override;

    void check(const State& state, Trigger trigger = Trigger::Automatic);
    bool isRunning() const;

signals:
    void finished(const shared::update_check::Result& result);

private:
    void finish(Result result);
    void onReplyFinished(QNetworkReply* reply, const State& state, Trigger trigger);

    Options m_options;
    QNetworkAccessManager* m_network = nullptr;
    QNetworkReply* m_reply = nullptr;
    Changelog* m_changelog = nullptr;  // none unless changelogUrl is set
    Result m_found;                    // waits for the changelog
    bool m_running = false;
};

}  // namespace shared::update_check
