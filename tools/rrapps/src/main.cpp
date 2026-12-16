#include "core/Catalog.h"
#include "platform/SingleInstance.h"
#include "ui/Icons.h"
#include "ui/Installer.h"
#include "ui/LoginItem.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QNetworkAccessManager>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("rrapps"));
    QApplication::setOrganizationName(QStringLiteral("rrapps"));
    QApplication::setApplicationVersion(QStringLiteral(RRAPPS_VERSION));
    QApplication::setWindowIcon(Icons::appIcon());
    QApplication::setQuitOnLastWindowClosed(false);

    SingleInstance instance;
    if (!instance.start())
        return 0;

    QNetworkAccessManager network;
    Catalog catalog(&network);
    Installer installer(&catalog, &network);
    MainWindow window(&catalog, &installer);
    QObject::connect(&instance, &SingleInstance::showRequested, &window, &MainWindow::showAndFocus);

    catalog.refresh();

    // Starting at sign-in keeps rrapps in the tray. Windows passes --hidden; macOS passes no
    // arguments, so LoginItem reads it from the launch event.
    const bool hidden = app.arguments().contains(QStringLiteral("--hidden"));
    LoginItem::whenLaunched([&window, hidden](bool atSignIn) {
        if (!hidden && !atSignIn)
            window.showAndFocus();
        else
            window.hideToTray();
    });
    return app.exec();
}
