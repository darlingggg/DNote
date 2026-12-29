#pragma once

#include "Theme.h"
#include "model/Note.h"

#include <QWidget>

class ColorDot;
class IconButton;
class QLabel;
class QLineEdit;

/**
 * @brief Top bar with drag handle, color dots and note actions.
 */
class NoteTopBar : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds the top bar controls.
     */
    explicit NoteTopBar(QWidget *parent = nullptr);

    /**
     * @brief Selects the active color dot and refreshes the note palette.
     * @param color Preset palette color.
     * @param customColor Optional #RRGGBB background override.
     */
    void setNoteColor(NoteColor color, const QString &customColor = QString());

    /**
     * @brief Updates the pin button state and tooltip.
     */
    void setPinned(bool pinned);

    /**
     * @brief Updates the reminder button state.
     */
    void setReminderActive(bool active);

    /**
     * @brief Sets the background opacity used by the top bar.
     */
    void setNoteOpacity(qreal opacity);

    void setTitle(const QString &title);

signals:
    void titleEdited(const QString &title);
    /**
     * @brief Emitted when a color dot is clicked.
     */
    void colorSelected(NoteColor color);

    /**
     * @brief Emitted when the new-note button is clicked.
     */
    void newNoteRequested();

    /**
     * @brief Emitted when the pin button is toggled.
     */
    void pinToggled(bool pinned);

    /**
     * @brief Emitted when the reminder button is clicked.
     */
    void reminderRequested();

    /**
     * @brief Emitted when the hide button is clicked.
     */
    void hideRequested();

    /**
     * @brief Emitted when the store-in-library button is clicked.
     */
    void storeRequested();

    /**
     * @brief Emitted when the collapse button is clicked.
     */
    void collapseRequested();

    /**
     * @brief Emitted when the appearance button is clicked.
     */
    void appearanceRequested();

    /**
     * @brief Emitted when the copy-as-Markdown button is clicked.
     */
    void copyMarkdownRequested();

    /**
     * @brief Begins a window drag at a global position.
     */
    void dragStarted(const QPoint &globalPosition);

    /**
     * @brief Continues a window drag at a global position.
     */
    void dragMoved(const QPoint &globalPosition);

    /**
     * @brief Ends a window drag.
     */
    void dragFinished(const QPoint &globalPosition);
    void dragCancelled();

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    /**
     * @brief Paints the rounded top-bar background and separator.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Starts window dragging.
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief Continues window dragging.
     */
    void mouseMoveEvent(QMouseEvent *event) override;

    /**
     * @brief Ends window dragging.
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void endDrag();
    NoteColor m_color = NoteColor::Yellow;
    Theme::NotePalette m_palette = Theme::notePalette(NoteColor::Yellow);
    qreal m_opacity = 1.0;
    bool m_dragging = false;
    QLineEdit *m_title = nullptr;
    QLabel *m_grip = nullptr;
    QList<ColorDot *> m_dots;
    IconButton *m_pin = nullptr;
    IconButton *m_bell = nullptr;
};
