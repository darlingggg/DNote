#pragma once

#include <QColor>
#include <QWidget>

class QMouseEvent;
class QPaintEvent;
class QWebEngineView;

/**
 * @brief Frameless, always-on-top card window shared by auxiliary web hosts.
 *
 * Paints the same shadow/card chrome as the old Qt Widgets windows and lets the
 * page start a native move through the bridge's beginMove request.
 */
class FramelessWindow : public QWidget
{
    Q_OBJECT
public:
    FramelessWindow(const QColor &cardColor, const QColor &borderColor,
                    QWidget *parent = nullptr);

    /**
     * @brief Starts moving the window with the grabbed mouse, like a title bar.
     */
    void beginMove();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

    /**
     * @brief Installs a transparent WebEngine view inside the shadow margin.
     */
    void installView(QWebEngineView *view);

private:
    QColor m_cardColor;
    QColor m_borderColor;
    bool m_dragging = false;
    QPoint m_dragOffset;
};