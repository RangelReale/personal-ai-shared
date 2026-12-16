#include "core/Catalog.h"
#include "core/LocalClones.h"
#include "core/Settings.h"
#include "ui/AppRow.h"

#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestLocalClones : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QNetworkAccessManager m_network;

    // Makes `path` (below `root`) a clone whose origin is `url`; an empty url: no origin.
    static void clone(const QString &root, const QString &path, const QString &url)
    {
        const QString git = root + QLatin1Char('/') + path + QStringLiteral("/.git");
        QVERIFY(QDir().mkpath(git));
        QFile config(git + QStringLiteral("/config"));
        QVERIFY(config.open(QIODevice::WriteOnly | QIODevice::Text));
        config.write("[core]\n\trepositoryformatversion = 0\n");
        if (!url.isEmpty())
            config.write(QStringLiteral("[remote \"origin\"]\n\turl = %1\n"
                                        "\tfetch = +refs/heads/*:refs/remotes/origin/*\n")
                             .arg(url)
                             .toUtf8());
    }

    // A tree with clones where the walk must and must not find them.
    QString makeTree(const QString &name)
    {
        const QString root = m_dir.filePath(name);
        clone(root, "rrgmc/favdir", "git@github.com:rrgmc/favdir.git");
        clone(root, "work/deeper/shared", "https://github.com/RangelReale/personal-ai-shared");
        clone(root, "dist", "https://github.com/rrgmc/dist.git");  // a clone under a skipped name
        clone(root, "node_modules/pkg", "https://github.com/rrgmc/in-node-modules");
        clone(root, "build/x", "https://github.com/rrgmc/in-build");
        clone(root, ".hidden/x", "https://github.com/rrgmc/hidden");
        clone(root, "rrgmc/favdir/nested", "https://github.com/rrgmc/nested");  // inside a clone
        clone(root, "gitlab", "git@gitlab.com:rrgmc/favdir.git");
        clone(root, "stranger", "https://github.com/someone/else");
        clone(root, "no-origin", QString());
        clone(root, "1/2/3/4/5/6/deep", "https://github.com/rrgmc/deep");  // past the depth
        // A linked worktree has a .git file, not a folder: not a clone of its own.
        QDir().mkpath(root + "/wt");
        QFile wt(root + "/wt/.git");
        if (wt.open(QIODevice::WriteOnly))
            wt.write("gitdir: ../rrgmc/favdir/.git/worktrees/wt\n");
        return root;
    }

    static QStringList owners() { return {"RangelReale", "rrgmc"}; }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("RRAPPS_SETTINGS_FILE", m_dir.filePath("settings.ini").toUtf8());
        qputenv("RRAPPS_CACHE_DIR", m_dir.filePath("cache").toUtf8());
    }

    void githubRepo_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<QString>("repo");
        QTest::newRow("https") << "https://github.com/rrgmc/favdir" << "rrgmc/favdir";
        QTest::newRow("https .git") << "https://github.com/rrgmc/favdir.git" << "rrgmc/favdir";
        QTest::newRow("https slash") << "https://github.com/rrgmc/favdir/" << "rrgmc/favdir";
        QTest::newRow("https user") << "https://me@github.com/RangelReale/rrapps.git"
                                    << "rangelreale/rrapps";
        QTest::newRow("http") << "http://github.com/o/r" << "o/r";
        QTest::newRow("ssh url") << "ssh://git@github.com/o/r.git" << "o/r";
        QTest::newRow("ssh port 443") << "ssh://git@ssh.github.com:443/o/r.git" << "o/r";
        QTest::newRow("scp") << "git@github.com:RangelReale/personal-ai-shared.git"
                             << "rangelreale/personal-ai-shared";
        QTest::newRow("scp no user") << "github.com:o/r" << "o/r";
        QTest::newRow("host alias") << "git@github.com-work:o/r.git" << "o/r";
        QTest::newRow("www") << "https://www.github.com/o/r" << "o/r";
        QTest::newRow("gitlab") << "git@gitlab.com:o/r.git" << "";
        QTest::newRow("look-alike") << "https://notgithub.com/o/r" << "";
        QTest::newRow("one part") << "https://github.com/o" << "";
        QTest::newRow("three parts") << "https://github.com/o/r/tree" << "";
        QTest::newRow("windows path") << "C:/src/r" << "";
        QTest::newRow("file url") << "file:///srv/git/r.git" << "";
        QTest::newRow("empty") << "" << "";
    }

    void githubRepo()
    {
        QFETCH(QString, url);
        QFETCH(QString, repo);
        QCOMPARE(LocalClones::githubRepo(url), repo);
    }

    void originUrl()
    {
        const QString config =
            "[core]\n\tbare = false\n"
            "[remote \"upstream\"]\n\turl = https://github.com/up/r\n"
            "[branch \"main\"]\n\tremote = origin\n"
            "[remote \"origin\"]\n"
            "\turl = \"git@github.com:o/r.git\" ; the fork\n"
            "\turl = https://github.com/o/second\n";
        QCOMPARE(LocalClones::originUrl(config), QString("git@github.com:o/r.git"));
        QCOMPARE(LocalClones::originUrl("[remote \"upstream\"]\n\turl = x\n"), QString());
        QCOMPARE(LocalClones::originUrl("[Remote \"origin\"]\nURL=https://github.com/o/r # c\n"),
                 QString("https://github.com/o/r"));
    }

    void skippedFolders()
    {
        for (const char *name : {"node_modules", "build", "Build", "target", "dist", "vendor",
                                 ".git", ".venv", "cmake-build-debug", "AppData", "$Recycle.Bin"})
            QVERIFY2(LocalClones::isSkippedFolder(name), name);
        for (const char *name : {"src", "projects", "rrgmc", "favdir", "builder"})
            QVERIFY2(!LocalClones::isSkippedFolder(name), name);
    }

    void scanFindsOnlyListedClones()
    {
        const QString root = makeTree("scan");
        const LocalClones::Result result = LocalClones::scan({root}, owners());
        QVERIFY(result.errors.isEmpty());
        QCOMPARE(result.clones.keys(), QStringList({"rangelreale/personal-ai-shared", "rrgmc/dist",
                                                    "rrgmc/favdir"}));
        QCOMPARE(result.clones.value("rrgmc/favdir"),
                 QStringList{QDir::cleanPath(root + "/rrgmc/favdir")});
        QCOMPARE(result.clones.value("rangelreale/personal-ai-shared"),
                 QStringList{QDir::cleanPath(root + "/work/deeper/shared")});

        // Deeper with a larger limit; a root that is a clone itself; a missing root.
        const LocalClones::Result deep = LocalClones::scan({root}, owners(), 10);
        QVERIFY(deep.clones.contains("rrgmc/deep"));
        const LocalClones::Result self =
            LocalClones::scan({root + "/rrgmc/favdir", m_dir.filePath("missing")}, owners());
        QCOMPARE(self.clones.keys(), QStringList{"rrgmc/favdir"});
        QCOMPARE(self.errors.size(), 1);

        // Two clones of one repository, through overlapping roots, each listed once.
        clone(root, "copy/favdir", "https://github.com/rrgmc/favdir");
        const LocalClones::Result two = LocalClones::scan({root, root + "/copy"}, owners());
        QCOMPARE(two.clones.value("rrgmc/favdir").size(), 2);

        std::atomic_bool cancel{true};
        QVERIFY(LocalClones::scan({root}, owners(), 6, &cancel).clones.isEmpty());
    }

    void scannerRunsOffTheUiThread()
    {
        const QString root = makeTree("thread");
        LocalClones::Scanner scanner;
        QSignalSpy finished(&scanner, &LocalClones::Scanner::finished);
        scanner.start({root}, owners());
        QVERIFY(scanner.isRunning());
        QVERIFY(finished.wait(10000));
        QVERIFY(!scanner.isRunning());
        const auto clones = finished.at(0).at(0).value<LocalClones::Map>();
        QCOMPARE(clones.size(), 3);

        // Destroyed mid-scan: stops and waits, without a crash.
        auto *busy = new LocalClones::Scanner;
        busy->start({root}, owners());
        delete busy;
    }

    void settingsKeepRootsAndClones()
    {
        Settings s;
        s.cloneRoots = {"C:/src", "D:/work"};
        s.clones.insert("rrgmc/favdir", {"C:/src/favdir", "D:/work/favdir"});
        s.save();
        const Settings loaded = Settings::load();
        QCOMPARE(loaded.cloneRoots, s.cloneRoots);
        QCOMPARE(loaded.clones, s.clones);
        // Older settings without the keys load as empty.
        Settings::open()->remove("cloneRoots");
        Settings::open()->remove("clones");
        QVERIFY(Settings::load().cloneRoots.isEmpty());
        QVERIFY(Settings::load().clones.isEmpty());
    }

    void catalogMarksClonedRows()
    {
        const QString root = makeTree("catalog");
        Catalog catalog(&m_network, [] { return QList<InstalledApp>{}; });
        catalog.settings().cloneRoots.clear();
        catalog.settings().clones.clear();
        AppEntry favdir;
        favdir.owner = "rrgmc";
        favdir.repo = favdir.name = "favdir";
        AppEntry tool;  // a stream of a repository: the clone is the repository's
        tool.owner = "RangelReale";
        tool.repo = "personal-ai-shared";
        tool.stream = tool.name = "rrapps";
        AppEntry other;
        other.owner = "rrgmc";
        other.repo = other.name = "not-cloned";
        catalog.setApps({favdir, tool, other});
        QVERIFY(catalog.find("rrgmc/favdir")->clones.isEmpty());

        QSignalSpy scanned(&catalog, &Catalog::clonesScanned);
        catalog.scanClones(root);
        QVERIFY(catalog.isScanningClones());
        QVERIFY(scanned.wait(10000));
        QCOMPARE(scanned.at(0).at(0).toInt(), 3);
        QCOMPARE(catalog.find("rrgmc/favdir")->clones,
                 QStringList{QDir::cleanPath(root + "/rrgmc/favdir")});
        QCOMPARE(catalog.find("RangelReale/personal-ai-shared#rrapps")->clones.size(), 1);
        QVERIFY(catalog.find("rrgmc/not-cloned")->clones.isEmpty());

        // Remembered across starts.
        const Settings saved = Settings::load();
        QCOMPARE(saved.cloneRoots, QStringList{QDir::cleanPath(root)});
        QCOMPARE(saved.clones.size(), 3);

        // A clone deleted since the scan is not offered.
        QVERIFY(QDir(root + "/rrgmc/favdir").removeRecursively());
        catalog.setApps({favdir, tool, other});
        QVERIFY(catalog.find("rrgmc/favdir")->clones.isEmpty());

        // No folders left: every clone is forgotten.
        catalog.setCloneRoots({});
        QVERIFY(catalog.find("RangelReale/personal-ai-shared#rrapps")->clones.isEmpty());
        QVERIFY(Settings::load().clones.isEmpty());
    }

    void rowShowsCloneAndOpenFolder()
    {
        AppEntry entry;
        entry.owner = "rrgmc";
        entry.repo = entry.name = "favdir";
        entry.repoUrl = QUrl("https://github.com/rrgmc/favdir");
        AppRow row;
        row.setEntry(entry, {});
        const auto openFolder = [](QMenu &menu) -> QAction * {
            for (QAction *a : menu.actions()) {
                if (a->text() == "Open folder")
                    return a;
            }
            return nullptr;
        };
        const auto nameText = [&row] {
            QStringList texts;
            for (QLabel *label : row.findChildren<QLabel *>())
                texts << label->text();
            return texts.join(" | ");
        };
        {
            QMenu menu;
            row.fillMenu(&menu);
            QVERIFY(!openFolder(menu));
            QVERIFY(!nameText().contains("cloned"));
        }

        entry.clones = {"C:/src/favdir"};
        row.setEntry(entry, {});
        QVERIFY2(nameText().contains("cloned"), qPrintable(nameText()));
        {
            QMenu menu;
            row.fillMenu(&menu);
            QAction *open = openFolder(menu);
            QVERIFY(open);
            QVERIFY(!open->menu());
            QCOMPARE(open->data().toString(), QString("C:/src/favdir"));
        }

        entry.clones = {"C:/src/favdir", "D:/work/favdir"};
        row.setEntry(entry, {});
        {
            QMenu menu;
            row.fillMenu(&menu);
            QAction *open = openFolder(menu);
            QVERIFY(open && open->menu());
            QStringList paths;
            for (QAction *a : open->menu()->actions())
                paths << a->data().toString();
            QCOMPARE(paths, entry.clones);
        }
    }
};

QTEST_MAIN(TestLocalClones)
#include "tst_localclones.moc"
