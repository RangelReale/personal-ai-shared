#include "core/InstalledApps.h"

#include <QTest>

class TestInstalledApps : public QObject
{
    Q_OBJECT

private slots:
    void normalize_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("expected");
        QTest::newRow("plain") << "favdir" << "favdir";
        QTest::newRow("spaces") << "Mirante Pages" << "mirantepages";
        QTest::newRow("hyphen") << "midibt-home" << "midibthome";
        QTest::newRow("inno version") << "QGPUI 1.7.0" << "qgpui";
        QTest::newRow("inno 'version'") << "TickTapDrum version 1.8.0" << "ticktapdrum";
        QTest::newRow("prerelease") << "MIDIBT Home 0.1.1-rc.1" << "midibthome";
        QTest::newRow("digits in name") << "app2device" << "app2device";
    }

    void normalize()
    {
        QFETCH(QString, name);
        QFETCH(QString, expected);
        QCOMPARE(InstalledApps::normalize(name), expected);
    }

    void findVersion()
    {
        // As Apps > Installed apps lists them on a real machine.
        const QList<InstalledApp> installed{
            {"CK Karaoke", "1.10.0"},
            {"favdir", "1.13.0"},
            {"Mirante Pages", "1.10.0"},
            {"KaraokeMachine 1.29.1", "1.29.1"},
            {"MIDIBT Home", "0.1.1-rc.1"},
            {"TickTapDrum version 1.8.0", "1.8.0"},
            {"QGPUI 1.7.0", "1.7.0"},
            {"Something", ""},
        };
        using InstalledApps::findVersion;
        QCOMPARE(findVersion(installed, {"favdir", "favdir"}), QStringLiteral("1.13.0"));
        QCOMPARE(findVersion(installed, {"KaraokeMachine", "karaokemachine"}),
                 QStringLiteral("1.29.1"));
        QCOMPARE(findVersion(installed, {"midibt-home", "midibt-home"}), QStringLiteral("0.1.1-rc.1"));
        QCOMPARE(findVersion(installed, {"mirantepages"}), QStringLiteral("1.10.0"));
        QCOMPARE(findVersion(installed, {"ck-karaoke"}), QStringLiteral("1.10.0"));
        QCOMPARE(findVersion(installed, {"qgpui"}), QStringLiteral("1.7.0"));
        QCOMPARE(findVersion(installed, {"pianomachine"}), QString());
        QCOMPARE(findVersion(installed, {"something"}), QString());  // no version: not counted
        QCOMPARE(findVersion(installed, {"", "favdir"}), QStringLiteral("1.13.0"));
    }
};

QTEST_GUILESS_MAIN(TestInstalledApps)
#include "tst_installedapps.moc"
