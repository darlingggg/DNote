#include "FramelessWindow.h"

#include "Theme.h"

#include <QCursor>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineView>

FramelessWindow::FramelessWindow(const QColor &cardColor, const QColor &borderColor,
                                 QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , m_cardColor(cardColor)
    , m_borderColor(borderColor)
{
    setAttribute(Qt::WA_TranslucentBackground);
}

void FramelessWindow::installView(QWebEngineView *view)
{
    if (QWebEnginePage *page = view->page())
        page->setBackgroundColor(Qt::transparent);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                               Theme::ShadowMargin, Theme::ShadowMargin);
    layout->setSpacing(0);
    layout->addWidget(view);
}

void FramelessWindow::beginMove()
{
    m_dragging = true;
    m_dragOffset = QCursor::pos() - frameGeometry().topLeft();
    grabMouse();
}

void FramelessWindow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF card = rect().adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                        -Theme::ShadowMargin, -Theme::ShadowMargin);
    for (int i = 8; i >= 1; --i) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 4));
        painter.drawRoundedRect(card.adjusted(-i, -i + 3, i, i + 3),
                                Theme::CornerRadius + i, Theme::CornerRadius + i);
    }
    painter.setBrush(m_cardColor);
    painter.setPen(QPen(m_borderColor, 1));
    painter.drawRoundedRect(card, Theme::CornerRadius, Theme::CornerRadius);
}

void FramelessWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        move(event->globalPosition().toPoint() - m_dragOffset);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void FramelessWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging) {
        m_dragging = false;
        releaseMouse();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}