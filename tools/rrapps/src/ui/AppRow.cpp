#include "AppRow.h"

#include "Icons.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int IconSize = 36;

QString ago(const QDateTime &when)
{
    if (!when.isValid())
        return {};
    const qint64 days = when.daysTo(QDateTime::currentDateTimeUtc());
    if (days <= 0)
        return QObject::tr("today");
    if (days == 1)
        return QObject::tr("yesterday");
    if (days < 60)
        return QObject::tr("%1 days ago").arg(days);
    return QLocale().toString(when.toLocalTime().date(), QLocale::ShortFormat);
}

} // namespace

AppRow::AppRow(QWidget *parent)
    : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    setObjectName(QStringLiteral("appRow"));

    m_icon = new QLabel(this);
    m_icon->setFixedSize(IconSize, IconSize);
    m_icon->setAlignment(Qt::AlignCenter);

    m_name = new QLabel(this);
    QFont bold = m_name->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.1);
    m_name->setFont(bold);
    m_name->setTextInteractionFlags(Qt::NoTextInteraction);

    m_source = new QLabel(this);
    m_source->setForegroundRole(QPalette::PlaceholderText);
    m_source->setMinimumWidth(80);
    m_source->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    m_message = new QLabel(this);
    m_message->setWordWrap(true);
    m_message->hide();

    auto *text = new QVBoxLayout;
    text->setSpacing(1);
    text->addWidget(m_name);
    text->addWidget(m_source);
    text->addWidget(m_message);

    m_installed = new QLabel(this);
    m_installed->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_latest = new QLabel(this);
    m_latest->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *versions = new QVBoxLayout;
    versions->setSpacing(1);
    versions->addWidget(m_installed);
    versions->addWidget(m_latest);

    m_action = new QPushButton(this);
    m_action->setMinimumWidth(96);
    m_progress = new QProgressBar(this);
    m_progress->setFixedWidth(96);
    m_progress->setTextVisible(true);
    m_progress->hide();

    m_more = new QToolButton(this);
    m_more->setText(QStringLiteral("…"));
    m_more->setToolTip(tr("More"));
    m_more->setAutoRaise(true);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 6, 6, 6);
    layout->setSpacing(10);
    layout->addWidget(m_icon);
    layout->addLayout(text, 1);
    layout->addLayout(versions);
    layout->addWidget(m_action);
    layout->addWidget(m_progress);
    layout->addWidget(m_more);

    connect(m_action, &QPushButton::clicked, this, [this] {
        if (m_busy) {
            emit cancelRequested(m_entry.id());
        } else if (m_entry.asset) {
            emit installRequested(m_entry.id());
        }
    });
    connect(m_more, &QToolButton::clicked, this,
            [this] { showMenu(m_more->mapToGlobal(QPoint(0, m_more->height()))); });
}

void AppRow::setEntry(const AppEntry &entry, const QString &iconPath)
{
    m_entry = entry;
    QString name = entry.name.toHtmlEscaped();
    if (entry.isPrivate)
        name += QStringLiteral(" <span style='font-weight:normal; font-size:small'>· %1</span>")
                    .arg(tr("private"));
    m_name->setText(name);
    QString source = entry.source();
    if (!entry.description.isEmpty())
        source += QStringLiteral(" — ") + entry.description;
    m_source->setText(source);
    m_source->setToolTip(source);
    setIconPath(iconPath);

    using S = AppEntry::Status;
    const S status = entry.status();
    if (status == S::NoAsset && entry.installedVersion.isEmpty()) {
        // Nothing to install here: say where it runs instead.
        const QStringList platforms = entry.platforms();
        m_installed->setText(platforms.isEmpty() ? tr("No downloads")
                                                 : tr("For %1").arg(platforms.join(QStringLiteral(", "))));
    } else {
        m_installed->setText(entry.installedVersion.isEmpty()
                                 ? tr("Not installed")
                                 : tr("Installed %1").arg(entry.installedVersion));
    }
    const QString when = ago(entry.manifest.published);
    QString latest = status == S::UpdateAvailable
                         ? tr("<b>New %1</b>").arg(entry.manifest.version.toHtmlEscaped())
                         : tr("Latest %1").arg(entry.manifest.version.toHtmlEscaped());
    if (!when.isEmpty())
        latest += QStringLiteral(" · ") + when;
    m_latest->setText(latest);
    m_latest->setToolTip(entry.tag);
    updateButton();
}

void AppRow::setIconPath(const QString &iconPath)
{
    QIcon icon = iconPath.isEmpty() ? QIcon() : QIcon(iconPath);
    if (icon.isNull() || icon.availableSizes().isEmpty())
        icon = Icons::letterIcon(m_entry.name);
    const qreal dpr = devicePixelRatioF();
    QPixmap pixmap = icon.pixmap(QSize(IconSize, IconSize), dpr);
    m_icon->setPixmap(pixmap);
}

void AppRow::setBusy(bool busy)
{
    m_busy = busy;
    m_progress->setVisible(busy);
    if (busy) {
        m_progress->setRange(0, 0);  // busy until the size is known
        setMessage({}, false);
    }
    updateButton();
}

void AppRow::setProgress(qint64 received, qint64 total)
{
    if (total > 0) {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(received * 1000 / total));
        m_progress->setFormat(QStringLiteral("%1%").arg(received * 100 / total));
    }
}

void AppRow::setMessage(const QString &message, bool error)
{
    m_message->setText(message);
    m_message->setForegroundRole(error ? QPalette::BrightText : QPalette::WindowText);
    m_message->setStyleSheet(error ? QStringLiteral("color: #d33;") : QString());
    m_message->setVisible(!message.isEmpty());
}

QString AppRow::filterText() const
{
    return m_entry.name + QLatin1Char(' ') + m_entry.owner + QLatin1Char('/') + m_entry.repo
           + QLatin1Char(' ') + m_entry.stream + QLatin1Char(' ') + m_entry.description;
}

void AppRow::updateButton()
{
    using S = AppEntry::Status;
    if (m_busy) {
        m_action->setText(tr("Cancel"));
        m_action->setDefault(false);
        m_action->setVisible(true);
        return;
    }
    switch (m_entry.status()) {
    case S::UpdateAvailable:
        m_action->setText(tr("Upgrade"));
        m_action->setVisible(true);
        break;
    case S::NotInstalled:
        m_action->setText(tr("Install"));
        m_action->setVisible(true);
        break;
    case S::Installed:
        m_action->setText(tr("Up to date"));
        m_action->setVisible(false);
        break;
    case S::NoAsset:
        // Listed only: the release page and the download links are in the menu.
        m_action->setVisible(false);
        break;
    }
}

void AppRow::contextMenuEvent(QContextMenuEvent *event)
{
    showMenu(event->globalPos());
}

void AppRow::showMenu(const QPoint &globalPos)
{
    QMenu menu(this);
    const QString id = m_entry.id();
    if (m_entry.asset && !m_busy && m_entry.status() == AppEntry::Status::Installed)
        menu.addAction(tr("Reinstall %1").arg(m_entry.manifest.version),
                       this, [this, id] { emit installRequested(id); });
    menu.addAction(tr("Release notes…"), this, [this, id] { emit notesRequested(id); });
    const QUrl release = m_entry.manifest.url;
    menu.addAction(tr("Open release page"), this, [release] { QDesktopServices::openUrl(release); });
    const QUrl repo = m_entry.repoUrl;
    menu.addAction(tr("Open repository"), this, [repo] { QDesktopServices::openUrl(repo); });
    if (m_entry.asset) {
        const QUrl url = m_entry.asset->url;
        menu.addAction(tr("Copy download link"), this,
                       [url] { QApplication::clipboard()->setText(url.toString()); });
    } else {
        // An Android or other-platform app: its links, to open on the device it is for.
        for (const auto &[key, asset] : m_entry.manifest.assets) {
            const QUrl url = asset.url;
            menu.addAction(tr("Copy %1 download link").arg(key), this,
                           [url] { QApplication::clipboard()->setText(url.toString()); });
        }
    }
    menu.addSeparator();
    menu.addAction(tr("Match installed app…"), this, [this, id] { emit matchRequested(id); });
    menu.exec(globalPos);
}
