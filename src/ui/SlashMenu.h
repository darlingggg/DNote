#pragma once

#include <QStringList>
#include <QWidget>

class QTreeWidget;

/**
 * @brief Command palette shown inside the editor viewport when "/" is typed.
 *
 * The palette is a plain child widget of the editor viewport: it never takes
 * focus, never grabs the keyboard and never involves the window manager, so
 * typing keeps going to the editor while the palette is open.
 */
class SlashMenu : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Creates a hidden palette owned by the editor viewport.
     */
    explicit SlashMenu(QWidget *parent = nullptr);

    /**
     * @brief Replaces the visible rows.
     * @param titles Row labels.
     * @param hints Right-aligned shortcut hints, may be shorter than titles.
     */
    void setItems(const QStringList &titles, const QStringList &hints);

    /**
     * @brief Shows the palette with its top-left corner at a parent position.
     */
    void showAt(const QPoint &position);

    /**
     * @brief Moves the highlighted row, wrapping around both ends.
     */
    void moveSelection(int delta);

    /**
     * @brief Returns the highlighted row, or -1 when the list is empty.
     */
    int currentRow() const;

    /**
     * @brief Emits activated() for the highlighted row.
     */
    void activateCurrent();

signals:
    /**
     * @brief Emitted when a row is chosen by mouse or keyboard.
     */
    void activated(int row);

private:
    QTreeWidget *m_tree = nullptr;
};
