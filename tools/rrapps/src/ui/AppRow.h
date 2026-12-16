#pragma once

#include "core/AppEntry.h"

#include <QFrame>

class QLabel;
class QProgressBar;
class QPushButton;
class QToolButton;

// One app in the list: its icon and name, where it comes from, the installed and the latest
// version, and the button that installs or upgrades it.
class AppRow : public QFrame
{
    Q_OBJECT

public:
    explicit AppRow(QWidget *parent = nullptr);

    void setEntry(const AppEntry &entry, const QString &iconPath);
    const AppEntry &entry() const { return m_entry; }
    void setIconPath(const QString &iconPath);
    void setBusy(bool busy);
    void setProgress(qint64 received, qint64 total);
    void setMessage(const QString &message, bool error);

    // The text a filter matches: name, owner/repo, description.
    QString filterText() const;
    QPushButton *actionButton() const { return m_action; }

signals:
    void installRequested(const QString &id);
    void cancelRequested(const QString &id);
    void notesRequested(const QString &id);
    void matchRequested(const QString &id);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void showMenu(const QPoint &globalPos);
    void updateButton();

    AppEntry m_entry;
    bool m_busy = false;
    QLabel *m_icon;
    QLabel *m_name;
    QLabel *m_source;
    QLabel *m_installed;
    QLabel *m_latest;
    QLabel *m_message;
    QPushButton *m_action;
    QProgressBar *m_progress;
    QToolButton *m_more;
};
