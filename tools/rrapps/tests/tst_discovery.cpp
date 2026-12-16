#include "core/Discovery.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

namespace {

QJsonObject release(const QString &tag, bool withManifest, bool draft = false, bool pre = false)
{
    QJsonArray assets;
    if (withManifest)
        assets.append(QJsonObject{{"url", "https://example.test/" + tag + "/update.json"}});
    return QJsonObject{{"tagName", tag},
                       {"isDraft", draft},
                       {"isPrerelease", pre},
                       {"releaseAssets", QJsonObject{{"nodes", assets}}}};
}

QJsonObject repo(const QString &name, const QJsonArray &releases, bool archived = false)
{
    return QJsonObject{{"name", name},
                       {"isPrivate", name.startsWith("private")},
                       {"isArchived", archived},
                       {"url", "https://github.com/o/" + name},
                       {"description", "about " + name},
                       {"defaultBranchRef", QJsonObject{{"name", "master"}}},
                       {"releases", QJsonObject{{"nodes", releases}}}};
}

QJsonObject page(const QJsonArray &repos, bool next = false)
{
    return QJsonObject{
        {"repositoryOwner",
         QJsonObject{{"repositories",
                      QJsonObject{{"pageInfo", QJsonObject{{"hasNextPage", next},
                                                           {"endCursor", next ? "C1" : ""}}},
                                  {"nodes", repos}}}}}};
}

QByteArray manifest()
{
    auto asset = [](const QString &name, const QString &sha, qint64 size) {
        return QJsonObject{{"name", name}, {"url", "https://example.test/" + name},
                           {"sha256", sha}, {"size", size}};
    };
    const QJsonObject m{
        {"schema", 1}, {"version", "1.13.0"}, {"tag", "v1.13.0"},
        {"published", "2026-12-16T12:04:36Z"}, {"prerelease", false},
        {"notes", "### Added"}, {"url", "https://github.com/o/favdir/releases/tag/v1.13.0"},
        {"assets",
         QJsonObject{{"macos", asset("favdir-1.13.0-macos.dmg", QString(64, 'a'), 23521170)},
                     {"windows-x86_64", asset("favdir-1.13.0-win64.exe", QString(64, 'b'), 11006166)}}}};
    return QJsonDocument(m).toJson();
}

} // namespace

class TestDiscovery : public QObject
{
    Q_OBJECT

private slots:
    void newestReleasePerStream()
    {
        const QJsonObject data = page(
            {repo("favdir", {release("v1.13.0", true), release("v1.12.0", true)}),
             repo("shared", {release("rrapps/v0.2.0", true), release("v0.4.0", false),
                             release("rrapps/v0.1.0", true), release("v0.3.0", true)}),
             repo("noassets", {release("v2.0.0", false), release("v1.0.0", true)}),
             repo("drafts", {release("v3.0.0", true, true), release("v2.0.0-rc.1", true, false, true),
                             release("v1.0.0", true)}),
             repo("weird", {release("nightly", true)}),
             repo("old", {release("v1.0.0", true)}, true)},
            true);

        const Discovery::Page p = Discovery::parsePage(data, "o", false);
        QVERIFY(p.error.isEmpty());
        QVERIFY(p.hasNextPage);
        QCOMPARE(p.endCursor, QStringLiteral("C1"));

        QStringList found;
        for (const auto &c : p.candidates)
            found << c.entry.id() + "=" + c.entry.tag;
        // favdir: the newest only. shared: rrapps stream; the library's newest has no manifest,
        // which hides the older one. noassets: the same. drafts: the first real release.
        QCOMPARE(found, QStringList({"o/favdir=v1.13.0", "o/shared#rrapps=rrapps/v0.2.0",
                                     "o/drafts=v1.0.0"}));
        QCOMPARE(p.candidates[0].entry.defaultBranch, QStringLiteral("master"));
        QCOMPARE(p.candidates[0].manifestUrl, QUrl("https://example.test/v1.13.0/update.json"));
        QCOMPARE(p.candidates[1].entry.name, QStringLiteral("rrapps"));

        const Discovery::Page withArchived = Discovery::parsePage(data, "o", true);
        QCOMPARE(withArchived.candidates.size(), 4);
    }

    void unknownOwner()
    {
        const Discovery::Page p = Discovery::parsePage(
            QJsonObject{{"repositoryOwner", QJsonValue::Null}}, "nobody", false);
        QVERIFY(p.error.contains("nobody"));
        QVERIFY(p.candidates.isEmpty());
    }

    void applyManifest()
    {
        AppEntry entry;
        entry.owner = "o";
        entry.repo = "favdir";
        QString error;
        QVERIFY(Discovery::applyManifest(entry, manifest(), {"windows", "x86_64"}, &error));
        QCOMPARE(entry.manifest.version, QStringLiteral("1.13.0"));
        QCOMPARE(entry.name, QStringLiteral("favdir"));
        QVERIFY(entry.asset);
        QCOMPARE(entry.asset->key, QStringLiteral("windows-x86_64"));

        QVERIFY(Discovery::applyManifest(entry, manifest(), {"macos", "aarch64"}, &error));
        QCOMPARE(entry.asset->key, QStringLiteral("macos"));

        QVERIFY(Discovery::applyManifest(entry, manifest(), {"linux", "x86_64"}, &error));
        QVERIFY(!entry.asset);
        QCOMPARE(entry.status(), AppEntry::Status::NoAsset);

        QVERIFY(!Discovery::applyManifest(entry, "{\"schema\": 2}", {"windows", "x86_64"}, &error));
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDiscovery)
#include "tst_discovery.moc"
