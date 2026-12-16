#include "core/ReleaseStream.h"

#include <QTest>

class TestReleaseStream : public QObject
{
    Q_OBJECT

private slots:
    void parseTag_data()
    {
        QTest::addColumn<QString>("tag");
        QTest::addColumn<bool>("valid");
        QTest::addColumn<QString>("stream");
        QTest::addColumn<QString>("version");
        QTest::newRow("plain") << "v1.13.0" << true << "" << "1.13.0";
        QTest::newRow("upper V") << "V2.0.0" << true << "" << "2.0.0";
        QTest::newRow("prerelease") << "v1.0.0-rc.1" << true << "" << "1.0.0-rc.1";
        QTest::newRow("tool") << "rrapps/v0.1.0" << true << "rrapps" << "0.1.0";
        QTest::newRow("nested") << "tools/x/v3.2.1" << true << "tools/x" << "3.2.1";
        QTest::newRow("go module tag") << "go/updatecheck/v0.3.0" << true << "go/updatecheck"
                                       << "0.3.0";
        QTest::newRow("no v") << "1.2.0" << false << "" << "";
        QTest::newRow("short") << "v1.2" << false << "" << "";
        QTest::newRow("words") << "nightly" << false << "" << "";
    }

    void parseTag()
    {
        QFETCH(QString, tag);
        QFETCH(bool, valid);
        QFETCH(QString, stream);
        QFETCH(QString, version);
        const auto parsed = ReleaseStream::parseTag(tag);
        QCOMPARE(parsed.has_value(), valid);
        if (parsed) {
            QCOMPARE(parsed->stream, stream);
            QCOMPARE(parsed->version, version);
        }
    }

    void displayName()
    {
        using ReleaseStream::displayName;
        QCOMPARE(displayName("favdir", "", {"favdir-1.13.0-macos.dmg", "favdir-1.13.0-win64.exe"}),
                 QStringLiteral("favdir"));
        QCOMPARE(displayName("karaokemachine", "",
                             {"KaraokeMachine-1.34.0-setup.exe", "KaraokeMachine-1.34.0.dmg"}),
                 QStringLiteral("KaraokeMachine"));
        QCOMPARE(displayName("pianomachine", "",
                             {"pianomachine-setup-1.26.0.exe", "pianomachine-1.26.0.dmg"}),
                 QStringLiteral("pianomachine"));
        QCOMPARE(displayName("repo", "", {"a-1.0.0.exe", "b-1.0.0.dmg"}), QStringLiteral("repo"));
        QCOMPARE(displayName("repo", "", {"setup.exe"}), QStringLiteral("repo"));
        QCOMPARE(displayName("repo", "", {}), QStringLiteral("repo"));
        QCOMPARE(displayName("personal-ai-shared", "rrapps", {"x-1.0.0.exe"}),
                 QStringLiteral("rrapps"));
        QCOMPARE(displayName("r", "tools/x", {}), QStringLiteral("x"));
    }
};

QTEST_GUILESS_MAIN(TestReleaseStream)
#include "tst_releasestream.moc"
