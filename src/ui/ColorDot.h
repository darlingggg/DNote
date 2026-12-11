#pragma once

#include "model/Note.h"

#include <QAbstractButton>

/**
 * @brief Circular color selector used in the note top bar.
 */
class ColorDot : public QAbstractButton
{
    Q_OBJECT
public:
    /**
     * @brief Creates a dot for one note color.
     */
    explicit ColorDot(NoteColor color, QWidget *parent = nullptr);

    /**
     * @brief Returns the represented color.
     */
    NoteColor noteColor() const { return m_color; }

    /**
     * @brief Sets whether the white selection ring is drawn.
     */
    void setSelected(bool selected);

    /**
     * @brief Returns whether this dot is selected.
     */
    bool isSelected() const { return m_selected; }

    /**
     * @brief Returns the preferred dot size.
     */
    QSize sizeHint() const override { return QSize(24, 24); }

protected:
    /**
     * @brief Paints the color dot and selection ring.
     */
    void paintEvent(QPaintEvent *event) override;

private:
    NoteColor m_color;
    bool m_selected = false;
};
