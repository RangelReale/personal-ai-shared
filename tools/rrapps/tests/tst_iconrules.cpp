#include "core/IconRules.h"

#include <QTest>

// The trees below are the icon-like files of real repositories, plus distractors.
class TestIconRules : public QObject
{
    Q_OBJECT

private slots:
    void pick_data()
    {
        QTest::addColumn<QStringList>("paths");
        QTest::addColumn<QString>("app");
        QTest::addColumn<QString>("repo");
        QTest::addColumn<QString>("expected");

        QTest::newRow("favdir") << QStringList{"resources/favdir.icns", "resources/favdir.ico",
                                               "docs/screenshot.png", "src/ui/Icons.cpp"}
                                << "favdir" << "favdir" << "resources/favdir.ico";
        QTest::newRow("karaokemachine")
            << QStringList{"icon/icon-1024.png", "icon/icon-128.png", "icon/icon-16.png",
                           "icon/icon-256.png", "icon/icon-512.png",
                           "icon/karaokemachine-bar.png", "icon/karaokemachine-stream-128.png"}
            << "KaraokeMachine" << "karaokemachine" << "icon/icon-256.png";
        QTest::newRow("pianomachine")
            << QStringList{"icon/pianomachine-1024.png", "icon/pianomachine-256.png",
                           "icon/pianomachine.ico", "icon/pm-library-256.png",
                           "icon/pm-library.ico", "icon/pm-pack-256.png",
                           "ports/machine/android/app/src/main/res/mipmap-xxxhdpi/ic_launcher.png"}
            << "PianoMachine" << "pianomachine" << "icon/pianomachine-256.png";
        QTest::newRow("mirantepages")
            << QStringList{"extension/icons/icon-128.png", "extension/icons/icon-16.png",
                           "resources/app/icons/mirantepages-128.png",
                           "resources/app/icons/mirantepages-256.png",
                           "resources/app/icons/mirantepages-16.png"}
            << "MirantePages" << "mirantepages" << "resources/app/icons/mirantepages-256.png";
        QTest::newRow("midibt-home android")
            << QStringList{"android/app/src/main/res/mipmap-hdpi/ic_launcher.png",
                           "android/app/src/main/res/mipmap-xxxhdpi/ic_launcher.png",
                           "android/app/src/main/res/mipmap-xxxhdpi/ic_launcher_foreground.png",
                           "android/app/src/main/res/mipmap-xxxhdpi/ic_launcher_background.png",
                           "android/app/src/main/res/mipmap-mdpi/ic_launcher.png"}
            << "midibt-home" << "midibt-home"
            << "android/app/src/main/res/mipmap-xxxhdpi/ic_launcher.png";
        QTest::newRow("ticktapdrum")
            << QStringList{"apps/dm-desktop/assets/icon-1024.png",
                           "apps/dm-desktop/assets/icon-256.png", "apps/dm-desktop/assets/icon.ico",
                           "crates/dm-ui/assets/logo-256.png", "docs/icon/ticktapdrum.svg",
                           "ports/android/app/src/main/res/mipmap-hdpi/ic_launcher_monochrome.png"}
            << "TickTapDrum" << "ticktapdrum" << "apps/dm-desktop/assets/icon-256.png";
        QTest::newRow("icon-email-check")
            << QStringList{"resources/app/app.icns", "resources/app/app.ico",
                           "resources/icons/app.svg", "resources/icons/tray.svg",
                           "resources/icons/tray-unread.png"}
            << "icon-email-check" << "icon-email-check" << "resources/app/app.ico";
        QTest::newRow("qgpui")
            << QStringList{"apps/qgpui/icons/macos/qgpui-256.png", "apps/qgpui/icons/qgpui-128.png",
                           "apps/qgpui/icons/qgpui-256.png", "apps/qgpui/icons/qgpui-16.png"}
            << "QGPUI" << "qgpui" << "apps/qgpui/icons/qgpui-256.png";
        QTest::newRow("rrapps in personal-ai-shared")
            << QStringList{"tools/rrapps/resources/rrapps.ico", "tools/rrapps/resources/rrapps.icns",
                           "cpp/update-check/tests/data/icon.png"}
            << "rrapps" << "personal-ai-shared" << "tools/rrapps/resources/rrapps.ico";
        QTest::newRow("nothing") << QStringList{"README.md", "docs/screenshot.png", "img/photo.png"}
                                 << "x" << "x" << "";
    }

    void pick()
    {
        QFETCH(QStringList, paths);
        QFETCH(QString, app);
        QFETCH(QString, repo);
        QFETCH(QString, expected);
        QCOMPARE(IconRules::pick(paths, app, repo), expected);
    }

    void excluded()
    {
        QVERIFY(IconRules::score("tests/icon.png", "a", "a") < 0);
        QVERIFY(IconRules::score("res/drawable/icon.png", "a", "a") < 0);
        QVERIFY(IconRules::score("icons/tray.png", "a", "a") < 0);
        QVERIFY(IconRules::score("icons/a.svg", "a", "a") < 0);
        QVERIFY(IconRules::score("icons/a.png", "a", "a") >= 0);
    }
};

QTEST_GUILESS_MAIN(TestIconRules)
#include "tst_iconrules.moc"
