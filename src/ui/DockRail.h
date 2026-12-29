#pragma once

#include "Theme.h"
#include "model/Note.h"

#include <QList>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QWidget>

class QHideEvent;
class QMenu;
class QMouseEvent;
class QPaintEvent;
class QPropertyAnimation;
class QShowEvent;
class QTimer;

struct DockTasks {
    int done = 0;
    int total = 0;
    QString next;

    static DockTasks fromNote(const Note &note);
};

/**
 * @brief One tab on a dock rail.
 */
struct DockTab {
    QString id;      ///< Note identifier.
    QString title;   ///< Short title used as fallback preview text.
    QString preview; ///< Full plain-text preview shown in the hover card.
    QColor paper;    ///< Tab background.
    QColor ink;      ///< Accent color.
    DockTasks tasks;
    QColor swatch;   ///< Saturated dock color, independent of preview paper.
};

/**
 * @brief Win-style hover preview card for a docked note.
 *
 * A transparent, non-activating tool window that draws a paper-tinted card
 * with a note color strip and a two-line preview snippet.
 */
class DockPreview : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress WRITE setProgress)
public:
    /**
     * @brief Creates a hidden preview card.
     */
    explicit DockPreview(QWidget *parent = nullptr);

    /**
     * @brief Returns the reveal progress in [0, 1].
     */
    qreal progress() const { return m_progress; }

    /**
     * @brief Updates the reveal progress (0 hidden, 1 fully shown).
     */
    void setProgress(qreal progress);

    /**
     * @brief Sets the text, paper color and rail edge of the preview.
     */
    void setContent(const QString &preview, const QColor &paper, DockEdge edge,
                    const DockTasks &tasks = {});

    /**
     * @brief Returns the display text, falling back to 空白便签.
     */
    QString previewText() const;

    /**
     * @brief Returns the note paper color.
     */
    QColor paper() const { return m_paper; }

    /**
     * @brief Returns the edge the preview opens from.
     */
    DockEdge edge() const { return m_edge; }

    /**
     * @brief Shows the card and animates its reveal.
     */
    void animateIn();

    /**
     * @brief Animates the card out and hides it when finished.
     */
    void animateOut();

    /**
     * @brief Stops animations and hides the card immediately.
     */
    void hideImmediately();

protected:
    /**
     * @brief Paints the card, color strip and clamped preview text.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Applies X11 always-on-top and skip-taskbar state.
     */
    void showEvent(QShowEvent *event) override;

private:
    /**
     * @brief Recomputes wrapped and ellipsized preview lines.
     */
    void rebuildLines();

    DockTasks m_tasks;
    QString m_text;
    QColor m_paper;
    DockEdge m_edge = DockEdge::None;
    QStringList m_lines;
    QFont m_font;
    qreal m_progress = 0.0;
    QPropertyAnimation *m_animation = nullptr;
    bool m_hideOnFinish = false;
};

/**
 * @brief Narrow always-on-top strip that holds docked notes for one screen edge.
 *
 * The rail renders colored tabs; hovering a tab shows the Win-style preview
 * card and clicking it asks the manager to expand the note back into a window.
 */
class DockRail : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Creates a rail for one screen edge.
     */
    explicit DockRail(DockEdge edge, const QString &screenName, QWidget *parent = nullptr);

    /**
     * @brief Replaces the visible tabs and resizes the rail.
     */
    void setTabs(const QList<DockTab> &tabs, const QRect &available = {});

    /**
     * @brief Returns the docked edge.
     */
    DockEdge edge() const { return m_edge; }

    /**
     * @brief Returns the screen name this rail belongs to.
     */
    QString screenName() const { return m_screenName; }

    /**
     * @brief Returns the current tabs.
     */
    const QList<DockTab> &tabs() const { return m_tabs; }

    /**
     * @brief Returns the rail size for an edge and a number of tabs.
     */
    static QSize railSize(DockEdge edge, int count);

    /**
     * @brief Returns the rail geometry centered on one screen edge.
     */
    static QRect railGeometry(const QRect &available, DockEdge edge, int count);

    /**
     * @brief Returns the Win-style preview card geometry for a hovered tab.
     * @param railRect Rail geometry in global coordinates.
     * @param tabRect Hovered tab geometry in global coordinates.
     * @param edge Screen edge the rail is docked to.
     * @param available Screen work area in global coordinates.
     */
    static QRect previewGeometry(const QRect &railRect, const QRect &tabRect,
                                 DockEdge edge, const QRect &available, bool withTasks = false);

    /**
     * @brief Returns the edge a global point is close to, or None.
     * @param globalPosition Cursor position in global coordinates.
     * @param available Screen work area.
     * @param margin Hit distance from the edge.
     */
    static DockEdge edgeAt(const QPoint &globalPosition, const QRect &available,
                           int margin = 16);

    /**
     * @brief Returns the edge a dragged window is close to, or None.
     *
     * Both the cursor and the window's visible edge are considered, because the
     * cursor usually stays on the top bar while the window border reaches the
     * screen edge.
     *
     * @param window Visible window rectangle in global coordinates.
     * @param globalPosition Cursor position in global coordinates.
     * @param available Screen work area.
     * @param margin Hit distance from the edge.
     */
    static DockEdge edgeAt(const QRect &window, const QPoint &globalPosition,
                           const QRect &available, int margin = 16);

signals:
    /**
     * @brief Requests expanding a docked note.
     */
    void expandRequested(const QString &id);

    /**
     * @brief Requests storing a docked note in the library.
     */
    void storeRequested(const QString &id);

    /**
     * @brief Requests deleting a docked note.
     */
    void deleteRequested(const QString &id);

    /**
     * @brief Requests moving the rail to another screen edge.
     */
    void moveRequested(DockEdge edge, const QString &screenName);

protected:
    /**
     * @brief Paints the rail background and tabs.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Starts dragging the rail, expands a tab, or opens its menu.
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief Tracks the hovered tab.
     */
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

    /**
     * @brief Finishes a rail drag or activates the pressed tab.
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

    /**
     * @brief Cancels an in-progress drag when the rail is hidden.
     */
    void hideEvent(QHideEvent *event) override;

    /**
     * @brief Applies X11 always-on-top and skip-taskbar state.
     */
    void showEvent(QShowEvent *event) override;

    /**
     * @brief Clears the hover state when the cursor leaves.
     */
    void leaveEvent(QEvent *event) override;

private:
    /**
     * @brief Returns the local rectangle of one tab.
     */
    QRect tabRect(int index) const;

    /**
     * @brief Returns the tab at a local position, or -1.
     */
    int tabAt(const QPoint &position) const;

    /**
     * @brief Releases the mouse grab and clears drag state.
     */
    void cancelDrag();

    /**
     * @brief Schedules the preview card after the hover delay.
     */
    void schedulePreview(int index);

    /**
     * @brief Shows or updates the preview card for the hovered tab.
     */
    void showPreviewForHover();

    /**
     * @brief Hides the preview card, either immediately or with a fade.
     */
    void hidePreview(bool immediate);

    /**
     * @brief Creates the preview card on first use.
     */
    DockPreview *ensurePreview();

    DockEdge m_edge = DockEdge::None;
    QString m_screenName;
    QList<DockTab> m_tabs;
    int m_firstTab = 0;
    int m_visibleTabs = 0;
    int m_wheelDelta = 0;
    int m_hoverIndex = -1;
    bool m_dragging = false;
    bool m_moved = false;
    int m_pressedTab = -1;
    QPoint m_pressGlobal;
    QPoint m_dragOffset;
    QTimer *m_previewTimer = nullptr;
    DockPreview *m_preview = nullptr;
};
