// Checker against a local HTTP server and file:// URLs: fetch, redirects, errors, size limit,
// timeout, throttle and the state it returns.
#include "shared/update_check.h"

#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace shared::update_check;

namespace {

// Built from objects: moc cannot parse multi-line raw string literals.
const QByteArray kManifest = QJsonDocument(QJsonObject{
    {"schema", 1},
    {"version", "1.3.0"},
    {"tag", "v1.3.0"},
    {"published", "2026-11-27T12:00:00Z"},
    {"prerelease", false},
    {"notes", "### Added\n- Things."},
    {"url", "https://github.com/owner/app/releases/tag/v1.3.0"},
    {"assets", QJsonObject{{"windows-x86_64", QJsonObject{
        {"name", "app-1.3.0-win64.exe"},
        {"url", "https://github.com/owner/app/releases/download/v1.3.0/app-1.3.0-win64.exe"},
        {"sha256", QString(64, u'0')},
        {"size", 123}}}}},
}).toJson();

const QByteArray kChangelog =
    "# Changelog\n\n## [1.4.0] - 2026-11-29\n\n- Too new.\n\n## [1.3.0] - 2026-11-27\n\n- Things.\n\n"
    "## [1.2.1] - 2026-11-20\n\n- A fix.\n\n## [1.2.0] - 2026-11-10\n\n- Old.\n";

const QDateTime kNow(QDate(2026, 11, 28), QTime(12, 0), QTimeZone::UTC);

}  // namespace

// A minimal HTTP/1.1 server: one response per connection, routed by path.
class FakeServer : public QObject {
    Q_OBJECT

public:
    FakeServer() {
        connect(&m_server, &QTcpServer::newConnection, this, &FakeServer::accept);
        if (!m_server.listen(QHostAddress::LocalHost)) {
            qFatal("cannot listen");
        }
    }

    QUrl url(const QString& path) const {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path));
    }

    int requests = 0;
    QByteArray lastUserAgent;
    QByteArray manifest = kManifest;

private:
    void accept() {
        while (QTcpSocket* socket = m_server.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    }

    void read(QTcpSocket* socket) {
        QByteArray buffer = socket->property("buffer").toByteArray() + socket->readAll();
        socket->setProperty("buffer", buffer);
        if (!buffer.contains("\r\n\r\n")) {
            return;
        }
        ++requests;
        const QList<QByteArray> lines = buffer.left(buffer.indexOf("\r\n\r\n")).split('\n');
        const QByteArray path = lines.value(0).split(' ').value(1);
        for (const QByteArray& line : lines) {
            if (line.toLower().startsWith("user-agent:")) {
                lastUserAgent = line.mid(11).trimmed();
            }
        }

        if (path == "/update.json") {
            respond(socket, "200 OK", manifest);
        } else if (path == "/CHANGELOG.md") {
            respond(socket, "200 OK", kChangelog);
        } else if (path == "/redirect") {
            respond(socket, "302 Found", {}, "Location: /update.json\r\n");
        } else if (path == "/big") {
            respond(socket, "200 OK", QByteArray(2 * 1024 * 1024, ' '));
        } else if (path == "/slow") {
            // Never answers: the checker's timeout ends it.
        } else if (path == "/rate-limited") {
            respond(socket, "429 Too Many Requests", "slow down");
        } else {
            respond(socket, "404 Not Found", "Not Found");
        }
    }

    static void respond(QTcpSocket* socket, const QByteArray& status, const QByteArray& body,
                        const QByteArray& headers = {}) {
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\n" + headers +
                      "Content-Length: " + QByteArray::number(body.size()) +
                      "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
};

namespace {

Checker::Options options(const QUrl& url) {
    Checker::Options o;
    o.appName = QStringLiteral("testapp");
    o.currentVersion = QStringLiteral("1.2.0");
    o.manifestUrl = url;
    o.timeout = std::chrono::milliseconds(2000);
    o.clock = [] { return kNow; };
    o.platform = Platform{QStringLiteral("windows"), QStringLiteral("x86_64")};
    return o;
}

// Runs one check and returns its result.
Result run(Checker& checker, const State& state = {}, Trigger trigger = Trigger::Automatic) {
    QSignalSpy spy(&checker, &Checker::finished);
    checker.check(state, trigger);
    if (!spy.wait(10000)) {
        qFatal("no finished() signal");
    }
    if (spy.count() != 1) {
        qFatal("finished() came %d times", int(spy.count()));
    }
    return spy.at(0).at(0).value<Result>();
}

QStringList versions(const QList<Release>& releases) {
    QStringList all;
    for (const Release& r : releases) {
        all.append(r.version);
    }
    return all;
}

Changelog::Options changelogOptions(const QUrl& url) {
    Changelog::Options o;
    o.appName = QStringLiteral("testapp");
    o.currentVersion = QStringLiteral("1.2.0");
    o.url = url;
    o.timeout = std::chrono::milliseconds(300);
    return o;
}

}  // namespace

class TestChecker : public QObject {
    Q_OBJECT

private slots:
    void updateAvailable() {
        FakeServer server;
        Checker checker(options(server.url("/update.json")));
        const Result r = run(checker);
        QCOMPARE(r.outcome, Result::Outcome::UpdateAvailable);
        QVERIFY(r.update.has_value());
        QCOMPARE(r.update->version, QStringLiteral("1.3.0"));
        QCOMPARE(r.update->notes, QStringLiteral("### Added\n- Things."));
        QCOMPARE(r.update->url, QUrl("https://github.com/owner/app/releases/tag/v1.3.0"));
        QVERIFY(r.update->asset.has_value());
        QCOMPARE(r.update->asset->name, QStringLiteral("app-1.3.0-win64.exe"));
        QCOMPARE(r.update->asset->size, qint64(123));
        QCOMPARE(r.state.lastCheck, kNow);
        QCOMPARE(server.lastUserAgent, QByteArray("testapp/1.2.0"));
        QVERIFY(!checker.isRunning());
    }

    void upToDate() {
        FakeServer server;
        auto o = options(server.url("/update.json"));
        o.currentVersion = QStringLiteral("1.3.0");
        Checker checker(o);
        const Result r = run(checker);
        QCOMPARE(r.outcome, Result::Outcome::UpToDate);
        QVERIFY(!r.update.has_value());
        QCOMPARE(r.state.lastCheck, kNow);
    }

    void followsRedirects() {
        FakeServer server;
        Checker checker(options(server.url("/redirect")));
        QCOMPARE(run(checker).outcome, Result::Outcome::UpdateAvailable);
        QCOMPARE(server.requests, 2);
    }

    void failuresKeepTheState_data() {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QByteArray>("manifest");
        QTest::newRow("404") << "/missing" << kManifest;
        QTest::newRow("rate limited") << "/rate-limited" << kManifest;
        QTest::newRow("too large") << "/big" << kManifest;
        QTest::newRow("timeout") << "/slow" << kManifest;
        QTest::newRow("bad json") << "/update.json" << QByteArray("<html>oops</html>");
        QTest::newRow("schema 2")
            << "/update.json"
            << QJsonDocument(QJsonObject{{"schema", 2}, {"version", "9.0.0"}, {"url", "https://e.com"}})
                   .toJson();
    }
    void failuresKeepTheState() {
        QFETCH(QString, path);
        QFETCH(QByteArray, manifest);
        FakeServer server;
        server.manifest = manifest;
        auto o = options(server.url(path));
        o.timeout = std::chrono::milliseconds(300);
        Checker checker(o);
        State before;
        before.lastCheck = kNow.addDays(-3);
        before.skippedVersion = QStringLiteral("1.0.0");
        const Result r = run(checker, before);
        QCOMPARE(r.outcome, Result::Outcome::Failed);
        QVERIFY(!r.error.isEmpty());
        QVERIFY(!r.update.has_value());
        QCOMPARE(r.state.lastCheck, before.lastCheck);
        QCOMPARE(r.state.skippedVersion, before.skippedVersion);
    }

    void connectionRefused() {
        quint16 port = 0;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost));
            port = probe.serverPort();
        }
        Checker checker(options(QUrl(QStringLiteral("http://127.0.0.1:%1/update.json").arg(port))));
        QCOMPARE(run(checker).outcome, Result::Outcome::Failed);
    }

    void notDueFetchesNothing() {
        FakeServer server;
        Checker checker(options(server.url("/update.json")));
        QSignalSpy spy(&checker, &Checker::finished);
        State recent;
        recent.lastCheck = kNow.addSecs(-3600);
        checker.check(recent);
        QCOMPARE(spy.count(), 0);  // never from inside check()
        QVERIFY(spy.wait(5000));
        const Result r = spy.at(0).at(0).value<Result>();
        QCOMPARE(r.outcome, Result::Outcome::NotDue);
        QCOMPARE(r.state.lastCheck, recent.lastCheck);
        QCOMPARE(server.requests, 0);
    }

    void disabledFetchesNothing() {
        FakeServer server;
        Checker checker(options(server.url("/update.json")));
        State off;
        off.enabled = false;
        QCOMPARE(run(checker, off).outcome, Result::Outcome::NotDue);
        QCOMPARE(server.requests, 0);
    }

    void manualBypassesThrottleAndSkip() {
        FakeServer server;
        Checker checker(options(server.url("/update.json")));
        State s;
        s.enabled = false;
        s.lastCheck = kNow.addSecs(-60);
        s.skippedVersion = QStringLiteral("1.3.0");
        QCOMPARE(run(checker, s, Trigger::Automatic).outcome, Result::Outcome::NotDue);
        const Result r = run(checker, s, Trigger::Manual);
        QCOMPARE(r.outcome, Result::Outcome::UpdateAvailable);
        QCOMPARE(r.state.lastCheck, kNow);
        QCOMPARE(r.state.enabled, false);
        QCOMPARE(r.state.skippedVersion, QStringLiteral("1.3.0"));
    }

    void skippedVersionIsUpToDate() {
        FakeServer server;
        Checker checker(options(server.url("/update.json")));
        State s;
        s.skippedVersion = QStringLiteral("1.3.0");
        const Result r = run(checker, s);
        QCOMPARE(r.outcome, Result::Outcome::UpToDate);
        QCOMPARE(r.state.lastCheck, kNow);
    }

    void secondCheckWhileRunningIsIgnored() {
        FakeServer server;
        Checker checker(options(server.url("/update.json")));
        QSignalSpy spy(&checker, &Checker::finished);
        checker.check({});
        QVERIFY(checker.isRunning());
        checker.check({});
        QVERIFY(spy.wait(5000));
        QTest::qWait(200);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(server.requests, 1);
    }

    void fileUrl() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile f(dir.filePath("update.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(kManifest);
        f.close();
        Checker checker(options(QUrl::fromLocalFile(f.fileName())));
        QCOMPARE(run(checker).outcome, Result::Outcome::UpdateAvailable);

        Checker missing(options(QUrl::fromLocalFile(dir.filePath("nope.json"))));
        QCOMPARE(run(missing).outcome, Result::Outcome::Failed);
    }

    void noChangelogUnlessAskedFor() {
        FakeServer server;
        Checker checker(options(server.url("/update.json")));
        const Result r = run(checker);
        QCOMPARE(server.requests, 1);
        QCOMPARE(versions(r.update->releases), QStringList{"1.3.0"});
        QCOMPARE(r.update->releases.first().notes, QStringLiteral("### Added\n- Things."));
        QCOMPARE(r.update->releases.first().date, QDate(2026, 11, 27));
    }

    void changelogSinceTheRunningVersion() {
        FakeServer server;
        auto o = options(server.url("/update.json"));
        o.changelogUrl = server.url("/CHANGELOG.md");
        Checker checker(o);
        const Result r = run(checker);
        QCOMPARE(r.outcome, Result::Outcome::UpdateAvailable);
        QCOMPARE(versions(r.update->releases), (QStringList{"1.3.0", "1.2.1"}));
        QCOMPARE(r.state.lastCheck, kNow);
        QCOMPARE(server.requests, 2);
        QCOMPARE(server.lastUserAgent, QByteArray("testapp/1.2.0"));
        QVERIFY(!checker.isRunning());
        // A second check starts afresh.
        QCOMPARE(versions(run(checker).update->releases), (QStringList{"1.3.0", "1.2.1"}));
    }

    void changelogOnlyWithAnUpdate() {
        FakeServer server;
        auto o = options(server.url("/update.json"));
        o.changelogUrl = server.url("/CHANGELOG.md");
        o.currentVersion = QStringLiteral("1.3.0");
        Checker checker(o);
        QCOMPARE(run(checker).outcome, Result::Outcome::UpToDate);
        QCOMPARE(server.requests, 1);
    }

    void changelogNeverFailsTheCheck_data() {
        QTest::addColumn<QString>("path");
        QTest::newRow("404") << "/missing";
        QTest::newRow("timeout") << "/slow";
        QTest::newRow("no changelog") << "/redirect";
    }
    void changelogNeverFailsTheCheck() {
        QFETCH(QString, path);
        FakeServer server;
        auto o = options(server.url("/update.json"));
        o.changelogUrl = server.url(path);
        o.timeout = std::chrono::milliseconds(300);
        Checker checker(o);
        const Result r = run(checker);
        QCOMPARE(r.outcome, Result::Outcome::UpdateAvailable);
        QCOMPARE(versions(r.update->releases), QStringList{"1.3.0"});
    }

    void wholeChangelog() {
        FakeServer server;
        Changelog changelog(changelogOptions(server.url("/CHANGELOG.md")));
        QSignalSpy spy(&changelog, &Changelog::finished);
        changelog.fetch();
        changelog.fetch();  // ignored
        QVERIFY(changelog.isRunning());
        QVERIFY(spy.wait(5000));
        QVERIFY(!changelog.isRunning());
        QCOMPARE(server.requests, 1);
        QCOMPARE(versions(spy.at(0).at(0).value<QList<Release>>()),
                 (QStringList{"1.4.0", "1.3.0", "1.2.1", "1.2.0"}));
        QVERIFY(spy.at(0).at(1).toString().isEmpty());
    }

    void changelogFailures_data() {
        QTest::addColumn<QString>("path");
        QTest::newRow("404") << "/missing";
        QTest::newRow("timeout") << "/slow";
        QTest::newRow("no versions") << "/update.json";
    }
    void changelogFailures() {
        QFETCH(QString, path);
        FakeServer server;
        Changelog changelog(changelogOptions(server.url(path)));
        QSignalSpy spy(&changelog, &Changelog::finished);
        changelog.fetch();
        QVERIFY(spy.wait(5000));
        QVERIFY(spy.at(0).at(0).value<QList<Release>>().isEmpty());
        QVERIFY(!spy.at(0).at(1).toString().isEmpty());
    }

    void destroyedWhileFetchingTheChangelog() {
        FakeServer server;
        auto o = options(server.url("/update.json"));
        o.changelogUrl = server.url("/slow");
        auto* checker = new Checker(o);
        checker->check({});
        QTRY_COMPARE(server.requests, 2);
        delete checker;  // must not crash or emit later
        QTest::qWait(100);
    }

    void destroyedWhileRunning() {
        FakeServer server;
        auto* checker = new Checker(options(server.url("/slow")));
        checker->check({});
        delete checker;  // must not crash or emit later
        QTest::qWait(100);
    }
};

QTEST_GUILESS_MAIN(TestChecker)
#include "tst_checker.moc"
