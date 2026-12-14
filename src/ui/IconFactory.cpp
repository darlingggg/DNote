#include "IconFactory.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

void drawTextIcon(QPainter &painter, const QString &text, bool italic = false, bool underline = false, bool strike = false)
{
    QFont font(QStringLiteral("Sans Serif"));
    font.setPixelSize(15);
    font.setBold(true);
    font.setItalic(italic);
    painter.setFont(font);
    painter.drawText(QRectF(0, 0, 24, 24), Qt::AlignCenter, text);
    if (underline)
        painter.drawLine(QPointF(6, 19.5), QPointF(18, 19.5));
    if (strike)
        painter.drawLine(QPointF(5, 12.5), QPointF(19, 12.5));
}

} // namespace

namespace IconFactory {

QIcon make(IconType type, const QColor &color, int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal scale = size / 24.0;
    painter.scale(scale, scale);
    QPen pen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (type) {
    case IconType::Grip:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int y : {6, 12, 18}) {
            painter.drawEllipse(QPointF(8, y), 1.3, 1.3);
            painter.drawEllipse(QPointF(16, y), 1.3, 1.3);
        }
        break;
    case IconType::Plus:
        painter.drawLine(QPointF(12, 5), QPointF(12, 19));
        painter.drawLine(QPointF(5, 12), QPointF(19, 12));
        break;
    case IconType::Pin:
        painter.setBrush(color);
        painter.drawEllipse(QPointF(12, 7.2), 3.0, 3.0);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(12, 10.2), QPointF(12, 19.5));
        painter.drawLine(QPointF(8.5, 13.5), QPointF(15.5, 13.5));
        break;
    case IconType::Bell: {
        QPainterPath path;
        path.moveTo(7, 17);
        path.lineTo(9, 15);
        path.lineTo(9, 10);
        path.cubicTo(9, 5.8, 15, 5.8, 15, 10);
        path.lineTo(15, 15);
        path.lineTo(17, 17);
        painter.drawPath(path);
        painter.drawLine(QPointF(12, 17), QPointF(12, 19));
        break;
    }
    case IconType::EyeOff:
        painter.drawArc(QRectF(4, 7, 16, 10), 0, 180 * 16);
        painter.drawArc(QRectF(4, 7, 16, 10), 180 * 16, 180 * 16);
        painter.drawLine(QPointF(4, 4), QPointF(20, 20));
        break;
    case IconType::CheckCircle:
        painter.drawEllipse(QRectF(4, 4, 16, 16));
        painter.drawLine(QPointF(8, 12), QPointF(11, 15));
        painter.drawLine(QPointF(11, 15), QPointF(16.5, 9));
        break;
    case IconType::Check:
        painter.drawLine(QPointF(5, 12), QPointF(10, 17));
        painter.drawLine(QPointF(10, 17), QPointF(19, 7));
        break;
    case IconType::Trash:
        painter.drawLine(QPointF(5, 7), QPointF(19, 7));
        painter.drawLine(QPointF(9.5, 4.5), QPointF(14.5, 4.5));
        painter.drawRoundedRect(QRectF(7.5, 7, 9, 13), 2, 2);
        painter.drawLine(QPointF(10.5, 10), QPointF(10.5, 16.5));
        painter.drawLine(QPointF(13.5, 10), QPointF(13.5, 16.5));
        break;
    case IconType::ChevronDown:
        painter.drawLine(QPointF(7, 9.5), QPointF(12, 14.5));
        painter.drawLine(QPointF(12, 14.5), QPointF(17, 9.5));
        break;
    case IconType::Bold:
        drawTextIcon(painter, QStringLiteral("B"));
        break;
    case IconType::Italic:
        drawTextIcon(painter, QStringLiteral("I"), true);
        break;
    case IconType::Underline:
        drawTextIcon(painter, QStringLiteral("U"), false, true);
        break;
    case IconType::Strike:
        drawTextIcon(painter, QStringLiteral("S"), false, false, true);
        break;
    case IconType::BulletList:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int y : {7, 12, 17})
            painter.drawEllipse(QPointF(6.5, y), 1.4, 1.4);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        for (int y : {7, 12, 17})
            painter.drawLine(QPointF(10, y), QPointF(19, y));
        break;
    case IconType::NumberList:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        {
            QFont font(QStringLiteral("Sans Serif"));
            font.setPixelSize(8);
            painter.setFont(font);
            painter.drawText(QRectF(2.5, 4, 5, 6), Qt::AlignCenter, QStringLiteral("1"));
            painter.drawText(QRectF(2.5, 9, 5, 6), Qt::AlignCenter, QStringLiteral("2"));
            painter.drawText(QRectF(2.5, 14, 5, 6), Qt::AlignCenter, QStringLiteral("3"));
        }
        painter.setPen(pen);
        for (int y : {7, 12, 17})
            painter.drawLine(QPointF(10, y), QPointF(19, y));
        break;
    case IconType::Todo:
        painter.drawRoundedRect(QRectF(4.5, 4.5, 15, 15), 3, 3);
        painter.drawLine(QPointF(8, 12), QPointF(11, 15));
        painter.drawLine(QPointF(11, 15), QPointF(16.5, 9));
        break;
    case IconType::Code:
        painter.drawLine(QPointF(9, 7), QPointF(4.5, 12));
        painter.drawLine(QPointF(4.5, 12), QPointF(9, 17));
        painter.drawLine(QPointF(15, 7), QPointF(19.5, 12));
        painter.drawLine(QPointF(19.5, 12), QPointF(15, 17));
        break;
    case IconType::CodeBlock:
        painter.drawRoundedRect(QRectF(3.5, 5, 17, 14), 2.5, 2.5);
        painter.drawLine(QPointF(7, 9.5), QPointF(13, 9.5));
        painter.drawLine(QPointF(7, 12.5), QPointF(17, 12.5));
        painter.drawLine(QPointF(7, 15.5), QPointF(11, 15.5));
        break;
    case IconType::TextColor:
        drawTextIcon(painter, QStringLiteral("A"));
        painter.drawLine(QPointF(5, 20.5), QPointF(19, 20.5));
        break;
    case IconType::TextInk:
        drawTextIcon(painter, QStringLiteral("A"));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRoundedRect(QRectF(7, 18.5, 10, 3.5), 1.75, 1.75);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        break;
    case IconType::Palette:
        painter.drawEllipse(QRectF(4, 4, 16, 16));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (const QPointF &dot : {QPointF(9, 9.5), QPointF(14.5, 9), QPointF(8.5, 14.5)})
            painter.drawEllipse(dot, 1.5, 1.5);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        break;
    case IconType::Link:
        painter.save();
        painter.translate(12, 12);
        painter.rotate(-45);
        painter.drawRoundedRect(QRectF(-8.5, -3, 10, 6), 3, 3);
        painter.drawRoundedRect(QRectF(-1.5, -3, 10, 6), 3, 3);
        painter.restore();
        break;
    case IconType::Image:
        painter.drawRoundedRect(QRectF(4, 5, 16, 14), 2, 2);
        painter.drawEllipse(QPointF(9, 9.5), 1.5, 1.5);
        {
            QPainterPath path;
            path.moveTo(5, 17);
            path.lineTo(10, 12);
            path.lineTo(13, 15);
            path.lineTo(16, 12);
            path.lineTo(20, 16);
            painter.drawPath(path);
        }
        break;
    case IconType::Undo:
        painter.drawArc(QRectF(6, 7, 13, 11), 20 * 16, 180 * 16);
        painter.drawLine(QPointF(6, 7), QPointF(6, 12));
        painter.drawLine(QPointF(6, 12), QPointF(11, 12));
        break;
    case IconType::Redo:
        painter.drawArc(QRectF(5, 7, 13, 11), -20 * 16, -180 * 16);
        painter.drawLine(QPointF(18, 7), QPointF(18, 12));
        painter.drawLine(QPointF(18, 12), QPointF(13, 12));
        break;
    case IconType::HorizontalRule:
        painter.drawLine(QPointF(4, 12), QPointF(20, 12));
        break;
    case IconType::ClearFormat:
        drawTextIcon(painter, QStringLiteral("T"));
        painter.drawLine(QPointF(14, 14), QPointF(20, 20));
        painter.drawLine(QPointF(20, 14), QPointF(14, 20));
        break;
    case IconType::Table:
        painter.drawRoundedRect(QRectF(3.5, 5, 17, 14), 2, 2);
        painter.drawLine(QPointF(3.5, 9.5), QPointF(20.5, 9.5));
        painter.drawLine(QPointF(3.5, 14.5), QPointF(20.5, 14.5));
        painter.drawLine(QPointF(12, 5), QPointF(12, 19));
        break;
    case IconType::AlignLeft:
        painter.drawLine(QPointF(4, 6.5), QPointF(20, 6.5));
        painter.drawLine(QPointF(4, 11), QPointF(15, 11));
        painter.drawLine(QPointF(4, 15.5), QPointF(20, 15.5));
        painter.drawLine(QPointF(4, 20), QPointF(13, 20));
        break;
    case IconType::AlignCenter:
        painter.drawLine(QPointF(4, 6.5), QPointF(20, 6.5));
        painter.drawLine(QPointF(6.5, 11), QPointF(17.5, 11));
        painter.drawLine(QPointF(4, 15.5), QPointF(20, 15.5));
        painter.drawLine(QPointF(7.5, 20), QPointF(16.5, 20));
        break;
    case IconType::AlignRight:
        painter.drawLine(QPointF(4, 6.5), QPointF(20, 6.5));
        painter.drawLine(QPointF(9, 11), QPointF(20, 11));
        painter.drawLine(QPointF(4, 15.5), QPointF(20, 15.5));
        painter.drawLine(QPointF(11, 20), QPointF(20, 20));
        break;
    case IconType::More:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int x : {6, 12, 18})
            painter.drawEllipse(QPointF(x, 12), 1.4, 1.4);
        break;
    case IconType::Restore:
        painter.drawRoundedRect(QRectF(5, 8, 14, 11), 2, 2);
        painter.drawLine(QPointF(12, 17), QPointF(12, 9));
        painter.drawLine(QPointF(9, 12), QPointF(12, 9));
        painter.drawLine(QPointF(15, 12), QPointF(12, 9));
        break;
    case IconType::Folder:
        painter.drawPath([] {
            QPainterPath path;
            path.moveTo(4, 7);
            path.lineTo(10, 7);
            path.lineTo(12, 9);
            path.lineTo(20, 9);
            path.lineTo(20, 18);
            path.lineTo(4, 18);
            path.closeSubpath();
            return path;
        }());
        break;
    case IconType::Close:
        painter.drawLine(QPointF(6, 6), QPointF(18, 18));
        painter.drawLine(QPointF(18, 6), QPointF(6, 18));
        break;
    case IconType::Settings:
        painter.drawEllipse(QPointF(12, 12), 3.2, 3.2);
        painter.drawEllipse(QPointF(12, 12), 7.5, 7.5);
        painter.drawLine(QPointF(12, 2.5), QPointF(12, 6));
        painter.drawLine(QPointF(12, 18), QPointF(12, 21.5));
        painter.drawLine(QPointF(2.5, 12), QPointF(6, 12));
        painter.drawLine(QPointF(18, 12), QPointF(21.5, 12));
        break;
    case IconType::Archive:
        painter.drawRoundedRect(QRectF(4, 6, 16, 13), 2, 2);
        painter.drawLine(QPointF(4, 10), QPointF(20, 10));
        painter.drawLine(QPointF(10, 6), QPointF(10, 3.5));
        painter.drawLine(QPointF(14, 6), QPointF(14, 3.5));
        painter.drawLine(QPointF(9, 14), QPointF(12, 17));
        painter.drawLine(QPointF(15, 14), QPointF(12, 17));
        break;
    }

    painter.end();
    return QIcon(pixmap);
}

} // namespace IconFactory
