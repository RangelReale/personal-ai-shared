// Runs a real refresh against GitHub, waits for the icons, prints what it found and saves the
// window as a PNG (docs/screenshot.png), without showing it on screen. Point
// RRAPPS_SETTINGS_FILE and RRAPPS_CACHE_DIR at scratch files so a trial run leaves the real
// settings alone:
//
//   cmake --build --preset windows --target make_screenshot
//   build/windows/bin/Release/make_screenshot docs/screenshot.png [loading.png]
//
// With a second file, it also saves the window while the first page of repositories is in, to
// check the loading panel.

#include "core/Catalog.h"
#include "core/IconCache.h"
#include "ui/Icons.h"
#include "ui/Installer.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QTimer>

#include <cstdio>

namespace {

const char *statusText(AppEntry::Status status)
{
    switch (status) {
    case AppEntry::Status::UpdateAvailable: return "update";
    case AppEntry::Status::NotInstalled: return "not installed";
    case AppEntry::Status::Installed: return "installed";
    case AppEntry::Status::NoAsset: return "no asset";
    case AppEntry::Status::NoUpdateCheck: return "no update check";
    }
    return "?";
}

void wait(int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("rrapps"));
    QApplication::setOrganizationName(QStringLiteral("rrapps"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setWindowIcon(Icons::appIcon());
    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("screenshot.png");
    const QString loading = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();

    QNetworkAccessManager network;
    Catalog catalog(&network);
    Installer installer(&catalog, &network);
    MainWindow window(&catalog, &installer);
    window.resize(760, 680);
    // Laid out and painted with the real platform's fonts, but never on screen.
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();

    bool done = false;
    QObject::connect(&catalog, &Catalog::changed, [&done] { done = true; });
    bool grabbed = loading.isEmpty();
    QObject::connect(&catalog, &Catalog::progressChanged, [&] {
        if (grabbed || catalog.progress().repositories == 0)
            return;
        grabbed = true;
        window.grab().save(loading);
        std::printf("wrote %s (%d of %d repositories)\n", qPrintable(loading),
                    catalog.progress().repositories, catalog.progress().repositoriesTotal);
    });
    catalog.refresh();
    QElapsedTimer timer;
    timer.start();
    while (!done && timer.elapsed() < 120000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (!done) {
        std::fprintf(stderr, "refresh did not finish\n");
        return 1;
    }
    wait(15000);  // icons

    for (const AppEntry &a : catalog.apps()) {
        std::printf("%-22s %-14s installed=%-12s latest=%-10s %s%s icon=%s\n", qPrintable(a.name),
                    statusText(a.status()), qPrintable(a.installedVersion.isEmpty() ? "-" : a.installedVersion),
                    qPrintable(a.manifest.version), qPrintable(a.id()), a.isPrivate ? " (private)" : "",
                    qPrintable(catalog.icons()->iconPath(a.id()).isEmpty() ? "-" : "yes"));
    }
    for (const QString &e : catalog.errors())
        std::printf("error: %s\n", qPrintable(e));

    wait(500);
    if (!window.grab().save(out)) {
        std::fprintf(stderr, "cannot write %s\n", qPrintable(out));
        return 1;
    }
    std::printf("wrote %s\n", qPrintable(out));
    return 0;
}
