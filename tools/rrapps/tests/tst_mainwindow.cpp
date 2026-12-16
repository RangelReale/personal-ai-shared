#include "core/Catalog.h"
#include "ui/AppRow.h"
#include "ui/Installer.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace uc = shared::update_check;

class TestMainWindow : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QNetworkAccessManager m_network;
    QByteArray m_setup = "pretend setup";

    AppEntry app(const QString &repo, const QString &version)
    {
        AppEntry e;
        e.owner = "o";
        e.repo = repo;
        e.name = repo;
        e.tag = "v" + version;
        e.manifest.version = version;
        e.manifest.notes = "### Added\n\n- things";
        e.manifest.url = QUrl("https://github.com/o/" + repo + "/releases/tag/v" + version);
        QFile f(m_dir.filePath("src-" + repo + ".exe"));
        if (!f.open(QIODevice::WriteOnly))
            qFatal("cannot write %s", qPrintable(f.fileName()));
        f.write(m_setup);
        f.close();
        e.asset = uc::Asset{"windows-x86_64", repo + "-" + version + "-win64.exe",
                            QUrl::fromLocalFile(f.fileName()), m_setup.size(),
                            QString::fromLatin1(QCryptographicHash::hash(
                                m_setup, QCryptographicHash::Sha256).toHex())};
        return e;
    }

    // An app whose release has downloads only for `keys` (android, ios...).
    AppEntry otherPlatform(const QString &repo, const QStringList &keys)
    {
        AppEntry e;
        e.owner = "o";
        e.repo = repo;
        e.name = repo;
        e.tag = "v2.0.0";
        e.manifest.version = "2.0.0";
        e.manifest.url = QUrl("https://github.com/o/" + repo + "/releases/tag/v2.0.0");
        for (const QString &key : keys)
            e.manifest.assets[key] = uc::Asset{key, repo + "-2.0.0-" + key,
                                               QUrl("https://example.test/" + key), 1, {}};
        return e;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("RRAPPS_SETTINGS_FILE", m_dir.filePath("settings.ini").toUtf8());
        qputenv("RRAPPS_CACHE_DIR", m_dir.filePath("cache").toUtf8());
    }

    void progressText()
    {
        Discovery::Progress p;
        QCOMPARE(MainWindow::progressText(p, false), QStringLiteral("Connecting to GitHub…"));
        p.repositories = 50;
        p.repositoriesTotal = 386;
        QCOMPARE(MainWindow::progressText(p, false), QStringLiteral("Read 50 of 386 repositories"));
        p.releases = 3;
        p.releasesTotal = 8;
        QCOMPARE(MainWindow::progressText(p, false),
                 QStringLiteral("Read 50 of 386 repositories · 3 of 8 release files"));
        QCOMPARE(MainWindow::progressText(p, true),
                 QStringLiteral("Checking which apps are installed…"));
    }

    void panelWhileTheListIsEmpty()
    {
        Catalog catalog(&m_network, [] { return QList<InstalledApp>{}; });
        catalog.settings().owners.clear();  // no network: the scan ends at once with nothing
        Installer installer(&catalog, &m_network);
        MainWindow window(&catalog, &installer);
        QVERIFY(window.messagePanel()->isVisibleTo(&window));

        // Loading: the panel says so, instead of an empty window.
        QSignalSpy changed(&catalog, &Catalog::changed);
        catalog.refresh();
        QVERIFY(catalog.isRefreshing());
        QCOMPARE(window.messageTitle()->text(), QStringLiteral("Looking for your apps on GitHub…"));
        QCOMPARE(window.messageDetail()->text(), QStringLiteral("Connecting to GitHub…"));

        QVERIFY(changed.wait(10000));
        QVERIFY(!catalog.isRefreshing());
        QVERIFY(window.messagePanel()->isVisibleTo(&window));
        QCOMPARE(window.messageTitle()->text(), QStringLiteral("No apps found"));

        // Apps found: the list replaces the panel.
        catalog.setApps({app("favdir", "1.13.0")});
        QVERIFY(!window.messagePanel()->isVisibleTo(&window));
        QVERIFY(window.row("o/favdir"));
    }

    void listSectionsFilterInstall()
    {
        QList<InstalledApp> installed{{"favdir", "1.12.0"}, {"qgpui", "1.7.0"}};
        Catalog catalog(&m_network, [&installed] { return installed; });
        Installer installer(&catalog, &m_network);
        installer.setDownloadFolder(m_dir.filePath("downloads"));
        QStringList launched;
        installer.setLauncher([&launched](const QString &path) {
            launched << path;
            return true;
        });
        // Records the cleanup instead of deleting, so the second install below can reuse the file.
        QStringList cleaned;
        installer.setCleaner([&cleaned](const QString &path, const QString &,
                                        std::function<void(bool)> done) {
            cleaned << path;
            done(true);
        });
        MainWindow window(&catalog, &installer);
        catalog.setApps({app("favdir", "1.13.0"), app("qgpui", "1.7.0"), app("pianomachine", "1.0.0")});

        AppRow *favdir = window.row("o/favdir");
        QVERIFY(favdir);
        QVERIFY(window.row("o/qgpui"));
        QVERIFY(window.row("o/pianomachine"));
        QCOMPARE(favdir->actionButton()->text(), QStringLiteral("Upgrade"));
        QCOMPARE(window.row("o/pianomachine")->actionButton()->text(), QStringLiteral("Install"));
        QVERIFY(window.row("o/qgpui")->actionButton()->isHidden());
        QVERIFY(window.statusLabel()->text().contains("3 app"));

        // The tray menu offers the one upgrade.
        QStringList trayItems;
        for (QAction *a : window.trayMenu()->actions())
            trayItems << a->text();
        QVERIFY(trayItems.contains("Upgrade favdir to 1.13.0"));

        window.filter()->setText("piano");
        QVERIFY(favdir->isHidden());
        QVERIFY(!window.row("o/pianomachine")->isHidden());
        window.filter()->clear();
        QVERIFY(!favdir->isHidden());

        // Upgrade: downloads, checks, opens.
        QSignalSpy done(&installer, &Installer::launched);
        QTest::mouseClick(favdir->actionButton(), Qt::LeftButton);
        QVERIFY(done.wait(10000));
        QCOMPARE(launched.size(), 1);
        QVERIFY(launched.first().endsWith("favdir-1.13.0-win64.exe"));
        QVERIFY(!installer.isBusy("o/favdir"));
        QVERIFY(installer.isPending("o/favdir"));

        // A scan before the installer finished leaves the download alone.
        catalog.rescanInstalled();
        QVERIFY(cleaned.isEmpty());
        QVERIFY(installer.isPending("o/favdir"));

        // The installer finished: the next scan moves favdir to Installed, and the download
        // (on macOS, with its disk image ejected) is cleaned up, once.
        QSignalSpy cleanedUp(&installer, &Installer::cleanedUp);
        installed[0].version = "1.13.0";
        catalog.rescanInstalled();
        QVERIFY(window.row("o/favdir")->actionButton()->isHidden());
        QCOMPARE(catalog.updateCount(), 0);
        QCOMPARE(cleaned, QStringList{launched.first()});
        QCOMPARE(cleanedUp.count(), 1);
        QVERIFY(!installer.isPending("o/favdir"));
        catalog.rescanInstalled();
        QCOMPARE(cleaned.size(), 1);

        // A second install uses the verified file again.
        launched.clear();
        catalog.setApps({app("favdir", "1.13.0")});
        installer.install(*catalog.find("o/favdir"));
        QVERIFY(done.wait(10000));
        QCOMPARE(launched.size(), 1);
    }

    void otherPlatformsAreListedOnly()
    {
        Catalog catalog(&m_network, [] { return QList<InstalledApp>{}; });
        Installer installer(&catalog, &m_network);
        installer.setLauncher([](const QString &) { return true; });
        MainWindow window(&catalog, &installer);
        catalog.setApps({otherPlatform("phoneapp", {"android"}),
                         otherPlatform("mobile", {"ios", "android"})});

        AppRow *phone = window.row("o/phoneapp");
        QVERIFY(phone);
        QVERIFY(phone->actionButton()->isHidden());
        QStringList texts;
        for (QLabel *label : phone->findChildren<QLabel *>())
            texts << label->text();
        QVERIFY2(texts.contains("For Android"), qPrintable(texts.join(" | ")));
        texts.clear();
        for (QLabel *label : window.row("o/mobile")->findChildren<QLabel *>())
            texts << label->text();
        QVERIFY2(texts.contains("For Android, iOS"), qPrintable(texts.join(" | ")));

        // Never offered as an upgrade, in the list or the tray.
        QCOMPARE(catalog.updateCount(), 0);
        for (QAction *a : window.trayMenu()->actions())
            QVERIFY(!a->text().startsWith("Upgrade"));
        bool section = false;
        for (QLabel *label : window.findChildren<QLabel *>())
            section = section || label->text() == "Other platforms (2)";
        QVERIFY(section);

        // Even asked directly, the installer has nothing to download.
        QSignalSpy busy(&installer, &Installer::busyChanged);
        installer.install(*catalog.find("o/phoneapp"));
        QCOMPARE(busy.count(), 0);
    }

    void projectsWithoutUpdateCheck()
    {
        Catalog catalog(&m_network, [] { return QList<InstalledApp>{}; });
        Installer installer(&catalog, &m_network);
        installer.setLauncher([](const QString &) { return true; });
        MainWindow window(&catalog, &installer);
        AppEntry project = otherPlatform("cooking-clock", {"android"});
        project.updateCheck = false;
        project.stage = "early";
        AppEntry empty;
        empty.owner = "o";
        empty.repo = empty.name = "songdb-poc1";
        empty.updateCheck = false;
        empty.stage = "established";
        catalog.setApps({project, empty});

        AppRow *row = window.row("o/cooking-clock");
        QVERIFY(row);
        QVERIFY(row->actionButton()->isHidden());
        QStringList texts;
        for (QLabel *label : row->findChildren<QLabel *>())
            texts << label->text();
        QVERIFY2(texts.contains("For Android"), qPrintable(texts.join(" | ")));
        QVERIFY2(texts.contains("2.0.0"), qPrintable(texts.join(" | ")));
        bool stage = false;
        for (const QString &t : std::as_const(texts))
            stage = stage || t.contains("early");
        QVERIFY2(stage, qPrintable(texts.join(" | ")));

        texts.clear();
        for (QLabel *label : window.row("o/songdb-poc1")->findChildren<QLabel *>())
            texts << label->text();
        bool noReleases = false;
        for (const QString &t : std::as_const(texts))
            noReleases = noReleases || t.contains("No releases");
        QVERIFY2(noReleases, qPrintable(texts.join(" | ")));

        bool section = false;
        for (QLabel *label : window.findChildren<QLabel *>())
            section = section || label->text() == "Without update check (2)";
        QVERIFY(section);
        QCOMPARE(catalog.updateCount(), 0);
    }

    void tamperedDownloadIsNotOpened()
    {
        Catalog catalog(&m_network, [] { return QList<InstalledApp>{}; });
        Installer installer(&catalog, &m_network);
        installer.setDownloadFolder(m_dir.filePath("downloads2"));
        bool opened = false;
        installer.setLauncher([&opened](const QString &) { return opened = true; });
        AppEntry entry = app("evil", "1.0.0");
        entry.asset->sha256 = QString(64, 'a');
        QSignalSpy failed(&installer, &Installer::failed);
        installer.install(entry);
        QVERIFY(failed.wait(10000));
        QVERIFY(!opened);
    }
};

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
