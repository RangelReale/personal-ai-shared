#include "Icons.h"

#include <QFont>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace Icons {

namespace {

// The four tiles on a size-by-size canvas; the last one holds the arrow.
QList<QRectF> tiles(qreal s)
{
    const qreal margin = 0.08 * s;
    const qreal gap = 0.08 * s;
    const qreal tile = (s - 2 * margin - gap) / 2;
    QList<QRectF> out;
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 2; ++col)
            out.append(QRectF(margin + col * (tile + gap), margin + row * (tile + gap), tile, tile));
    }
    return out;
}

QPainterPath tilePath(const QRectF &r)
{
    QPainterPath path;
    path.addRoundedRect(r, r.width() * 0.22, r.width() * 0.22);
    return path;
}

QPainterPath arrowPath(const QRectF &r)
{
    const qreal w = r.width();
    const QPointF c = r.center();
    QPainterPath path;
    path.moveTo(c.x(), r.top() + 0.18 * w);                  // tip
    path.lineTo(r.left() + 0.80 * w, r.top() + 0.52 * w);   // right wing
    path.lineTo(r.left() + 0.61 * w, r.top() + 0.52 * w);
    path.lineTo(r.left() + 0.61 * w, r.top() + 0.82 * w);   // shaft
    path.lineTo(r.left() + 0.39 * w, r.top() + 0.82 * w);
    path.lineTo(r.left() + 0.39 * w, r.top() + 0.52 * w);
    path.lineTo(r.left() + 0.20 * w, r.top() + 0.52 * w);   // left wing
    path.closeSubpath();
    return path;
}

QIcon build(bool mono)
{
    QIcon icon;
    for (int size : {16, 20, 22, 24, 32, 44, 64, 128, 256})
        icon.addPixmap(QPixmap::fromImage(render(size, mono)));
    return icon;
}

QImage badged(int size, bool grey)
{
    QImage image = grey ? render(size, true) : render(size, false);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    if (grey) {
        // Recolour the black template shape.
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(image.rect(), QColor(0x80, 0x80, 0x80));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    const qreal d = size * 0.5;
    const QRectF dot(size - d, 0, d, d);
    p.setPen(QPen(Qt::white, qMax(1.0, size / 16.0)));
    p.setBrush(QColor(0xE5, 0x39, 0x35));
    p.drawEllipse(dot.adjusted(0.5, 0.5, -0.5, -0.5));
    return image;
}

} // namespace

QImage render(int size, bool mono)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const QList<QRectF> r = tiles(size);
    if (mono) {
        QPainterPath shape;
        for (int i = 0; i < 3; ++i)
            shape.addPath(tilePath(r[i]));
        shape.addPath(tilePath(r[3]).subtracted(arrowPath(r[3])));
        painter.fillPath(shape, Qt::black);
    } else {
        const QColor colours[] = {QColor(0x3D, 0x7E, 0xE8), QColor(0x2F, 0xB3, 0x8A),
                                  QColor(0xE8, 0xA3, 0x3D)};
        for (int i = 0; i < 3; ++i)
            painter.fillPath(tilePath(r[i]), colours[i]);
        painter.fillPath(tilePath(r[3]), QColor(0xE5, 0x39, 0x35));
        painter.fillPath(arrowPath(r[3]), Qt::white);
    }
    painter.end();
    return image;
}

QIcon appIcon()
{
    static const QIcon icon = build(false);
    return icon;
}

QIcon trayIcon(bool badge)
{
#ifdef Q_OS_MACOS
    const bool grey = true;
#else
    const bool grey = false;
#endif
    if (badge) {
        static const QIcon icon = [grey] {
            QIcon i;
            for (int size : {16, 18, 20, 22, 24, 32, 36, 44, 64})
                i.addPixmap(QPixmap::fromImage(badged(size, grey)));
            return i;
        }();
        return icon;
    }
#ifdef Q_OS_MACOS
    static const QIcon icon = [] {
        QIcon i = build(true);
        i.setIsMask(true);
        return i;
    }();
    return icon;
#else
    return appIcon();
#endif
}

QIcon letterIcon(const QString &name)
{
    static QHash<QString, QIcon> cache;
    const auto it = cache.constFind(name);
    if (it != cache.cend())
        return *it;
    const QColor colours[] = {QColor(0x3D, 0x7E, 0xE8), QColor(0x2F, 0xB3, 0x8A),
                              QColor(0xE8, 0xA3, 0x3D), QColor(0x8E, 0x5B, 0xD8),
                              QColor(0xD8, 0x5B, 0x8E), QColor(0x4A, 0x9F, 0xB8),
                              QColor(0x7A, 0x8B, 0x99), QColor(0xC0, 0x6A, 0x3A)};
    const QColor colour = colours[qHash(name.toLower()) % std::size(colours)];
    const QString letter = name.isEmpty() ? QStringLiteral("?") : name.left(1).toUpper();
    QIcon icon;
    for (int size : {32, 64}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(colour);
        p.drawRoundedRect(QRectF(0, 0, size, size), size * 0.22, size * 0.22);
        QFont font = p.font();
        font.setBold(true);
        font.setPixelSize(int(size * 0.55));
        p.setFont(font);
        p.setPen(Qt::white);
        p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, letter);
        p.end();
        icon.addPixmap(pixmap);
    }
    cache.insert(name, icon);
    return icon;
}

} // namespace Icons
