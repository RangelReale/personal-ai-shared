#pragma once

#include "AppRow.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>

class Catalog;
class Installer;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QTimer;
class QVBoxLayout;
class TrayIcon;

// The list of apps, in sections like favdir's (updates first), with a filter on top. Closing it
// keeps rrapps in the tray or menu bar, which shows a badge while updates wait.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(Catalog *catalog, Installer *installer, QWidget *parent = nullptr);
    ~MainWindow() override;

    void showAndFocus();
    void toggleVisible();
    // Hides the window into the tray (on macOS also off the Dock).
    void hideToTray();

    // For tests.
    AppRow *row(const QString &id) const { return m_rows.value(id); }
    QLineEdit *filter() const { return m_filter; }
    QLabel *statusLabel() const { return m_status; }
    QMenu *trayMenu() const { return m_trayMenu; }

public slots:
    void openSettings();

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void rebuild();
    void applyFilter();
    void updateStatus();
    void updateTray();
    void notifyNewUpdates();
    void showNotes(const QString &id);
    void matchInstalled(const QString &id);
    void install(const QString &id);
    void restartTimer();

    Catalog *m_catalog;
    Installer *m_installer;
    QLineEdit *m_filter;
    QPushButton *m_refresh;
    QLabel *m_status;
    QWidget *m_list;
    QVBoxLayout *m_listLayout;
    QHash<QString, QPointer<AppRow>> m_rows;
    QList<QWidget *> m_headers;
    QHash<QString, QPair<QString, bool>> m_messages;  // id -> message, is error
    QMenu *m_trayMenu;
    TrayIcon *m_tray = nullptr;
    QTimer *m_refreshTimer;
    QTimer *m_installedTimer;
    bool m_refreshFromTimer = false;
};
