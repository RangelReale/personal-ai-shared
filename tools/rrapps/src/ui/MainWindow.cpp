#include "MainWindow.h"

#include "AppRow.h"
#include "Desktop.h"
#include "Icons.h"
#include "Installer.h"
#include "SettingsDialog.h"
#include "TrayIcon.h"
#include "core/Catalog.h"
#include "core/Settings.h"
#include "core/IconCache.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QProgressBar>
#include <QScrollArea>
#include <QStackedWidget>
#include <QSettings>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

namespace {

// Installed versions are read from the registry or the Info.plist files: cheap enough to
// redo every minute, so an install finished by hand shows up without a network refresh.
constexpr int InstalledScanMs = 60 * 1000;
constexpr int MaxTrayUpdates = 10;
// At sign-in rrapps can start before the taskbar has a tray: try again for a minute.
constexpr int TrayAttempts = 30;
constexpr int TrayRetryMs = 2000;

// "1 app", "3 apps": rrapps ships no translations, so %n plurals would show "app(s)".
QString count(qsizetype n, const QString &one, const QString &many)
{
    return (n == 1 ? one : many).arg(n);
}

} // namespace

MainWindow::MainWindow(Catalog *catalog, Installer *installer, QWidget *parent)
    : QMainWindow(parent)
    , m_catalog(catalog)
    , m_installer(installer)
{
    setWindowTitle(QStringLiteral("rrapps"));
    resize(720, 640);
    const bool mac = Desktop::macLook();

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    m_filter = new QLineEdit(central);
    m_filter->setPlaceholderText(tr("Filter by name or repository"));
    m_filter->setClearButtonEnabled(true);
    createActions();
    if (mac) {
        // The filter sits in the toolbar, as search fields do in Mac windows.
        layout->setContentsMargins(12, 6, 12, 8);
    } else {
        layout->setContentsMargins(10, 10, 10, 6);
        auto *bar = new QHBoxLayout;
        m_refresh = new QPushButton(tr("Refresh"), central);
        m_refresh->setToolTip(m_refreshAction->toolTip());
        auto *settings = new QPushButton(tr("Settings…"), central);
        connect(m_refresh, &QPushButton::clicked, m_refreshAction, &QAction::trigger);
        connect(settings, &QPushButton::clicked, m_settingsAction, &QAction::trigger);
        bar->addWidget(m_filter, 1);
        bar->addWidget(m_refresh);
        bar->addWidget(settings);
        layout->addLayout(bar);
    }

    auto *scroll = new QScrollArea(central);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_list = new QWidget(scroll);
    m_listLayout = new QVBoxLayout(m_list);
    m_listLayout->setContentsMargins(0, 0, 0, 0);
    // On macOS a section's rows touch, and paint one rounded card between them.
    m_listLayout->setSpacing(mac ? 0 : 4);
    m_listLayout->addStretch(1);
    scroll->setWidget(m_list);

    // While the list is empty: what rrapps is doing, or what it needs.
    m_panel = new QWidget(central);
    auto *panelLayout = new QVBoxLayout(m_panel);
    panelLayout->addStretch(1);
    m_panelTitle = new QLabel(m_panel);
    m_panelTitle->setAlignment(Qt::AlignCenter);
    m_panelTitle->setWordWrap(true);
    QFont titleFont = m_panelTitle->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.25);
    m_panelTitle->setFont(titleFont);
    m_panelBar = new QProgressBar(m_panel);
    m_panelBar->setTextVisible(false);
    m_panelBar->setFixedWidth(280);
    m_panelDetail = new QLabel(m_panel);
    m_panelDetail->setAlignment(Qt::AlignCenter);
    m_panelDetail->setWordWrap(true);
    m_panelDetail->setForegroundRole(QPalette::PlaceholderText);
    m_panelSettings = new QPushButton(tr("Open Settings…"), m_panel);
    connect(m_panelSettings, &QPushButton::clicked, m_settingsAction, &QAction::trigger);
    panelLayout->addWidget(m_panelTitle);
    panelLayout->addSpacing(8);
    panelLayout->addWidget(m_panelBar, 0, Qt::AlignHCenter);
    panelLayout->addWidget(m_panelDetail);
    panelLayout->addWidget(m_panelSettings, 0, Qt::AlignHCenter);
    panelLayout->addStretch(2);

    m_stack = new QStackedWidget(central);
    m_stack->addWidget(scroll);
    m_stack->addWidget(m_panel);
    layout->addWidget(m_stack, 1);

    auto *statusRow = new QHBoxLayout;
    m_status = new QLabel(central);
    m_status->setTextFormat(Qt::RichText);
    m_status->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    // A refresh of a list on screen shows its progress here, beside the text.
    m_statusBar = new QProgressBar(central);
    m_statusBar->setTextVisible(false);
    m_statusBar->setFixedWidth(120);
    m_statusBar->setMaximumHeight(m_status->sizeHint().height());
    m_statusBar->hide();
    statusRow->addWidget(m_status, 1);
    statusRow->addWidget(m_statusBar);
    layout->addLayout(statusRow);
    setCentralWidget(central);

    connect(m_filter, &QLineEdit::textChanged, this, &MainWindow::applyFilter);
    connect(m_status, &QLabel::linkActivated, this, [this](const QString &link) {
        if (link == QLatin1String("settings"))
            openSettings();
        else if (link == QLatin1String("errors"))
            QMessageBox::information(this, tr("Problems"),
                                     m_catalog->errors().join(QLatin1Char('\n')));
    });

    connect(m_catalog, &Catalog::refreshStarted, this, [this] {
        m_cloneNote.clear();
        updateStatus();
    });
    connect(m_catalog, &Catalog::progressChanged, this, &MainWindow::updateStatus);
    connect(m_catalog, &Catalog::cloneScanStarted, this, &MainWindow::updateStatus);
    connect(m_catalog, &Catalog::clonesScanned, this, [this](int found, const QStringList &errors) {
        m_cloneNote = count(found, tr("%1 repository cloned"), tr("%1 repositories cloned"));
        for (const QString &folder : errors)
            m_cloneNote += QStringLiteral(" · ") + tr("could not read %1").arg(folder.toHtmlEscaped());
        updateStatus();
        updateTray();
    });
    connect(m_catalog, &Catalog::changed, this, [this] {
        rebuild();
        notifyNewUpdates();
    });
    connect(m_catalog, &Catalog::iconChanged, this, [this](const QString &id) {
        if (AppRow *row = m_rows.value(id))
            row->setIconPath(m_catalog->icons()->iconPath(id));
    });

    connect(m_installer, &Installer::busyChanged, this, [this](const QString &id, bool busy) {
        if (AppRow *row = m_rows.value(id))
            row->setBusy(busy);
    });
    connect(m_installer, &Installer::progress, this,
            [this](const QString &id, qint64 received, qint64 total) {
                if (AppRow *row = m_rows.value(id))
                    row->setProgress(received, total);
            });
    connect(m_installer, &Installer::failed, this, [this](const QString &id, const QString &error) {
        m_messages.insert(id, {tr("Could not install: %1").arg(error), true});
        if (AppRow *row = m_rows.value(id))
            row->setMessage(m_messages.value(id).first, true);
        if (isHidden() && m_tray)
            m_tray->showMessage(QStringLiteral("rrapps"), tr("Could not install: %1").arg(error));
    });
    connect(m_installer, &Installer::cleanedUp, this, [this](const QString &id) {
        m_messages.remove(id);
        if (AppRow *row = m_rows.value(id))
            row->setMessage({}, false);
    });
    connect(m_installer, &Installer::launched, this, [this](const QString &id, const QString &) {
        m_messages.insert(id, {tr("The installer is open; finish it there."), false});
        if (AppRow *row = m_rows.value(id))
            row->setMessage(m_messages.value(id).first, false);
    });

    m_trayMenu = new QMenu(this);
    createTray();

    m_refreshTimer = new QTimer(this);
    connect(m_refreshTimer, &QTimer::timeout, m_catalog, &Catalog::refresh);
    restartTimer();
    m_installedTimer = new QTimer(this);
    m_installedTimer->setInterval(InstalledScanMs);
    connect(m_installedTimer, &QTimer::timeout, m_catalog, &Catalog::rescanInstalled);
    m_installedTimer->start();

    rebuild();
}

MainWindow::~MainWindow() = default;

void MainWindow::createActions()
{
    m_refreshAction = new QAction(Icons::toolIcon(Icons::Tool::Refresh), tr("&Refresh"), this);
    // F5 everywhere, plus the platform's own (Ctrl+R; Cmd+R on macOS).
    QList<QKeySequence> refreshKeys = QKeySequence::keyBindings(QKeySequence::Refresh);
    if (!refreshKeys.contains(QKeySequence(Qt::Key_F5)))
        refreshKeys.prepend(QKeySequence(Qt::Key_F5));
    m_refreshAction->setShortcuts(refreshKeys);
    m_refreshAction->setToolTip(tr("Look for new releases now (F5)"));
    connect(m_refreshAction, &QAction::triggered, m_catalog, &Catalog::refresh);
    m_settingsAction = new QAction(Icons::toolIcon(Icons::Tool::Settings), tr("&Settings…"), this);
    m_settingsAction->setShortcut(QKeySequence::Preferences);
    m_settingsAction->setMenuRole(QAction::PreferencesRole);  // the app menu on macOS
    m_settingsAction->setToolTip(tr("Settings"));
    connect(m_settingsAction, &QAction::triggered, this, &MainWindow::openSettings);
    m_scanFolderAction = new QAction(tr("S&can Folder for Clones…"), this);
    m_scanFolderAction->setToolTip(tr("Find the git clones of the listed repositories in a folder"));
    connect(m_scanFolderAction, &QAction::triggered, this, &MainWindow::scanFolder);
    m_rescanAction = new QAction(tr("Rescan &Clone Folders"), this);
    connect(m_rescanAction, &QAction::triggered, m_catalog, [this] { m_catalog->scanClones(); });
    auto *find = new QAction(tr("&Filter"), this);
    find->setShortcut(QKeySequence::Find);
    connect(find, &QAction::triggered, this, [this] {
        m_filter->setFocus(Qt::ShortcutFocusReason);
        m_filter->selectAll();
    });
    auto *hide = new QAction(tr("&Hide window"), this);
    hide->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    connect(hide, &QAction::triggered, this, &MainWindow::hideToTray);
    auto *quit = new QAction(tr("&Quit"), this);
    quit->setShortcut(QKeySequence::Quit);
    quit->setMenuRole(QAction::QuitRole);
    connect(quit, &QAction::triggered, qApp, &QApplication::quit);

    if (!Desktop::macLook()) {
        // No menu bar on Windows: the shortcuts work on the window.
        addActions({m_refreshAction, m_settingsAction, find, hide, quit});
        return;
    }
    // A Mac app has a menu bar; Qt moves Settings and Quit into the app menu.
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(m_refreshAction);
    file->addAction(find);
    file->addSeparator();
    file->addAction(m_scanFolderAction);
    file->addAction(m_rescanAction);
    file->addSeparator();
    file->addAction(hide);
    file->addAction(m_settingsAction);
    file->addAction(quit);

    QToolBar *toolbar = addToolBar(tr("Toolbar"));
    toolbar->setMovable(false);
    toolbar->toggleViewAction()->setVisible(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolbar->setIconSize(QSize(18, 18));
    toolbar->addAction(m_refreshAction);
    toolbar->addAction(m_settingsAction);
    auto *spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);
    // Narrow enough to fit a narrow window: the toolbar hides what does not fit.
    m_filter->setMinimumWidth(120);
    m_filter->setMaximumWidth(280);
    toolbar->addWidget(m_filter);
    // Keeps the field's focus ring off the window edge.
    auto *edge = new QWidget(toolbar);
    edge->setFixedWidth(6);
    toolbar->addWidget(edge);
    setUnifiedTitleAndToolBarOnMac(true);
}

void MainWindow::createTray()
{
    if (!TrayIcon::isAvailable()) {
        if (++m_trayAttempts < TrayAttempts)
            QTimer::singleShot(TrayRetryMs, this, &MainWindow::createTray);
        return;
    }
    m_tray = new TrayIcon(Icons::trayIcon(), QStringLiteral("rrapps"), m_trayMenu, this);
    connect(m_tray, &TrayIcon::triggered, this, &MainWindow::toggleFromTray);
    connect(m_tray, &TrayIcon::messageClicked, this, &MainWindow::showAndFocus);
    updateTray();
    // Started hidden at sign-in: rrapps lives only in the tray. Checked once main() has had the
    // chance to show the window.
    QTimer::singleShot(0, this, [this] {
        if (!isVisible())
            m_tray->setDockIconVisible(false);
    });
}

void MainWindow::restoreSavedGeometry()
{
    if (m_geometryRestored)
        return;
    m_geometryRestored = true;
    restoreGeometry(Settings::open()->value(QStringLiteral("window/geometry")).toByteArray());
}

void MainWindow::saveGeometryState()
{
    // A window never shown has only the default geometry; keep the saved one.
    if (m_geometryRestored)
        Settings::open()->setValue(QStringLiteral("window/geometry"), saveGeometry());
}

void MainWindow::restartTimer()
{
    m_refreshTimer->start(m_catalog->settings().refreshMinutes * 60 * 1000);
}

void MainWindow::rebuild()
{
    using S = AppEntry::Status;
    for (QWidget *header : std::as_const(m_headers))
        delete header;
    m_headers.clear();

    QHash<QString, QPointer<AppRow>> old = m_rows;
    m_rows.clear();
    // Rows that stay are inserted again in their new order.
    for (const QPointer<AppRow> &row : std::as_const(old))
        m_listLayout->removeWidget(row);

    struct Section {
        QString title;
        QList<S> statuses;
    };
    const Section sections[] = {
        {tr("Updates"), {S::UpdateAvailable}},
        {tr("Installed"), {S::Installed}},
        {tr("Not installed"), {S::NotInstalled}},
        {tr("Other platforms"), {S::NoAsset}},
        {tr("Without update check"), {S::NoUpdateCheck}},
    };

    int index = 0;
    for (const Section &section : sections) {
        QList<const AppEntry *> entries;
        for (const AppEntry &app : m_catalog->apps()) {
            if (section.statuses.contains(app.status()))
                entries.append(&app);
        }
        if (entries.isEmpty())
            continue;
        auto *header = new QLabel(QStringLiteral("%1 (%2)").arg(section.title).arg(entries.size()),
                                  m_list);
        QFont font = header->font();
        font.setBold(true);
        header->setFont(font);
        header->setContentsMargins(2, index == 0 ? 0 : 10, 0, 2);
        header->setProperty("rrappsSection", section.title);
        m_listLayout->insertWidget(index++, header);
        m_headers.append(header);
        for (const AppEntry *app : entries) {
            const QString id = app->id();
            AppRow *row = old.take(id);
            if (!row) {
                row = new AppRow(m_list);
                connect(row, &AppRow::installRequested, this, &MainWindow::install);
                connect(row, &AppRow::cancelRequested, m_installer, &Installer::cancel);
                connect(row, &AppRow::notesRequested, this, &MainWindow::showNotes);
                connect(row, &AppRow::matchRequested, this, &MainWindow::matchInstalled);
            }
            row->setEntry(*app, m_catalog->icons()->iconPath(id));
            row->setBusy(m_installer->isBusy(id));
            const auto message = m_messages.value(id);
            row->setMessage(message.first, message.second);
            m_listLayout->insertWidget(index++, row);
            m_rows.insert(id, row);
        }
    }
    for (const QPointer<AppRow> &row : std::as_const(old))
        delete row.data();

    applyFilter();
    updateStatus();
    updateTray();
}

void MainWindow::applyFilter()
{
    const QStringList words = m_filter->text().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QPointer<AppRow> &row : std::as_const(m_rows)) {
        const QString text = row->filterText();
        bool match = true;
        for (const QString &word : words)
            match = match && text.contains(word, Qt::CaseInsensitive);
        row->setVisible(match);
    }
    // A section header hides with all its rows.
    for (int i = 0; i < m_listLayout->count(); ++i) {
        QWidget *w = m_listLayout->itemAt(i)->widget();
        if (!w || !m_headers.contains(w))
            continue;
        bool any = false;
        for (int j = i + 1; j < m_listLayout->count(); ++j) {
            QWidget *next = m_listLayout->itemAt(j)->widget();
            if (!next || m_headers.contains(next))
                break;
            any = any || !next->isHidden();
        }
        w->setVisible(any);
    }
    // Each section's visible rows learn their place, for macOS's rounded cards.
    QList<AppRow *> run;
    const auto place = [&run] {
        for (qsizetype i = 0; i < run.size(); ++i) {
            using P = AppRow::GroupPosition;
            const P position = run.size() == 1 ? P::Only
                               : i == 0        ? P::First
                               : i == run.size() - 1 ? P::Last
                                                     : P::Middle;
            run[i]->setGroupPosition(position);
        }
        run.clear();
    };
    for (int i = 0; i < m_listLayout->count(); ++i) {
        QWidget *w = m_listLayout->itemAt(i)->widget();
        if (!w || m_headers.contains(w)) {
            place();
            continue;
        }
        if (auto *row = qobject_cast<AppRow *>(w); row && !row->isHidden())
            run.append(row);
    }
    place();
}

QString MainWindow::progressText(const Discovery::Progress &progress, bool checkingInstalled)
{
    if (checkingInstalled)
        return tr("Checking which apps are installed…");
    if (progress.repositoriesTotal == 0)
        return tr("Connecting to GitHub…");
    QString text = tr("Read %1 of %2 repositories")
                       .arg(progress.repositories)
                       .arg(progress.repositoriesTotal);
    if (progress.releasesTotal > 0)
        text += QStringLiteral(" · ")
                + tr("%1 of %2 release files").arg(progress.releases).arg(progress.releasesTotal);
    return text;
}

void MainWindow::updateStatus()
{
    const bool refreshing = m_catalog->isRefreshing();
    m_refreshAction->setEnabled(!refreshing);
    if (m_refresh)
        m_refresh->setEnabled(m_refreshAction->isEnabled());
    const bool scanning = m_catalog->isScanningClones();
    m_scanFolderAction->setEnabled(!scanning);
    m_rescanAction->setEnabled(!scanning && !m_catalog->settings().cloneRoots.isEmpty());

    // One bar for both lists of work; it is busy (no total) until the first page arrives and
    // while the installed apps are read.
    const Discovery::Progress &p = m_catalog->progress();
    const bool checking = m_catalog->isCheckingInstalled();
    const int total = checking ? 0 : p.repositoriesTotal + p.releasesTotal;
    for (QProgressBar *bar : {m_panelBar, m_statusBar}) {
        bar->setRange(0, total);
        bar->setValue(total == 0 ? 0 : p.repositories + p.releases);
    }
    const QString progress = progressText(p, checking);

    const QStringList errors = m_catalog->errors();
    const bool noToken = std::any_of(errors.cbegin(), errors.cend(), [](const QString &e) {
        return e.contains(QLatin1String("no GitHub token"))
               || e.contains(QLatin1String("refused the token"));
    });

    const bool empty = m_catalog->apps().isEmpty();
    m_stack->setCurrentWidget(empty ? m_panel : m_stack->widget(0));
    m_statusBar->setVisible(refreshing && !empty);
    if (empty) {
        m_panelBar->setVisible(refreshing);
        m_panelSettings->setVisible(!refreshing && noToken);
        if (refreshing) {
            m_panelTitle->setText(tr("Looking for your apps on GitHub…"));
            m_panelDetail->setText(progress);
        } else if (noToken) {
            m_panelTitle->setText(tr("rrapps needs a GitHub token"));
            m_panelDetail->setText(
                tr("Add a read-only token for each owner in Settings to list your apps."));
        } else if (!errors.isEmpty()) {
            m_panelTitle->setText(tr("Could not read GitHub"));
            m_panelDetail->setText(errors.join(QLatin1Char('\n')));
        } else if (m_catalog->lastRefresh().isValid()) {
            m_panelTitle->setText(tr("No apps found"));
            m_panelDetail->setText(tr("None of the owners in Settings has a repository with "
                                      "update.json releases or personal-rules."));
        } else {
            m_panelTitle->setText(tr("Starting…"));
            m_panelDetail->clear();
        }
    }

    if (refreshing) {
        m_status->setText(empty ? QString() : tr("Refreshing… %1").arg(progress));
        return;
    }
    if (scanning) {
        m_status->setText(tr("Looking for clones…"));
        return;
    }
    QStringList parts;
    if (m_catalog->lastRefresh().isValid()) {
        parts << count(m_catalog->apps().size(), tr("%1 app"), tr("%1 apps"))
              << tr("checked at %1").arg(QLocale().toString(m_catalog->lastRefresh().time(),
                                                            QLocale::ShortFormat));
    }
    if (noToken)
        parts << tr("<a href='settings'>add a GitHub token in Settings</a>");
    else if (!errors.isEmpty())
        parts << count(errors.size(), tr("<a href='errors'>%1 problem</a>"),
                       tr("<a href='errors'>%1 problems</a>"));
    if (!m_cloneNote.isEmpty())
        parts << m_cloneNote;
    m_status->setText(parts.join(QStringLiteral(" · ")));
}

void MainWindow::updateTray()
{
    const int count = m_catalog->updateCount();
    m_trayMenu->clear();
    m_trayMenu->addAction(tr("Open rrapps"), this, &MainWindow::showAndFocus);
    m_trayMenu->addAction(tr("Refresh"), m_catalog, &Catalog::refresh);
    int shown = 0;
    for (const AppEntry &app : m_catalog->apps()) {
        if (app.status() != AppEntry::Status::UpdateAvailable)
            continue;
        if (shown++ == 0)
            m_trayMenu->addSeparator();
        if (shown > MaxTrayUpdates)
            break;
        const QString id = app.id();
        QAction *action = m_trayMenu->addAction(
            tr("Upgrade %1 to %2").arg(app.name, app.manifest.version), this,
            [this, id] { install(id); });
        action->setEnabled(!m_installer->isBusy(id));
    }
    m_trayMenu->addSeparator();
    // A dialog over a hidden window would open alone, on no desktop the user expects.
    QAction *scan = m_trayMenu->addAction(tr("Scan Folder for Clones…"), this, [this] {
        showAndFocus();
        scanFolder();
    });
    scan->setEnabled(m_scanFolderAction->isEnabled());
    if (!m_catalog->settings().cloneRoots.isEmpty())
        m_trayMenu->addAction(m_rescanAction);
    m_trayMenu->addAction(tr("Settings…"), this, [this] {
        showAndFocus();
        openSettings();
    });
    m_trayMenu->addAction(tr("Quit"), qApp, &QApplication::quit);
    if (m_tray) {
        m_tray->setIcon(Icons::trayIcon(count > 0));
        m_tray->setToolTip(count > 0 ? ::count(count, tr("rrapps: %1 update"), tr("rrapps: %1 updates"))
                                     : QStringLiteral("rrapps"));
    }
}

void MainWindow::notifyNewUpdates()
{
    const AppList fresh = m_catalog->takeNewUpdates();
    if (fresh.isEmpty() || !m_tray || !m_catalog->settings().notify)
        return;
    QStringList lines;
    for (const AppEntry &app : fresh)
        lines << QStringLiteral("%1 %2").arg(app.name, app.manifest.version);
    m_tray->showMessage(count(fresh.size(), tr("%1 update available"), tr("%1 updates available")),
                        lines.join(QStringLiteral(", ")));
}

void MainWindow::install(const QString &id)
{
    const AppEntry *app = m_catalog->find(id);
    if (!app)
        return;
    m_messages.remove(id);
    m_installer->install(*app);
}

void MainWindow::showNotes(const QString &id)
{
    const AppEntry *app = m_catalog->find(id);
    if (!app)
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("%1 %2").arg(app->name, app->manifest.version));
    dialog.resize(560, 480);
    auto *layout = new QVBoxLayout(&dialog);
    auto *browser = new QTextBrowser(&dialog);
    browser->setOpenExternalLinks(true);
    if (app->manifest.notes.isEmpty())
        browser->setMarkdown(tr("No notes in update.json. See the [release page](%1).")
                                 .arg(app->manifest.url.toString()));
    else
        browser->setMarkdown(app->manifest.notes);
    layout->addWidget(browser);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::matchInstalled(const QString &id)
{
    const AppEntry *app = m_catalog->find(id);
    if (!app)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, tr("Match installed app"),
        tr("The name %1 is installed under (as in Apps > Installed apps on Windows, or the .app "
           "name on macOS). Leave empty to match %2 or %3:")
            .arg(app->name, app->name, app->repo),
        QLineEdit::Normal, m_catalog->installedName(id), &ok);
    if (ok)
        m_catalog->setInstalledName(id, name);
}

void MainWindow::openSettings()
{
    const QStringList owners = m_catalog->settings().owners;
    SettingsDialog dialog(m_catalog, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    restartTimer();
    m_catalog->refresh();
    // Clones are kept only for the owners listed: another owner needs another look.
    if (m_catalog->settings().owners != owners)
        m_catalog->scanClones();
    updateStatus();
    updateTray();
}

void MainWindow::scanFolder()
{
    const QStringList roots = m_catalog->settings().cloneRoots;
    const QString start = roots.isEmpty() ? QDir::homePath() : roots.constLast();
    const QString folder = QFileDialog::getExistingDirectory(
        this, tr("Folder to scan for clones"), start);
    if (folder.isEmpty())
        return;
    m_cloneNote.clear();
    m_catalog->scanClones(folder);
    updateStatus();
    updateTray();
}

void MainWindow::showAndFocus()
{
    restoreSavedGeometry();
    if (m_tray)
        m_tray->setDockIconVisible(true);
    if (isMinimized())
        showNormal();
    else
        show();
    // The window stays on the virtual desktop or Space it was hidden from; bring it, and the
    // dialogs it owns, to the one the user is looking at.
    Desktop::bringToCurrentDesktop(this);
    raise();
    activateWindow();
    m_catalog->rescanInstalled();
}

void MainWindow::toggleVisible()
{
    if (isVisible() && !isMinimized() && isActiveWindow())
        hideToTray();
    else
        showAndFocus();
}

void MainWindow::toggleFromTray()
{
    if (Desktop::isShown(this))
        hideToTray();
    else
        showAndFocus();
}

void MainWindow::hideToTray()
{
    saveGeometryState();
    if (!m_tray) {
        // No tray yet (it may still be coming at sign-in): keep a way back.
        showMinimized();
        return;
    }
    hide();
    m_tray->setDockIconVisible(false);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Without a tray there is no way back to a hidden window: quit instead.
    if (!m_tray) {
        saveGeometryState();
        QMainWindow::closeEvent(event);
        return;
    }
    event->ignore();
    hideToTray();
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::ActivationChange && isActiveWindow())
        m_catalog->rescanInstalled();
    QMainWindow::changeEvent(event);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        if (!m_filter->text().isEmpty())
            m_filter->clear();
        else
            close();
        return;
    }
    // Typing anywhere goes to the filter.
    if (!event->text().isEmpty() && event->text().at(0).isPrint() && !m_filter->hasFocus()) {
        m_filter->setFocus();
        m_filter->insert(event->text());
        return;
    }
    QMainWindow::keyPressEvent(event);
}
