#pragma once

#include <QObject>

#include <memory>

class QIcon;
class QMenu;

// The icon in the Windows notification area or the macOS menu bar. Clicking it opens `menu`.
//
// On macOS it is a native NSStatusItem. Before Qt 6.12, QSystemTrayIcon aborts on macOS 27 when
// the icon is clicked: it reads the click count of an event that is no longer a mouse event.
// Elsewhere TrayIcon wraps QSystemTrayIcon.
class TrayIcon : public QObject
{
    Q_OBJECT

public:
    static bool isAvailable();

    TrayIcon(const QIcon &icon, const QString &toolTip, QMenu *menu, QObject *parent = nullptr);
    ~TrayIcon() override;

    // Shows a notification; clicking it emits messageClicked(). Does nothing on macOS, where
    // the menu bar icon's badge is the only signal.
    void showMessage(const QString &title, const QString &text);

    // Replaces the icon (to add or remove the update badge) and the tooltip.
    void setIcon(const QIcon &icon);
    void setToolTip(const QString &toolTip);

    // Shows or removes the Dock icon while the window is shown or hidden in the menu bar.
    // Showing it also brings rrapps to the front. Does nothing outside macOS.
    void setDockIconVisible(bool visible);

signals:
    // A left click. Not emitted on macOS, where any click opens the menu.
    void triggered();
    void messageClicked();

private:
    class Private;
    std::unique_ptr<Private> d;
};
