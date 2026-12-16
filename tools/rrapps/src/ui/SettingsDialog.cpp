#include "SettingsDialog.h"

#include "LoginItem.h"
#include "core/Catalog.h"
#include "core/SecretStore.h"

#include <algorithm>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(Catalog *catalog, QWidget *parent)
    : QDialog(parent)
    , m_catalog(catalog)
{
    setWindowTitle(tr("rrapps settings"));
    const Settings &s = catalog->settings();
    const QString store = SecretStore::storeName();

    auto *layout = new QVBoxLayout(this);

    // GitHub
    auto *github = new QGroupBox(tr("GitHub"), this);
    auto *gl = new QVBoxLayout(github);
    auto *help = new QLabel(
        tr("rrapps lists the repositories of these users and organisations whose releases carry "
           "update.json. A <b>fine-grained token</b> with read-only <i>Contents</i> and "
           "<i>Metadata</i> lets it see private ones. A token reaches only one owner, so each owner "
           "has its own: select it and <b>Set token…</b>. Tokens are kept in %1.")
            .arg(store.isEmpty() ? tr("memory only") : store),
        github);
    help->setWordWrap(true);
    gl->addWidget(help);

    m_owners = new QTableWidget(0, 2, github);
    m_owners->setHorizontalHeaderLabels({tr("Owner"), tr("Token")});
    m_owners->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_owners->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_owners->verticalHeader()->hide();
    m_owners->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_owners->setSelectionMode(QAbstractItemView::SingleSelection);
    m_owners->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_owners->setMinimumHeight(140);
    for (const QString &owner : s.owners)
        addOwnerRow(owner);
    gl->addWidget(m_owners);

    auto *ownerButtons = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add owner…"), github);
    auto *remove = new QPushButton(tr("Remove"), github);
    auto *setToken = new QPushButton(tr("Set token…"), github);
    auto *clearToken = new QPushButton(tr("Clear token"), github);
    ownerButtons->addWidget(add);
    ownerButtons->addWidget(remove);
    ownerButtons->addStretch(1);
    ownerButtons->addWidget(setToken);
    ownerButtons->addWidget(clearToken);
    gl->addLayout(ownerButtons);
    connect(add, &QPushButton::clicked, this, &SettingsDialog::addOwner);
    connect(remove, &QPushButton::clicked, this, &SettingsDialog::removeOwner);
    connect(setToken, &QPushButton::clicked, this, &SettingsDialog::setOwnerToken);
    connect(clearToken, &QPushButton::clicked, this, &SettingsDialog::clearOwnerToken);

    m_useGh = new QCheckBox(tr("For an owner without a token, use the GitHub CLI's (gh auth token)"), github);
    m_useGh->setChecked(s.useGhCli);
    gl->addWidget(m_useGh);
    m_archived = new QCheckBox(tr("Include archived repositories"), github);
    m_archived->setChecked(s.includeArchived);
    gl->addWidget(m_archived);
    layout->addWidget(github);

    // Local clones
    auto *clones = new QGroupBox(tr("Local clones"), this);
    auto *cl = new QVBoxLayout(clones);
    auto *clonesHelp = new QLabel(
        tr("rrapps looks in these folders and their subfolders for git clones of the listed "
           "repositories, and offers Open folder on their rows."),
        clones);
    clonesHelp->setWordWrap(true);
    cl->addWidget(clonesHelp);
    m_cloneRoots = new QListWidget(clones);
    m_cloneRoots->setMaximumHeight(90);
    for (const QString &root : s.cloneRoots)
        m_cloneRoots->addItem(QDir::toNativeSeparators(root));
    cl->addWidget(m_cloneRoots);
    auto *rootButtons = new QHBoxLayout;
    auto *addRoot = new QPushButton(tr("Add folder…"), clones);
    auto *removeRoot = new QPushButton(tr("Remove"), clones);
    rootButtons->addWidget(addRoot);
    rootButtons->addWidget(removeRoot);
    rootButtons->addStretch(1);
    cl->addLayout(rootButtons);
    connect(addRoot, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(
            this, tr("Folder to scan for clones"), QDir::homePath());
        if (!folder.isEmpty()
            && m_cloneRoots->findItems(QDir::toNativeSeparators(folder), Qt::MatchFixedString).isEmpty())
            m_cloneRoots->addItem(QDir::toNativeSeparators(folder));
    });
    connect(removeRoot, &QPushButton::clicked, this, [this] { delete m_cloneRoots->currentItem(); });
    layout->addWidget(clones);

    // Behaviour
    auto *behaviour = new QGroupBox(tr("Behaviour"), this);
    auto *form = new QFormLayout(behaviour);
    // macOS keeps fields at their size hint by default, which leaves them narrow.
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_minutes = new QSpinBox(behaviour);
    m_minutes->setRange(5, 24 * 60);
    m_minutes->setSuffix(tr(" minutes"));
    m_minutes->setValue(s.refreshMinutes);
    form->addRow(tr("Look for releases every"), m_minutes);
    m_notify = new QCheckBox(tr("Notify me once about each new version"), behaviour);
    m_notify->setChecked(s.notify);
    form->addRow(m_notify);
    m_startAtSignIn = new QCheckBox(tr("Start rrapps when I sign in"), behaviour);
    m_startAtSignIn->setEnabled(LoginItem::isSupported());
    m_startAtSignIn->setChecked(LoginItem::isSupported() && LoginItem::isEnabled());
    form->addRow(m_startAtSignIn);
    layout->addWidget(behaviour);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    layout->addWidget(buttons);
    // The wrapped help text makes the height depend on the width, which sizeHint() does not
    // cover; with Qt 6.10's larger macOS controls a fixed height cut off the buttons.
    constexpr int width = 560;
    resize(width, std::max(sizeHint().height(), layout->totalHeightForWidth(width)));
}

void SettingsDialog::addOwnerRow(const QString &owner)
{
    const int row = m_owners->rowCount();
    m_owners->insertRow(row);
    m_owners->setItem(row, 0, new QTableWidgetItem(owner));
    m_owners->setItem(row, 1, new QTableWidgetItem);
    updateTokenCell(row);
}

void SettingsDialog::updateTokenCell(int row)
{
    const QString owner = m_owners->item(row, 0)->text();
    bool has;
    if (m_pendingTokens.contains(owner))
        has = !m_pendingTokens.value(owner).isEmpty();
    else
        has = !SecretStore::read(Tokens::ownerKey(owner)).isEmpty();
    m_owners->item(row, 1)->setText(has ? tr("yes") : tr("no"));
}

QString SettingsDialog::selectedOwner() const
{
    const int row = m_owners->currentRow();
    return row < 0 ? QString() : m_owners->item(row, 0)->text();
}

void SettingsDialog::addOwner()
{
    bool ok = false;
    const QString owner = QInputDialog::getText(this, tr("Add owner"),
                                                tr("GitHub user or organisation:"),
                                                QLineEdit::Normal, {}, &ok)
                              .trimmed();
    if (!ok || owner.isEmpty())
        return;
    for (int i = 0; i < m_owners->rowCount(); ++i) {
        if (m_owners->item(i, 0)->text().compare(owner, Qt::CaseInsensitive) == 0)
            return;
    }
    addOwnerRow(owner);
}

void SettingsDialog::removeOwner()
{
    const int row = m_owners->currentRow();
    if (row >= 0)
        m_owners->removeRow(row);
}

void SettingsDialog::setOwnerToken()
{
    const QString owner = selectedOwner();
    if (owner.isEmpty())
        return;
    bool ok = false;
    const QString token = QInputDialog::getText(this, tr("Token for %1").arg(owner),
                                                tr("A read-only fine-grained token for %1:").arg(owner),
                                                QLineEdit::Password, {}, &ok)
                              .trimmed();
    if (!ok || token.isEmpty())
        return;
    m_pendingTokens.insert(owner, token);
    updateTokenCell(m_owners->currentRow());
}

void SettingsDialog::clearOwnerToken()
{
    const QString owner = selectedOwner();
    if (owner.isEmpty())
        return;
    m_pendingTokens.insert(owner, QString());
    updateTokenCell(m_owners->currentRow());
}

void SettingsDialog::accept()
{
    QStringList errors;
    QString error;
    for (auto it = m_pendingTokens.cbegin(); it != m_pendingTokens.cend(); ++it) {
        if (!SecretStore::write(Tokens::ownerKey(it.key()), it.value(), &error))
            errors << error;
    }

    Settings &s = m_catalog->settings();
    s.owners.clear();
    for (int i = 0; i < m_owners->rowCount(); ++i)
        s.owners << m_owners->item(i, 0)->text();
    s.useGhCli = m_useGh->isChecked();
    s.includeArchived = m_archived->isChecked();
    s.notify = m_notify->isChecked();
    s.refreshMinutes = m_minutes->value();
    m_catalog->saveSettings();
    QStringList roots;
    for (int i = 0; i < m_cloneRoots->count(); ++i)
        roots << QDir::fromNativeSeparators(m_cloneRoots->item(i)->text());
    // Scans again when the folders changed; no folders forgets every clone.
    m_catalog->setCloneRoots(roots);

    if (LoginItem::isSupported() && m_startAtSignIn->isChecked() != LoginItem::isEnabled()) {
        if (!LoginItem::setEnabled(m_startAtSignIn->isChecked(), &error))
            errors << tr("Start at sign-in: %1").arg(error);
        else if (LoginItem::needsApproval())
            LoginItem::openSystemSettings();
    }
    if (!errors.isEmpty())
        QMessageBox::warning(this, tr("rrapps settings"), errors.join(QLatin1Char('\n')));
    QDialog::accept();
}
