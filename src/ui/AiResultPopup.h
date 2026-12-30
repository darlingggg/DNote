#pragma once

#include "ai/AiTypes.h"
#include "Theme.h"

#include <QWidget>

class QLabel;
class QMouseEvent;
class QPushButton;
class QTextBrowser;

/**
 * @brief Small floating result window that can be dragged and resized.
 */
class AiResultPopup : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds the hidden floating result window.
     */
    explicit AiResultPopup(QWidget *parent = nullptr);

    /**
     * @brief Shows the loading state for one action.
     */
    void showLoading(AiAction action);

    /**
     * @brief Applies the palette of the note that owns this popup.
     * @param color Preset note color.
     * @param customColor Optional #RRGGBB custom background.
     */
    void setNoteColor(NoteColor color, const QString &customColor = QString());

    /**
     * @brief Shows the Markdown result for one action.
     * @param action Action that produced the result.
     * @param markdown Result text.
     */
    void showResult(AiAction action, const QString &markdown);

    /**
     * @brief Shows an error/configuration message for one action.
     */
    void showError(AiAction action, const QString &message);

    /**
     * @brief Shows a general hint without applying any result.
     */
    void showHint(const QString &message);

    /**
     * @brief Places the popup near a global anchor inside the screen bounds.
     * @param globalAnchor Anchor point in global screen coordinates.
     * @param screenBounds Available screen rectangle in global coordinates.
     */
    void placeNear(const QPoint &globalAnchor, const QRect &screenBounds);

    /**
     * @brief Returns true while a request is in progress.
     */
    bool isLoading() const { return m_loading; }

    /**
     * @brief Returns the visible text currently shown in the card.
     */
    QString contentText() const;

signals:
    /**
     * @brief Emitted when the copy button is clicked.
     */
    void copyRequested();

    /**
     * @brief Emitted when the replace button is clicked.
     */
    void replaceRequested();

    /**
     * @brief Emitted when cancel/close/Esc is pressed.
     */
    void cancelRequested();

protected:
    /**
     * @brief Paints the rounded card background, border and resize grip.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Closes the popup on Escape.
     */
    void keyPressEvent(QKeyEvent *event) override;

    /**
     * @brief Starts dragging or edge resizing.
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief Moves or resizes the window, or updates the resize cursor.
     */
    void mouseMoveEvent(QMouseEvent *event) override;

    /**
     * @brief Finishes dragging or resizing.
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

    /**
     * @brief Resets drag state when the window hides.
     */
    void hideEvent(QHideEvent *event) override;

private:
    Qt::Edges edgesAt(const QPoint &position) const;
    Qt::CursorShape cursorForEdges(Qt::Edges edges) const;
    void adjustPopupSize();
    void clampToBounds();
    void setButtons(bool showCopy, bool showReplace, const QString &cancelText);
    void applyPaletteToWidgets();

    QLabel *m_title = nullptr;
    QTextBrowser *m_body = nullptr;
    QPushButton *m_copy = nullptr;
    QPushButton *m_replace = nullptr;
    QPushButton *m_cancel = nullptr;
    QString m_markdown;
    Theme::NotePalette m_palette;

    bool m_loading = false;
    bool m_userResized = false;
    bool m_dragging = false;
    bool m_resizing = false;
    QRect m_bounds;
    QPoint m_pressGlobal;
    QRect m_startGeometry;
    Qt::Edges m_resizeEdges;
};
