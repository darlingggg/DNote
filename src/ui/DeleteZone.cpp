#include "DeleteZone.h"

#include "IconFactory.h"
#include "OverlayWindow.h"
#include "Theme.h"

#include <QPainter>
#include <QRadialGradient>

#include <algorithm>

DeleteZone::DeleteZone(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                          | Qt::NoDropShadowWindowHint | Qt::WindowTransparentForInput
                          | Qt::WindowDoesNotAcceptFocus)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    OverlayWindow::apply(this);
    m_highlight.setDuration(160);
    m_highlight.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_highlight, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

DeleteZone::Placement DeleteZone::placement(const QRect &paper, const QRect &available)
{
    Placement drop{{}, paper.topLeft()};
    if (!available.isValid())
        return drop;

    const int width = std::min(960, available.width());
    const int height = std::min(176, available.height());
    const int bottom = available.bottom() + 1;
    drop.zone = QRect(available.left() + (available.width() - width) / 2, bottom - height, width, height);
    // Keep the grip reachable even when a saved note is taller than this display.
    const int maxY = std::max(available.top(), bottom - paper.height());
    drop.position.setY(std::min(paper.top(), maxY));
    const int distance = std::abs(paper.center().x() - available.center().x());
    // On a short display require an intentional drag of the grip to the bottom.
    const int trigger = paper.height() + 32 >= available.height() ? bottom - 64 : maxY;
    drop.hovered = paper.top() >= trigger && distance <= std::min(480, width) / 2;
    return drop;
}

void DeleteZone::present(const Placement &drop)
{
    if (drop.zone.isEmpty()) {
        hide();
        return;
    }
    if (geometry() != drop.zone)
        setGeometry(drop.zone);
    if (!isVisible()) {
        m_highlight.stop();
        m_hovered = false;
        m_highlight.setStartValue(0.);
        m_highlight.setEndValue(0.);
        show();
        OverlayWindow::schedule(this);
        raise();
    }
    if (m_hovered != drop.hovered) {
        const qreal current = m_highlight.currentValue().toReal();
        m_highlight.stop();
        m_hovered = drop.hovered;
        m_highlight.setStartValue(current);
        m_highlight.setEndValue(m_hovered ? 1. : 0.);
        m_highlight.start();
        update();
    }
}

bool DeleteZone::accepts(const Placement &drop) const
{
    // A fast release, a monitor change or a hidden target must never delete a note.
    return isVisible() && m_hovered && drop.hovered && geometry() == drop.zone;
}

void DeleteZone::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal progress = m_highlight.currentValue().toReal();
    painter.save();
    painter.translate(width() / 2., height());
    painter.scale(width() / 2., height());
    QRadialGradient glow(0, 0, 1);
    glow.setColorAt(0, QColor(255, 59, 48, 170));
    glow.setColorAt(.42, QColor(251, 55, 91, 101));
    glow.setColorAt(.72, QColor(251, 55, 91, 34));
    glow.setColorAt(1, Qt::transparent);
    const QRectF area(-1, -1, 2, 1);
    painter.fillRect(area, glow);
    painter.setOpacity(progress);
    glow.setColorAt(0, QColor(255, 45, 69, 217));
    glow.setColorAt(.42, QColor(251, 55, 91, 153));
    painter.fillRect(area, glow);
    painter.restore();

    painter.translate(width() / 2., height() - 37 - 3 * progress);
    painter.scale(1 + .05 * progress, 1 + .05 * progress);
    painter.setPen(QPen(QColor(255, 255, 255, 84), 1));
    painter.setBrush(m_hovered ? QColor("#b51130") : QColor(133, 22, 43, 217));
    painter.drawRoundedRect(QRectF(-84, -21, 168, 42), 21, 21);
    QFont font = Theme::uiFont();
    font.setPixelSize(13);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(Qt::white);
    const QString label = m_hovered ? QStringLiteral("松开以删除") : QStringLiteral("拖到这里删除");
    const int textWidth = painter.fontMetrics().horizontalAdvance(label);
    const int left = -(24 + textWidth) / 2;
    IconFactory::make(IconType::Trash, Qt::white, 16).paint(&painter, QRect(left, -8, 16, 16));
    painter.drawText(QRect(left + 24, -15, textWidth + 2, 30), Qt::AlignVCenter, label);
}
