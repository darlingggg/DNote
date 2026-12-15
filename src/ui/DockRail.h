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
class QShowEvent;

/**
 * @brief One tab on a dock rail.
 */
struct DockTab {
    QString id;      ///< Note identifier.
    QString title;   ///< Tooltip title.
    QColor paper;    ///< Tab background.
    QColor ink;      ///< Accent color.
};

/**
 * @brief Narrow always-on-top strip that holds docked notes for one screen edge.
 *
 * The rail renders colored tabs; hovering a tab shows its title and clicking it
 * asks the manager to expand the note back into a window.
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
    void setTabs(const QList<DockTab> &tabs);

    /**
     * @brief Returns the docked edge.
     */
    DockEdge edge() const { return m_edge; }

    /**
     * @brief Returns the screen name this rail belongs to.
     */
    QString screenName() const { return m_screenName; }

    /**
     * @brief Returns the rail size for an edge and a number of tabs.
     */
    static QSize railSize(DockEdge edge, int count);

    /**
     * @brief Returns the rail geometry centered on one screen edge.
     */
    static QRect railGeometry(const QRect &available, DockEdge edge, int count);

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
     * @brief Requests archiving a docked note.
     */
    void archiveRequested(const QString &id);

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

    /**
     * @brief Finishes a rail drag or activates the pressed tab.
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

    /**
     * @brief Cancels an in-progress drag when the rail is hidden.
     */
    void hideEvent(QHideEvent *event) override;

    /**
     * @brief Shows a preview tooltip for the hovered tab.
     */
    bool event(QEvent *event) override;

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

    DockEdge m_edge = DockEdge::None;
    QString m_screenName;
    QList<DockTab> m_tabs;
    int m_hoverIndex = -1;
    bool m_dragging = false;
    bool m_moved = false;
    int m_pressedTab = -1;
    QPoint m_pressGlobal;
    QPoint m_dragOffset;
};
