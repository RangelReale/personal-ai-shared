#include "core/Catalog.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace uc = shared::update_check;

namespace {

AppEntry app(const QString &repo, const QString &version, bool asset = true,
             const QString &stream = {})
{
    AppEntry e;
    e.owner = "o";
    e.repo = repo;
    e.stream = stream;
    e.name = stream.isEmpty() ? repo : stream;
    e.tag = (stream.isEmpty() ? QString() : stream + "/") + "v" + version;
    e.manifest.version = version;
    e.manifest.url = QUrl("https://github.com/o/" + repo + "/releases/tag/" + e.tag);
    if (asset)
        e.asset = uc::Asset{"windows-x86_64", repo + "-" + version + "-win64.exe",
                            QUrl("https://example.test/" + repo), 10, {}};
    return e;
}

} // namespace

class TestCatalog : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QNetworkAccessManager m_network;
    QList<InstalledApp> m_installed;

    Catalog::Scanner scanner()
    {
        return [this] { return m_installed; };
    }

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        QFile::remove(m_dir.filePath("settings.ini"));
        qputenv("RRAPPS_SETTINGS_FILE", m_dir.filePath("settings.ini").toUtf8());
        qputenv("RRAPPS_CACHE_DIR", m_dir.filePath("cache").toUtf8());
        QCoreApplication::setApplicationName("rrapps");
        QCoreApplication::setApplicationVersion("0.2.0");
        m_installed = {{"favdir", "1.12.0"}, {"QGPUI 1.7.0", "1.7.0"}, {"Mirante Pages", "1.10.0"}};
    }

    void statuses()
    {
        Catalog catalog(&m_network, scanner());
        catalog.setApps({app("favdir", "1.13.0"), app("qgpui", "1.7.0"), app("pianomachine", "1.0.0"),
                         app("linuxonly", "1.0.0", false), app("mirantepages", "1.10.0", false),
                         app("personal-ai-shared", "0.2.0", true, "rrapps")});
        using S = AppEntry::Status;
        QCOMPARE(catalog.find("o/favdir")->status(), S::UpdateAvailable);
        QCOMPARE(catalog.find("o/favdir")->installedVersion, QStringLiteral("1.12.0"));
        QCOMPARE(catalog.find("o/qgpui")->status(), S::Installed);
        QCOMPARE(catalog.find("o/pianomachine")->status(), S::NotInstalled);
        QCOMPARE(catalog.find("o/linuxonly")->status(), S::NoAsset);
        // Installed and current: no download needed, so it is just installed.
        QCOMPARE(catalog.find("o/mirantepages")->status(), S::Installed);
        // rrapps itself: the running version.
        QCOMPARE(catalog.find("o/personal-ai-shared#rrapps")->installedVersion,
                 QStringLiteral("0.2.0"));
        QCOMPARE(catalog.updateCount(), 1);
    }

    void rescanAndOverride()
    {
        Catalog catalog(&m_network, scanner());
        catalog.setApps({app("favdir", "1.13.0"), app("pianomachine", "1.0.0")});
        QSignalSpy changed(&catalog, &Catalog::changed);

        catalog.rescanInstalled();
        QCOMPARE(changed.count(), 0);  // nothing moved

        m_installed[0].version = "1.13.0";
        catalog.rescanInstalled();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(catalog.find("o/favdir")->status(), AppEntry::Status::Installed);

        m_installed.append(InstalledApp{"Piano Machine Studio", "0.9.0"});
        catalog.setInstalledName("o/pianomachine", "Piano Machine Studio");
        QCOMPARE(catalog.find("o/pianomachine")->installedVersion, QStringLiteral("0.9.0"));
        QCOMPARE(catalog.find("o/pianomachine")->status(), AppEntry::Status::UpdateAvailable);

        // The override survives a restart.
        Catalog again(&m_network, scanner());
        QCOMPARE(again.installedName("o/pianomachine"), QStringLiteral("Piano Machine Studio"));
    }

    void notifiesOnce()
    {
        {
            Catalog catalog(&m_network, scanner());
            catalog.setApps({app("favdir", "1.13.0"), app("pianomachine", "1.0.0")});
            QCOMPARE(catalog.takeNewUpdates().size(), 1);
            QCOMPARE(catalog.takeNewUpdates().size(), 0);
        }
        Catalog catalog(&m_network, scanner());
        catalog.setApps({app("favdir", "1.13.0")});
        QCOMPARE(catalog.takeNewUpdates().size(), 0);  // remembered across runs
        catalog.setApps({app("favdir", "1.14.0")});
        QCOMPARE(catalog.takeNewUpdates().size(), 1);  // a newer version notifies again
    }

    void platforms()
    {
        AppEntry e = app("x", "1.0.0", false);
        for (const QString &key : {"ios", "android", "macos", "windows-x86_64", "windows-aarch64",
                                   "freebsd-x86_64"})
            e.manifest.assets[key] = uc::Asset{key, {}, QUrl("https://example.test/" + key), 1, {}};
        QCOMPARE(e.platforms(), QStringList({"Windows", "macOS", "Android", "iOS", "freebsd-x86_64"}));
    }

    void settingsRoundTrip()
    {
        {
            Catalog catalog(&m_network, scanner());
            QCOMPARE(catalog.settings().owners, QStringList({"RangelReale", "rrgmc"}));
            catalog.settings().owners = {"someone"};
            catalog.settings().refreshMinutes = 2;  // below the minimum
            catalog.settings().useGhCli = false;
            catalog.saveSettings();
        }
        Catalog catalog(&m_network, scanner());
        QCOMPARE(catalog.settings().owners, QStringList({"someone"}));
        QCOMPARE(catalog.settings().refreshMinutes, 5);
        QCOMPARE(catalog.settings().useGhCli, false);
    }
};

QTEST_GUILESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
