#pragma once

#include "IconFactory.h"

#include <QColor>
#include <QToolButton>

/**
 * @brief Flat icon button with hover/checked feedback.
 */
class IconButton : public QToolButton
{
    Q_OBJECT
public:
    /**
     * @brief Creates a button with one drawn icon.
     * @param type Icon shape.
     * @param color Icon color.
     * @param iconSize Logical icon size in pixels.
     */
    explicit IconButton(IconType type, const QColor &color, int iconSize = 20, QWidget *parent = nullptr);

    /**
     * @brief Changes the icon shape.
     */
    void setIconType(IconType type);

    /**
     * @brief Changes the icon color.
     */
    void setIconColor(const QColor &color);

    /**
     * @brief Returns the current icon shape.
     */
    IconType iconType() const { return m_type; }

private:
    /**
     * @brief Regenerates the QIcon after a shape/color change.
     */
    void refresh();

    IconType m_type;
    QColor m_color;
    int m_iconSize;
};
