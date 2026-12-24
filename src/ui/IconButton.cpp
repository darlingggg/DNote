#include "IconButton.h"

IconButton::IconButton(IconType type, const QColor &color, int iconSize, QWidget *parent)
    : QToolButton(parent)
    , m_type(type)
    , m_color(color)
    , m_iconSize(iconSize)
{
    setAutoRaise(true);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(34, 34);
    setIconSize(QSize(m_iconSize, m_iconSize));
    setStyleSheet(QStringLiteral(
        "QToolButton { border: none; background: transparent; border-radius: 7px; padding: 0; }"
        "QToolButton:hover { background: rgba(0,0,0,0.06); }"
        "QToolButton:pressed { background: rgba(0,0,0,0.10); }"
        "QToolButton:checked { background: rgba(0,0,0,0.09); }"));
    refresh();
}

void IconButton::setIconType(IconType type)
{
    if (m_type == type)
        return;
    m_type = type;
    refresh();
}

void IconButton::setIconColor(const QColor &color)
{
    if (m_color == color)
        return;
    m_color = color;
    refresh();
}

void IconButton::refresh()
{
    setIcon(IconFactory::make(m_type, m_color, m_iconSize));
}
