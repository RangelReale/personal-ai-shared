#include "AppRow.h"

#include "Desktop.h"
#include "Icons.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QDir>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int IconSize = 36;
constexpr int VersionWidth = 170;
constexpr int LeftMargin = 8;
constexpr int Spacing = 10;
constexpr qreal CardRadius = 8;

// Colours of the status line, readable on light and dark backgrounds.
const QColor UpToDate(0x2E, 0xA0, 0x5E);
const QColor UpdateWaiting(0x2F, 0x7B, 0xE8);

// A one-line label that ends in an ellipsis when it does not fit, instead of cutting a letter.
class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setPen(palette().color(foregroundRole()));
        const QRect r = contentsRect();
        painter.drawText(r, int(alignment()) | Qt::TextSingleLine,
                         fontMetrics().elidedText(text(), Qt::ElideRight, r.width()));
    }
};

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
    setObjectName(QStringLiteral("appRow"));
    m_grouped = Desktop::macLook();
    // macOS draws its grouped-list card in paintEvent; elsewhere each row is a panel.
    setFrameShape(m_grouped ? QFrame::NoFrame : QFrame::StyledPanel);

    m_icon = new QLabel(this);
    m_icon->setFixedSize(IconSize, IconSize);
    m_icon->setAlignment(Qt::AlignCenter);

    m_name = new QLabel(this);
    QFont bold = m_name->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.1);
    m_name->setFont(bold);
    m_name->setTextInteractionFlags(Qt::NoTextInteraction);

    m_source = new ElidedLabel(this);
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

    m_version = new QLabel(this);
    m_version->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_version->setTextFormat(Qt::RichText);
    QFont versionFont = m_version->font();
    versionFont.setPointSizeF(versionFont.pointSizeF() * 1.1);
    m_version->setFont(versionFont);
    m_status = new QLabel(this);
    m_status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *versions = new QVBoxLayout;
    versions->setSpacing(1);
    versions->addWidget(m_version);
    versions->addWidget(m_status);
    // The same width in every row, so the versions line up down the list.
    m_version->setFixedWidth(VersionWidth);
    m_status->setFixedWidth(VersionWidth);

    m_action = new QPushButton(this);
    m_action->setMinimumWidth(96);
    // A row without the button keeps its room, so the versions line up with rows that have one.
    QSizePolicy actionPolicy = m_action->sizePolicy();
    actionPolicy.setRetainSizeWhenHidden(true);
    m_action->setSizePolicy(actionPolicy);
    m_progress = new QProgressBar(this);
    m_progress->setFixedWidth(96);
    m_progress->setTextVisible(true);
    m_progress->hide();

    m_more = new QToolButton(this);
    m_more->setIcon(Icons::toolIcon(Icons::Tool::More));
    m_more->setIconSize(QSize(16, 16));
    m_more->setToolTip(tr("More"));
    m_more->setAutoRaise(true);
    // macOS draws a square bezel round a tool button outside a toolbar.
    if (m_grouped)
        m_more->setStyleSheet(QStringLiteral("QToolButton { border: none; }"));

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(LeftMargin, m_grouped ? 8 : 6, 6, m_grouped ? 8 : 6);
    layout->setSpacing(Spacing);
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
    QStringList tags;
    if (entry.isPrivate)
        tags << tr("private");
    if (!entry.stage.isEmpty())
        tags << entry.stage.toHtmlEscaped();
    if (!entry.clones.isEmpty())
        tags << tr("cloned");
    for (const QString &tag : std::as_const(tags))
        name += QStringLiteral(" <span style='font-weight:normal; font-size:small'>· %1</span>").arg(tag);
    m_name->setText(name);
    QStringList folders;
    for (const QString &path : entry.clones)
        folders << QDir::toNativeSeparators(path);
    m_name->setToolTip(folders.isEmpty() ? QString()
                                         : tr("Cloned in %1").arg(folders.join(QStringLiteral(", "))));
    QString source = entry.source();
    if (!entry.description.isEmpty())
        source += QStringLiteral(" — ") + entry.description;
    m_source->setText(source);
    m_source->setToolTip(source);
    setIconPath(iconPath);

    using S = AppEntry::Status;
    const S status = entry.status();
    const QString version = entry.manifest.version.toHtmlEscaped();
    const QString when = ago(entry.manifest.published);
    const QStringList platforms = entry.platforms();
    QString state;
    QColor color;
    bool strong = false;
    switch (status) {
    case S::UpdateAvailable:
        m_version->setText(QStringLiteral("%1 &rarr; <b>%2</b>")
                               .arg(entry.installedVersion.toHtmlEscaped(), version));
        state = tr("Update available");
        color = UpdateWaiting;
        strong = true;
        break;
    case S::Installed:
        m_version->setText(entry.installedVersion.toHtmlEscaped());
        state = QStringLiteral("\u2713 ") + tr("Up to date");
        color = UpToDate;
        break;
    case S::NotInstalled:
        m_version->setText(version);
        state = tr("Not installed");
        break;
    case S::NoAsset:
    case S::NoUpdateCheck:
        // Nothing to install here: say what the release is for instead.
        m_version->setText(entry.tag.isEmpty() && !entry.updateCheck
                               ? QStringLiteral("<span style='font-weight:normal'>%1</span>")
                                     .arg(tr("No releases"))
                               : version);
        if (!platforms.isEmpty())
            state = tr("For %1").arg(platforms.join(QStringLiteral(", ")));
        else if (!entry.tag.isEmpty())
            state = entry.updateCheck ? tr("No downloads") : tr("No files");
        break;
    }
    if (!when.isEmpty())
        state = state.isEmpty() ? when : state + QStringLiteral(" · ") + when;
    m_status->setText(state);
    m_status->setVisible(!state.isEmpty());
    QFont statusFont = font();
    statusFont.setBold(strong);
    m_status->setFont(statusFont);
    if (color.isValid()) {
        QPalette pal = m_status->palette();
        pal.setColor(QPalette::WindowText, color);
        m_status->setPalette(pal);
        m_status->setForegroundRole(QPalette::WindowText);
    } else {
        m_status->setPalette(palette());
        m_status->setForegroundRole(QPalette::PlaceholderText);
    }
    m_version->setToolTip(entry.installedVersion.isEmpty()
                              ? entry.tag
                              : tr("Installed %1, latest %2 (%3)")
                                    .arg(entry.installedVersion, entry.manifest.version, entry.tag));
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
    case S::NoUpdateCheck:
        // Listed only: the release page and the download links are in the menu.
        m_action->setVisible(false);
        break;
    }
}

void AppRow::setGroupPosition(GroupPosition position)
{
    if (m_position == position)
        return;
    m_position = position;
    update();
}

void AppRow::paintEvent(QPaintEvent *event)
{
    if (!m_grouped) {
        QFrame::paintEvent(event);
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette::ColorGroup group = isActiveWindow() ? QPalette::Active : QPalette::Inactive;
    // A slight tint of the text colour, like macOS's grouped lists: darker than the window in
    // light mode and lighter in dark mode (favdir's section cards).
    QColor fill = palette().color(group, QPalette::Text);
    QColor border = fill;
    fill.setAlphaF(0.04);
    border.setAlphaF(0.12);
    // One rounded card across the section: each row draws the card reaching past its own edges
    // where a neighbour continues it, and the widget's clip cuts it there.
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool top = m_position == GroupPosition::Only || m_position == GroupPosition::First;
    const bool bottom = m_position == GroupPosition::Only || m_position == GroupPosition::Last;
    const qreal reach = 2 * CardRadius;
    const QRectF card = r.adjusted(0, top ? 0 : -reach, 0, bottom ? 0 : reach);
    painter.setPen(QPen(border, 1));
    painter.setBrush(fill);
    painter.drawRoundedRect(card, CardRadius, CardRadius);
    if (!bottom) {
        // The line between rows starts under the text, as in macOS's lists.
        const qreal x = LeftMargin + IconSize + Spacing;
        painter.drawLine(QPointF(x, r.bottom()), QPointF(r.right(), r.bottom()));
    }
}

void AppRow::contextMenuEvent(QContextMenuEvent *event)
{
    showMenu(event->globalPos());
}

void AppRow::showMenu(const QPoint &globalPos)
{
    QMenu menu(this);
    fillMenu(&menu);
    menu.exec(globalPos);
}

void AppRow::fillMenu(QMenu *menuPtr)
{
    QMenu &menu = *menuPtr;
    const QString id = m_entry.id();
    if (m_entry.asset && !m_busy && m_entry.status() == AppEntry::Status::Installed)
        menu.addAction(tr("Reinstall %1").arg(m_entry.manifest.version),
                       this, [this, id] { emit installRequested(id); });
    if (m_entry.updateCheck)
        menu.addAction(tr("Release notes…"), this, [this, id] { emit notesRequested(id); });
    const QUrl release = m_entry.manifest.url;
    menu.addAction(m_entry.tag.isEmpty() ? tr("Open releases") : tr("Open release page"), this,
                   [release] { QDesktopServices::openUrl(release); });
    const QUrl repo = m_entry.repoUrl;
    menu.addAction(tr("Open repository"), this, [repo] { QDesktopServices::openUrl(repo); });
    // The local clone, in Explorer or Finder; one entry per folder when there are several.
    if (m_entry.clones.size() == 1) {
        const QUrl folder = QUrl::fromLocalFile(m_entry.clones.constFirst());
        QAction *open = menu.addAction(tr("Open folder"), this,
                                       [folder] { QDesktopServices::openUrl(folder); });
        open->setData(m_entry.clones.constFirst());
        open->setToolTip(QDir::toNativeSeparators(m_entry.clones.constFirst()));
    } else if (m_entry.clones.size() > 1) {
        QMenu *folders = menu.addMenu(tr("Open folder"));
        for (const QString &path : std::as_const(m_entry.clones)) {
            const QUrl folder = QUrl::fromLocalFile(path);
            folders->addAction(QDir::toNativeSeparators(path), this,
                               [folder] { QDesktopServices::openUrl(folder); })
                ->setData(path);
        }
    }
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
    if (m_entry.updateCheck) {
        menu.addSeparator();
        menu.addAction(tr("Match installed app…"), this, [this, id] { emit matchRequested(id); });
    }
}
