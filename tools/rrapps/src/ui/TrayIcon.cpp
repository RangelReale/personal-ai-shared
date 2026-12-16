#include "TrayIcon.h"

#include <QMenu>
#include <QSystemTrayIcon>

class TrayIcon::Private
{
public:
    QSystemTrayIcon *tray = nullptr;
};

bool TrayIcon::isAvailable()
{
    return QSystemTrayIcon::isSystemTrayAvailable();
}

TrayIcon::TrayIcon(const QIcon &icon, const QString &toolTip, QMenu *menu, QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Private>())
{
    d->tray = new QSystemTrayIcon(icon, this);
    d->tray->setToolTip(toolTip);
    d->tray->setContextMenu(menu);
    connect(d->tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger)
                    emit triggered();
            });
    connect(d->tray, &QSystemTrayIcon::messageClicked, this, &TrayIcon::messageClicked);
    d->tray->show();
}

TrayIcon::~TrayIcon() = default;

void TrayIcon::showMessage(const QString &title, const QString &text)
{
    d->tray->showMessage(title, text, QSystemTrayIcon::Information);
}

void TrayIcon::setIcon(const QIcon &icon)
{
    d->tray->setIcon(icon);
}

void TrayIcon::setToolTip(const QString &toolTip)
{
    d->tray->setToolTip(toolTip);
}

void TrayIcon::setDockIconVisible(bool)
{
}
