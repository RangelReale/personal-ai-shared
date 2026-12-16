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

// A repository set up with personal-rules: its rules file, and its latest release's files.
QJsonObject rulesRepo(const QString &name, const QJsonArray &releases, const QString &rules,
                      const QString &latestTag, const QStringList &files)
{
    QJsonObject r = repo(name, releases);
    r.insert("rules", QJsonObject{{"text", rules}});
    if (latestTag.isEmpty()) {
        r.insert("latestRelease", QJsonValue());
    } else {
        QJsonArray nodes;
        for (const QString &file : files)
            nodes.append(QJsonObject{{"name", file}, {"url", "https://example.test/" + file},
                                     {"size", 100}});
        r.insert("latestRelease",
                 QJsonObject{{"tagName", latestTag},
                             {"publishedAt", "2026-12-10T10:00:00Z"},
                             {"url", "https://github.com/o/" + name + "/releases/tag/" + latestTag},
                             {"files", QJsonObject{{"nodes", nodes}}}});
    }
    return r;
}

QJsonObject page(const QJsonArray &repos, bool next = false)
{
    return QJsonObject{
        {"repositoryOwner",
         QJsonObject{{"repositories",
                      QJsonObject{{"totalCount", 386},
                                  {"pageInfo", QJsonObject{{"hasNextPage", next},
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
        // For the progress: the owner's total, and every repository on the page (archived too).
        QCOMPARE(p.totalCount, 386);
        QCOMPARE(p.read, 6);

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

    void personalRulesProjects()
    {
        const QString early = "version: 0.6.0\nstage: early   # early: merge locally\n";
        const QString established = "# record\nstage: established\nlanguage: rust\n";
        const Discovery::Page p = Discovery::parsePage(
            page({// An app with update.json keeps its stage and is no project.
                  rulesRepo("favdir", {release("v1.13.0", true)}, established, "v1.13.0", {}),
                  // An Android app without update.json, its files telling the platform.
                  rulesRepo("cooking-clock", {release("v1.2.1", false)}, early, "v1.2.1",
                            {"SHA256SUMS.txt", "cooking-clock-v1.2.1.apk"}),
                  // No release yet.
                  rulesRepo("songdb-poc1", {}, early, {}, {}),
                  // An old tag the parser does not take.
                  rulesRepo("peopleface", {release("v1.26", false)}, early, "v1.26",
                            {"peopleface-1.26-release.apk", "peopleface-1.26.ipa",
                             "peopleface-setup.exe"}),
                  // No rules file and no update.json: not listed at all.
                  repo("scratch", {release("v1.0.0", false)})}),
            "o", false);
        QCOMPARE(p.candidates.size(), 1);
        QCOMPARE(p.candidates[0].entry.stage, QString("established"));
        QVERIFY(p.candidates[0].entry.updateCheck);
        QCOMPARE(p.projects.size(), 3);

        const AppEntry &clock = p.projects[0];
        QCOMPARE(clock.repo, QString("cooking-clock"));
        QCOMPARE(clock.stage, QString("early"));
        QVERIFY(!clock.updateCheck);
        QCOMPARE(clock.status(), AppEntry::Status::NoUpdateCheck);
        QCOMPARE(clock.manifest.version, QString("1.2.1"));
        QCOMPARE(clock.tag, QString("v1.2.1"));
        QVERIFY(clock.manifest.published.isValid());
        QCOMPARE(clock.manifest.url.toString(),
                 QString("https://github.com/o/cooking-clock/releases/tag/v1.2.1"));
        QCOMPARE(clock.platforms(), QStringList({"Android"}));
        QVERIFY(!clock.asset);

        const AppEntry &songdb = p.projects[1];
        QVERIFY(songdb.tag.isEmpty());
        QVERIFY(songdb.manifest.version.isEmpty());
        QCOMPARE(songdb.manifest.url.toString(), QString("https://github.com/o/songdb-poc1/releases"));

        const AppEntry &people = p.projects[2];
        QCOMPARE(people.manifest.version, QString("1.26"));
        QCOMPARE(people.platforms(), QStringList({"Windows", "Android", "iOS"}));

        // Even an installed copy does not make a project installable.
        AppEntry installed = clock;
        installed.installedVersion = "1.0.0";
        QCOMPARE(installed.status(), AppEntry::Status::NoUpdateCheck);
    }

    void stageAndPlatform()
    {
        QCOMPARE(Discovery::stageOf("stage: early"), QString("early"));
        QCOMPARE(Discovery::stageOf("a: 1\nstage:   Established  # pr\n"), QString("established"));
        QCOMPARE(Discovery::stageOf("# stage: early\nversion: 1"), QString());
        QCOMPARE(Discovery::stageOf(""), QString());

        QCOMPARE(Discovery::platformOf("x-1.0.apk"), QString("android"));
        QCOMPARE(Discovery::platformOf("X.AAB"), QString("android"));
        QCOMPARE(Discovery::platformOf("x-ios.ipa"), QString("ios"));
        QCOMPARE(Discovery::platformOf("x-setup.exe"), QString("windows-x86_64"));
        QCOMPARE(Discovery::platformOf("x.msi"), QString("windows-x86_64"));
        QCOMPARE(Discovery::platformOf("x-macos.dmg"), QString("macos"));
        QCOMPARE(Discovery::platformOf("x_amd64.deb"), QString("linux"));
        QCOMPARE(Discovery::platformOf("X-x86_64.AppImage"), QString("linux"));
        QCOMPARE(Discovery::platformOf("SHA256SUMS.txt"), QString());
        QCOMPARE(Discovery::platformOf("x-ios-simulator.zip"), QString());
        QCOMPARE(Discovery::platformOf("update.json"), QString());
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
