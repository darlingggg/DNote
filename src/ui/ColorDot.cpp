#include "ColorDot.h"

#include "Theme.h"

#include <QPainter>

ColorDot::ColorDot(NoteColor color, QWidget *parent)
    : QAbstractButton(parent)
    , m_color(color)
{
    setCursor(Qt::PointingHandCursor);
    setCheckable(false);
    setFixedSize(24, 24);
    setAttribute(Qt::WA_Hover); // repaint on hover so the ring follows the pointer
    setToolTip(Theme::colorName(color));
}

void ColorDot::setSelected(bool selected)
{
    if (m_selected == selected)
        return;
    m_selected = selected;
    update();
}

void ColorDot::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPointF center = rect().center();
    const qreal radius = 8.0;
    if (m_selected) {
        painter.setPen(QPen(QColor(255, 255, 255, 235), 2.0));
        painter.setBrush(Theme::noteBackground(m_color));
        painter.drawEllipse(center, radius + 2.5, radius + 2.5);
        painter.setPen(QPen(QColor(0, 0, 0, 55), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, radius + 3.5, radius + 3.5);
    } else {
        painter.setPen(QPen(QColor(0, 0, 0, 30), 1.0));
        painter.setBrush(Theme::noteBackground(m_color));
        painter.drawEllipse(center, radius, radius);
    }
    if (underMouse()) {
        painter.setPen(QPen(QColor(0, 0, 0, 35), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, radius + 4.5, radius + 4.5);
    }
}
