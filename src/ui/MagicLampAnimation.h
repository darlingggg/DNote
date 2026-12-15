#pragma once

#include "model/Note.h"

#include <QImage>
#include <QPixmap>
#include <QRect>
#include <QWidget>

class QPropertyAnimation;
class QShowEvent;

/**
 * @brief KWin Magic-Lamp-style collapse animation.
 *
 * Deforms the note snapshot on a 40px mesh using the quadratic/cubic vertex
 * displacement from KWin's magiclamp effect, pulling the content toward the
 * target dock tab. The overlay is transparent, input-transparent, deletes
 * itself after finishing and never enters task switchers.
 */
class MagicLampAnimation : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress WRITE setProgress)
public:
    static constexpr int GridCellSize = 40;
    static constexpr int DurationMs = 250;

    /**
     * @brief Creates an overlay animation.
     * @param snapshot Note snapshot drawn during the transition.
     * @param start Global rectangle the snapshot starts from.
     * @param end Global rectangle the snapshot collapses into.
     * @param edge Dock edge of the target tab; None infers it from the rects.
     * @param parent Optional owner; the animation deletes itself when done.
     */
    MagicLampAnimation(const QPixmap &snapshot, const QRect &start, const QRect &end,
                       DockEdge edge = DockEdge::None, QWidget *parent = nullptr);

    /**
     * @brief Returns the overlay bounds covering the deformed mesh on all screens.
     */
    static QRect animationBounds(const QRect &start, const QRect &end,
                                 DockEdge edge = DockEdge::None);

    /**
     * @brief Starts the animation and shows the overlay.
     */
    void start();

    /**
     * @brief Returns the current linear progress in [0, 1].
     */
    qreal progress() const { return m_progress; }

    /**
     * @brief Sets the animation progress and repaints.
     */
    void setProgress(qreal progress);

    /**
     * @brief Returns the start rectangle in global coordinates.
     */
    QRect startRect() const { return m_start; }

    /**
     * @brief Returns the end rectangle in global coordinates.
     */
    QRect endRect() const { return m_end; }

    /**
     * @brief Returns the target dock edge.
     */
    DockEdge edge() const { return m_edge; }

signals:
    /**
     * @brief Emitted after the overlay has finished and hidden itself.
     */
    void finished();

protected:
    /**
     * @brief Renders and draws the deformed snapshot mesh.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Applies desktop overlay X11 state.
     */
    void showEvent(QShowEvent *event) override;

private:
    QImage m_source;
    QImage m_frame;
    QRect m_start;
    QRect m_end;
    DockEdge m_edge = DockEdge::None;
    qreal m_progress = 0.0;
    QPropertyAnimation *m_animation = nullptr;
};
