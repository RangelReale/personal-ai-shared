#pragma once

#include "core/AppEntry.h"

#include <QFrame>

class QLabel;
class QMenu;
class QProgressBar;
class QPushButton;
class QToolButton;

// One app in the list: its icon and name, where it comes from, its version with a coloured
// status line under it (up to date, update available...), and the button that installs or
// upgrades it.
class AppRow : public QFrame
{
    Q_OBJECT

public:
    // Where the row sits among the visible rows of its section. On macOS the rows of a section
    // paint one rounded card together, each its own piece of it.
    enum class GroupPosition { Only, First, Middle, Last };

    explicit AppRow(QWidget *parent = nullptr);
    void setGroupPosition(GroupPosition position);

    void setEntry(const AppEntry &entry, const QString &iconPath);
    const AppEntry &entry() const { return m_entry; }
    void setIconPath(const QString &iconPath);
    void setBusy(bool busy);
    void setProgress(qint64 received, qint64 total);
    void setMessage(const QString &message, bool error);

    // The text a filter matches: name, owner/repo, description.
    QString filterText() const;
    QPushButton *actionButton() const { return m_action; }
    // Fills `menu` with the row's … menu: release notes, pages, links, the local clone.
    void fillMenu(QMenu *menu);

signals:
    void installRequested(const QString &id);
    void cancelRequested(const QString &id);
    void notesRequested(const QString &id);
    void matchRequested(const QString &id);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void showMenu(const QPoint &globalPos);
    void updateButton();

    AppEntry m_entry;
    bool m_busy = false;
    bool m_grouped = false;  // macOS: part of its section's card, not a box of its own
    GroupPosition m_position = GroupPosition::Only;
    QLabel *m_icon;
    QLabel *m_name;
    QLabel *m_source;
    QLabel *m_version;  // 1.3.0, or 1.1.0 -> 1.3.0 when an update waits
    QLabel *m_status;   // Up to date, Update available, For Android... with the release's age
    QLabel *m_message;
    QPushButton *m_action;
    QProgressBar *m_progress;
    QToolButton *m_more;
};
