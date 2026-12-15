#include "DockRail.h"

#include "platform/X11Window.h"

#include <QGuiApplication>
#include <QHelpEvent>
#include <QHideEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QShowEvent>
#include <QToolTip>

#include <algorithm>

namespace {

constexpr int RailThickness = 23;
constexpr int TabStep = 31;
constexpr int TabInset = 3;
constexpr int TabRound = 6;

} // namespace

DockRail::DockRail(DockEdge edge, const QString &screenName, QWidget *parent)
    : QWidget(parent)
    , m_edge(edge)
    , m_screenName(screenName)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setMouseTracking(true);
    setWindowTitle(QStringLiteral("DNote 收纳"));
    setToolTip(QString());
}

void DockRail::setTabs(const QList<DockTab> &tabs)
{
    m_tabs = tabs;
    m_hoverIndex = -1;
    const QSize size = railSize(m_edge, m_tabs.size());
    setFixedSize(size);
    update();
}

QSize DockRail::railSize(DockEdge edge, int count)
{
    if (count <= 0)
        return QSize(RailThickness, RailThickness);
    const int length = std::clamp(8 + count * TabStep - 3, 36, 800);
    if (edge == DockEdge::Top)
        return QSize(length, RailThickness);
    return QSize(RailThickness, length);
}

QRect DockRail::railGeometry(const QRect &available, DockEdge edge, int count)
{
    const QSize size = railSize(edge, count);
    int x = available.left();
    int y = available.top();
    switch (edge) {
    case DockEdge::Left:
        y = available.top() + std::max(0, (available.height() - size.height()) / 2);
        break;
    case DockEdge::Right:
        x = available.right() - size.width() + 1;
        y = available.top() + std::max(0, (available.height() - size.height()) / 2);
        break;
    case DockEdge::Top:
        x = available.left() + std::max(0, (available.width() - size.width()) / 2);
        break;
    case DockEdge::None:
    default:
        break;
    }
    return QRect(QPoint(x, y), size);
}

DockEdge DockRail::edgeAt(const QPoint &globalPosition, const QRect &available, int margin)
{
    return edgeAt(QRect(), globalPosition, available, margin);
}

DockEdge DockRail::edgeAt(const QRect &window, const QPoint &globalPosition,
                          const QRect &available, int margin)
{
    int left = std::abs(globalPosition.x() - available.left());
    int right = std::abs(available.right() - globalPosition.x());
    int top = std::abs(globalPosition.y() - available.top());
    if (window.isValid() && available.intersects(window)) {
        left = std::min(left, std::abs(window.left() - available.left()));
        right = std::min(right, std::abs(available.right() - window.right()));
        top = std::min(top, std::abs(window.top() - available.top()));
    }

    int best = margin + 1;
    DockEdge edge = DockEdge::None;
    if (left <= margin && left < best) {
        best = left;
        edge = DockEdge::Left;
    }
    if (right <= margin && right < best) {
        best = right;
        edge = DockEdge::Right;
    }
    if (top <= margin && top <= best)
        edge = DockEdge::Top;
    return edge;
}

QRect DockRail::tabRect(int index) const
{
    if (m_edge == DockEdge::Top) {
        return QRect(4 + index * TabStep, TabInset, 28, RailThickness - TabInset * 2);
    }
    return QRect(TabInset, 4 + index * TabStep, RailThickness - TabInset * 2, 28);
}

int DockRail::tabAt(const QPoint &position) const
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (tabRect(i).contains(position))
            return i;
    }
    return -1;
}

void DockRail::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(QColor(0, 0, 0, 46), 1));
    painter.setBrush(QColor(255, 253, 247, 238));
    painter.drawRoundedRect(frame, 8, 8);

    for (int i = 0; i < m_tabs.size(); ++i) {
        const DockTab &tab = m_tabs.at(i);
        const QRect rect = tabRect(i).adjusted(1, 1, -1, -1);
        QColor paper = tab.paper;
        paper.setAlpha(m_hoverIndex == i ? 255 : 225);
        painter.setPen(QPen(QColor(0, 0, 0, 40), m_hoverIndex == i ? 1.4 : 1.0));
        painter.setBrush(paper);
        painter.drawRoundedRect(rect, TabRound, TabRound);
    }
}

void DockRail::mousePressEvent(QMouseEvent *event)
{
    const int index = tabAt(event->pos());
    if (event->button() == Qt::LeftButton) {
        cancelDrag();
        m_dragging = true;
        m_moved = false;
        m_pressedTab = index;
        m_pressGlobal = event->globalPosition().toPoint();
        m_dragOffset = m_pressGlobal - frameGeometry().topLeft();
        grabMouse();
        QToolTip::hideText();
        update();
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton) {
        // A right click during a left drag consumes the left release; reset the
        // drag before entering the nested menu event loop.
        cancelDrag();
        if (index >= 0) {
            QMenu menu(this);
            const QString id = m_tabs.at(index).id;
            QAction *expand = menu.addAction(QStringLiteral("展开便签"));
            QAction *archive = menu.addAction(QStringLiteral("完成并归档"));
            menu.addSeparator();
            QAction *remove = menu.addAction(QStringLiteral("永久删除"));
            QAction *chosen = menu.exec(event->globalPosition().toPoint());
            if (chosen == expand)
                emit expandRequested(id);
            else if (chosen == archive)
                emit archiveRequested(id);
            else if (chosen == remove)
                emit deleteRequested(id);
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void DockRail::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && !(event->buttons() & Qt::LeftButton)) {
        cancelDrag();
    }
    if (m_dragging) {
        const QPoint global = event->globalPosition().toPoint();
        if (!m_moved) {
            if ((global - m_pressGlobal).manhattanLength() < 4)
                return;
            m_moved = true;
            m_hoverIndex = -1;
            QToolTip::hideText();
            update();
        }
        move(global - m_dragOffset);
        event->accept();
        return;
    }
    const int index = tabAt(event->pos());
    if (index != m_hoverIndex) {
        m_hoverIndex = index;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void DockRail::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging && event->button() == Qt::LeftButton) {
        m_dragging = false;
        releaseMouse();
        const bool moved = m_moved;
        const int pressedTab = m_pressedTab;
        m_moved = false;
        m_pressedTab = -1;
        if (moved) {
            QScreen *screen = QGuiApplication::screenAt(event->globalPosition().toPoint());
            if (!screen)
                screen = QGuiApplication::primaryScreen();
            if (screen) {
                const QRect available = screen->availableGeometry();
                const DockEdge edge = edgeAt(event->globalPosition().toPoint(), available,
                                             std::max(available.width(), available.height()));
                emit moveRequested(edge == DockEdge::None ? m_edge : edge, screen->name());
            }
        } else if (pressedTab >= 0 && pressedTab < m_tabs.size()) {
            emit expandRequested(m_tabs.at(pressedTab).id);
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void DockRail::hideEvent(QHideEvent *event)
{
    cancelDrag();
    QToolTip::hideText();
    QWidget::hideEvent(event);
}

void DockRail::cancelDrag()
{
    if (!m_dragging)
        return;
    m_dragging = false;
    m_moved = false;
    m_pressedTab = -1;
    releaseMouse();
}

bool DockRail::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        const int index = tabAt(help->pos());
        if (index >= 0) {
            const DockTab &tab = m_tabs.at(index);
            const QString text = tab.title.isEmpty()
                ? QStringLiteral("空白便签")
                : tab.title.toHtmlEscaped();
            QToolTip::showText(help->globalPos(),
                               QStringLiteral("<b>%1</b><br>点击展开").arg(text),
                               this, tabRect(index));
        } else {
            QToolTip::hideText();
        }
        return true;
    }
    return QWidget::event(event);
}

void DockRail::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    X11Window::setWindowTypeNormal(winId());
    X11Window::setSkipTaskbar(winId(), true);
    X11Window::setAllDesktops(winId(), true);
    X11Window::setAbove(winId(), true);
}

void DockRail::leaveEvent(QEvent *event)
{
    m_hoverIndex = -1;
    update();
    QWidget::leaveEvent(event);
}
