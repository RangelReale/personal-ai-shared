#pragma once

#include <QDialog>
#include <QHash>

class Catalog;
class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTableWidget;

// GitHub owners and tokens, how often to look, notifications and starting at sign-in. Tokens
// go to SecretStore only when the dialog is accepted.
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    SettingsDialog(Catalog *catalog, QWidget *parent = nullptr);

    void accept() override;

private:
    void addOwner();
    void removeOwner();
    void setOwnerToken();
    void clearOwnerToken();
    void addOwnerRow(const QString &owner);
    void updateTokenCell(int row);
    QString selectedOwner() const;

    Catalog *m_catalog;
    QTableWidget *m_owners;
    QLineEdit *m_defaultToken;
    bool m_clearDefault = false;
    QHash<QString, QString> m_pendingTokens;  // owner -> new token; empty = remove
    QCheckBox *m_useGh;
    QCheckBox *m_archived;
    QCheckBox *m_notify;
    QCheckBox *m_startAtSignIn;
    QSpinBox *m_minutes;
};
