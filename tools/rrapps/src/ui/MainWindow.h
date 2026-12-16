#pragma once

#include "AppRow.h"
#include "core/Discovery.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>

class Catalog;
class Installer;
class QAction;
class QLabel;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTimer;
class QVBoxLayout;
class TrayIcon;

// The list of apps, in sections like favdir's (updates first), with a filter on top. Closing it
// keeps rrapps in the tray or menu bar, which shows a badge while updates wait. On macOS the
// filter and buttons sit in a unified toolbar and each section is a rounded card.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(Catalog *catalog, Installer *installer, QWidget *parent = nullptr);
    ~MainWindow() override;

    void showAndFocus();
    void toggleVisible();
    // A click on the tray icon: hides a window the user can see, else shows it. Clicking the
    // tray takes the foreground, so whether the window is in front cannot decide.
    void toggleFromTray();
    // Hides the window into the tray (on macOS also off the Dock).
    void hideToTray();

    // For tests.
    AppRow *row(const QString &id) const { return m_rows.value(id); }
    QLineEdit *filter() const { return m_filter; }
    QLabel *statusLabel() const { return m_status; }
    // Shown instead of the list while it is empty: loading, no token, nothing found.
    QWidget *messagePanel() const { return m_panel; }
    QLabel *messageTitle() const { return m_panelTitle; }
    QLabel *messageDetail() const { return m_panelDetail; }

    // "Read 150 of 386 repositories · 3 of 8 release files", for the panel and the status line.
    static QString progressText(const Discovery::Progress &progress, bool checkingInstalled);
    QMenu *trayMenu() const { return m_trayMenu; }

public slots:
    void openSettings();
    // Asks for a folder, remembers it and scans it for clones of the listed repositories.
    void scanFolder();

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
    void createActions();
    void createTray();
    void restoreSavedGeometry();
    void saveGeometryState();

    Catalog *m_catalog;
    Installer *m_installer;
    QLineEdit *m_filter;
    QPushButton *m_refresh = nullptr;  // not on macOS, where the toolbar holds the action
    QAction *m_refreshAction;
    QAction *m_settingsAction;
    QAction *m_scanFolderAction;
    QAction *m_rescanAction;
    QString m_cloneNote;  // the last clone scan's outcome, shown in the status line
    QLabel *m_status;
    QProgressBar *m_statusBar;
    QStackedWidget *m_stack;
    QWidget *m_panel;
    QLabel *m_panelTitle;
    QProgressBar *m_panelBar;
    QLabel *m_panelDetail;
    QPushButton *m_panelSettings;
    QWidget *m_list;
    QVBoxLayout *m_listLayout;
    QHash<QString, QPointer<AppRow>> m_rows;
    QList<QWidget *> m_headers;
    QHash<QString, QPair<QString, bool>> m_messages;  // id -> message, is error
    QMenu *m_trayMenu;
    TrayIcon *m_tray = nullptr;
    int m_trayAttempts = 0;
    bool m_geometryRestored = false;
    QTimer *m_refreshTimer;
    QTimer *m_installedTimer;
    bool m_refreshFromTimer = false;
};
