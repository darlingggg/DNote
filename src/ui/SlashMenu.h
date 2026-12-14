#pragma once

#include <QStringList>
#include <QWidget>

class QLineEdit;
class QTreeWidget;

/**
 * @brief Command palette shown inside the editor viewport when "/" is typed.
 *
 * In slash mode the palette is a plain child widget of the editor viewport: it
 * never takes focus and typing keeps going to the editor while the palette is
 * open. The manual insert mode adds a focused search field instead.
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

    /**
     * @brief Shows or hides the search field used by the manual insert menu.
     */
    void setSearchVisible(bool visible);

    /**
     * @brief Clears the search field without emitting a filter change.
     */
    void clearSearch();

    /**
     * @brief Moves keyboard focus to the search field.
     */
    void focusSearch();

    /**
     * @brief Returns whether the search field currently has keyboard focus.
     */
    bool searchHasFocus() const;

signals:
    /**
     * @brief Emitted when a row is chosen by mouse or keyboard.
     */
    void activated(int row);

    /**
     * @brief Emitted when the manual search text changes.
     */
    void searchChanged(const QString &query);

    /**
     * @brief Emitted when the user cancels the manual search with Escape.
     */
    void dismissed();

    /**
     * @brief Emitted when focus leaves the manual search field.
     */
    void focusLost();

protected:
    /**
     * @brief Routes Up/Down/Enter/Escape from the search field to the list.
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QTreeWidget *m_tree = nullptr;
    QLineEdit *m_search = nullptr;
    bool m_searchVisible = false;

    /**
     * @brief Recomputes the palette height for the current row/search state.
     */
    void updateSize();
};
