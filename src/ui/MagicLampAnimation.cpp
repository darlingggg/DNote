#include "MagicLampAnimation.h"

#include "OverlayWindow.h"

#include <QEasingCurve>
#include <QGuiApplication>
#include <QList>
#include <QPainter>
#include <QPropertyAnimation>
#include <QScreen>
#include <QShowEvent>

#include <algorithm>
#include <cmath>

namespace {

constexpr int BoundsProgressSamples = 20;
constexpr int BoundsMargin = 2;

enum class LampSide {
    Top,
    Bottom,
    Left,
    Right,
};

LampSide resolveSide(const QRect &start, const QRect &end, DockEdge edge)
{
    switch (edge) {
    case DockEdge::Top:
        return LampSide::Top;
    case DockEdge::Left:
        return LampSide::Left;
    case DockEdge::Right:
        return LampSide::Right;
    case DockEdge::None:
    default:
        break;
    }
    const QPointF delta = QPointF(end.center()) - QPointF(start.center());
    if (std::abs(delta.x()) > std::abs(delta.y()))
        return delta.x() < 0 ? LampSide::Left : LampSide::Right;
    return delta.y() < 0 ? LampSide::Top : LampSide::Bottom;
}

QList<int> gridLines(int length)
{
    QList<int> lines;
    for (int value = 0; value < length; value += MagicLampAnimation::GridCellSize)
        lines.append(value);
    if (lines.isEmpty() || lines.last() != length)
        lines.append(length);
    return lines;
}

qreal progressFactor(qreal offset, qreal denominator)
{
    if (qFuzzyIsNull(denominator))
        return 1.0;
    return std::abs(std::min(offset / denominator, 1.0));
}

// Port of KWin's magiclamp vertex deformation (src/effects/magiclamp/magiclamp.cpp).
// local point is in window-local coordinates, result is in global screen coordinates.
QPointF deformPoint(const QRect &start, const QRect &end, LampSide side,
                    qreal localX, qreal localY, qreal progress)
{
    const qreal width = start.width();
    const qreal height = start.height();
    if (width <= 0.0 || height <= 0.0)
        return QPointF(start.topLeft()) + QPointF(localX, localY);
    const qreal geoX = start.x();
    const qreal geoY = start.y();
    const qreal iconX = end.x();
    const qreal iconY = end.y();
    const qreal iconW = end.width();
    const qreal iconH = end.height();

    auto mapX = [&](qreal pp) {
        return (iconX + iconW * (localX / width) - (localX + geoX)) * pp + localX;
    };
    auto mapY = [&](qreal pp) {
        return (iconY + iconH * (localY / height) - (localY + geoY)) * pp + localY;
    };

    switch (side) {
    case LampSide::Bottom: {
        const qreal qf = localY + (height - localY) * progress;
        const qreal cube = (qf * qf * qf) / (height * height * height);
        const qreal offset = (iconY + localY - geoY) * progress * cube;
        const qreal pp = progressFactor(offset, iconY + iconH - geoY - localY);
        return QPointF(geoX + mapX(pp), geoY + localY + offset);
    }
    case LampSide::Top: {
        const qreal qf = height - localY + localY * progress;
        const qreal cube = (qf * qf * qf) / (height * height * height);
        const qreal offset = (geoY - iconH + height + localY - iconY)
            * progress * cube;
        const qreal pp = progressFactor(offset,
                                        geoY - iconH + height - iconY - (height - localY));
        return QPointF(geoX + mapX(pp), geoY + localY - offset);
    }
    case LampSide::Left: {
        const qreal qf = width - localX + localX * progress;
        const qreal cube = (qf * qf * qf) / (width * width * width);
        qreal offset = (geoX - iconW + width + localX - iconX) * progress * cube;
        const qreal pp = progressFactor(offset,
                                        geoX - iconW + width - iconX - (width - localX));
        offset = -offset;
        return QPointF(geoX + localX + offset, geoY + mapY(pp));
    }
    case LampSide::Right: {
        const qreal qf = localX + (width - localX) * progress;
        const qreal cube = (qf * qf * qf) / (width * width * width);
        const qreal offset = (iconX + localX - geoX) * progress * cube;
        const qreal pp = progressFactor(offset, iconX + iconW - geoX - localX);
        return QPointF(geoX + localX + offset, geoY + mapY(pp));
    }
    }
    return QPointF(geoX + localX, geoY + localY);
}

// Top-left fill rule: a pixel center on a shared edge belongs to exactly one
// triangle, preventing duplicate alpha blending along mesh seams.
bool edgeIncluded(qreal weight, const QPointF &from, const QPointF &to)
{
    constexpr qreal Epsilon = 1e-9;
    if (weight > Epsilon)
        return true;
    if (weight < -Epsilon)
        return false;
    const qreal dx = to.x() - from.x();
    const qreal dy = to.y() - from.y();
    return dy < 0.0 || (std::abs(dy) <= Epsilon && dx > 0.0);
}

class MeshRasterizer
{
public:
    MeshRasterizer(const QImage &source, QImage &target)
        : m_source(source)
        , m_target(target)
        , m_width(target.width())
        , m_height(target.height())
    {
    }

    void drawTriangle(QPointF t0, QPointF t1, QPointF t2,
                      QPointF s0, QPointF s1, QPointF s2)
    {
        qreal area = (t1.x() - t0.x()) * (t2.y() - t0.y())
            - (t2.x() - t0.x()) * (t1.y() - t0.y());
        if (std::abs(area) < 1e-6)
            return;
        if (area < 0.0) {
            std::swap(t1, t2);
            std::swap(s1, s2);
            area = -area;
        }
        const qreal invArea = 1.0 / area;
        const int minX = std::max(0, int(std::floor(
            std::min({t0.x(), t1.x(), t2.x()}))));
        const int maxX = std::min(m_width - 1, int(std::ceil(
            std::max({t0.x(), t1.x(), t2.x()}))) - 1);
        const int minY = std::max(0, int(std::floor(
            std::min({t0.y(), t1.y(), t2.y()}))));
        const int maxY = std::min(m_height - 1, int(std::ceil(
            std::max({t0.y(), t1.y(), t2.y()}))) - 1);
        for (int y = minY; y <= maxY; ++y) {
            QRgb *dst = reinterpret_cast<QRgb *>(m_target.scanLine(y));
            const qreal py = y + 0.5;
            for (int x = minX; x <= maxX; ++x) {
                const qreal px = x + 0.5;
                const qreal w0 = ((t1.x() - px) * (t2.y() - py)
                                  - (t2.x() - px) * (t1.y() - py)) * invArea;
                if (!edgeIncluded(w0, t1, t2))
                    continue;
                const qreal w1 = ((t2.x() - px) * (t0.y() - py)
                                  - (t0.x() - px) * (t2.y() - py)) * invArea;
                if (!edgeIncluded(w1, t2, t0))
                    continue;
                const qreal w2 = 1.0 - w0 - w1;
                if (!edgeIncluded(w2, t0, t1))
                    continue;
                const qreal sx = w0 * s0.x() + w1 * s1.x() + w2 * s2.x();
                const qreal sy = w0 * s0.y() + w1 * s1.y() + w2 * s2.y();
                blendPixel(dst[x], sampleSource(sx, sy));
            }
        }
    }

private:
    QRgb sampleSource(qreal sx, qreal sy) const
    {
        const int sw = m_source.width();
        const int sh = m_source.height();
        const qreal px = std::clamp(sx - 0.5, 0.0, qreal(sw - 1));
        const qreal py = std::clamp(sy - 0.5, 0.0, qreal(sh - 1));
        const int x0 = int(std::floor(px));
        const int y0 = int(std::floor(py));
        const int x1 = std::min(x0 + 1, sw - 1);
        const int y1 = std::min(y0 + 1, sh - 1);
        const qreal tx = px - x0;
        const qreal ty = py - y0;
        const QRgb *row0 = reinterpret_cast<const QRgb *>(m_source.constScanLine(y0));
        const QRgb *row1 = reinterpret_cast<const QRgb *>(m_source.constScanLine(y1));
        const QRgb p00 = row0[x0];
        const QRgb p10 = row0[x1];
        const QRgb p01 = row1[x0];
        const QRgb p11 = row1[x1];
        auto channel = [&](int c00, int c10, int c01, int c11) {
            const qreal top = c00 + (c10 - c00) * tx;
            const qreal bottom = c01 + (c11 - c01) * tx;
            return int(top + (bottom - top) * ty + 0.5);
        };
        return qRgba(channel(qRed(p00), qRed(p10), qRed(p01), qRed(p11)),
                     channel(qGreen(p00), qGreen(p10), qGreen(p01), qGreen(p11)),
                     channel(qBlue(p00), qBlue(p10), qBlue(p01), qBlue(p11)),
                     channel(qAlpha(p00), qAlpha(p10), qAlpha(p01), qAlpha(p11)));
    }

    static void blendPixel(QRgb &dst, QRgb src)
    {
        const int sa = qAlpha(src);
        if (sa == 0)
            return;
        if (sa == 255) {
            dst = src;
            return;
        }
        const int inv = 255 - sa;
        dst = qRgba(qRed(src) + (qRed(dst) * inv + 127) / 255,
                    qGreen(src) + (qGreen(dst) * inv + 127) / 255,
                    qBlue(src) + (qBlue(dst) * inv + 127) / 255,
                    sa + (qAlpha(dst) * inv + 127) / 255);
    }

    const QImage &m_source;
    QImage &m_target;
    int m_width;
    int m_height;
};

} // namespace

MagicLampAnimation::MagicLampAnimation(const QPixmap &snapshot, const QRect &start,
                                       const QRect &end, DockEdge edge, QWidget *parent)
    : QWidget(parent)
    , m_start(start)
    , m_end(end)
    , m_edge(edge)
{
    if (!snapshot.isNull()) {
        m_source = snapshot.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_source.setDevicePixelRatio(1.0);
    }
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::NoDropShadowWindowHint | Qt::WindowTransparentForInput
                   | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    OverlayWindow::apply(this);
    setGeometry(animationBounds(start, end, edge));
}

QRect MagicLampAnimation::animationBounds(const QRect &start, const QRect &end, DockEdge edge)
{
    if (!start.isValid() || !end.isValid())
        return start.united(end);
    const LampSide side = resolveSide(start, end, edge);
    const QList<int> xs = gridLines(start.width());
    const QList<int> ys = gridLines(start.height());

    qreal minX = start.x();
    qreal maxX = start.x() + start.width();
    qreal minY = start.y();
    qreal maxY = start.y() + start.height();
    for (int step = 0; step <= BoundsProgressSamples; ++step) {
        const qreal progress = step / qreal(BoundsProgressSamples);
        for (int y : ys) {
            for (int x : xs) {
                const QPointF point = deformPoint(start, end, side, x, y, progress);
                minX = std::min(minX, point.x());
                maxX = std::max(maxX, point.x());
                minY = std::min(minY, point.y());
                maxY = std::max(maxY, point.y());
            }
        }
    }
    QRect bounds = QRectF(minX, minY, maxX - minX, maxY - minY).toAlignedRect()
                       .united(end)
                       .adjusted(-BoundsMargin, -BoundsMargin, BoundsMargin, BoundsMargin);
    QRect screens;
    for (QScreen *screen : QGuiApplication::screens())
        screens = screens.united(screen->geometry());
    if (screens.isValid()) {
        const QRect clipped = bounds.intersected(screens);
        if (clipped.isValid())
            bounds = clipped;
    }
    return bounds;
}

void MagicLampAnimation::start()
{
    show();
    raise();
    m_animation = new QPropertyAnimation(this, "progress", this);
    m_animation->setDuration(DurationMs);
    m_animation->setStartValue(0.0);
    m_animation->setEndValue(1.0);
    m_animation->setEasingCurve(QEasingCurve::Linear);
    connect(m_animation, &QPropertyAnimation::finished, this, [this] {
        hide();
        emit finished();
        deleteLater();
    });
    m_animation->start();
}

void MagicLampAnimation::setProgress(qreal progress)
{
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    if (qFuzzyCompare(m_progress + 1.0, clamped + 1.0))
        return;
    m_progress = clamped;
    update();
}

void MagicLampAnimation::paintEvent(QPaintEvent *)
{
    if (m_source.isNull() || m_start.width() <= 0 || m_start.height() <= 0)
        return;

    const qreal dpr = devicePixelRatioF();
    const int frameWidth = std::max(1, qRound(width() * dpr));
    const int frameHeight = std::max(1, qRound(height() * dpr));
    if (m_frame.size() != QSize(frameWidth, frameHeight))
        m_frame = QImage(frameWidth, frameHeight, QImage::Format_ARGB32_Premultiplied);
    m_frame.fill(Qt::transparent);

    const LampSide side = resolveSide(m_start, m_end, m_edge);
    const QList<int> xs = gridLines(m_start.width());
    const QList<int> ys = gridLines(m_start.height());
    const QPointF origin = geometry().topLeft();
    const qreal sourceW = m_source.width();
    const qreal sourceH = m_source.height();
    const qreal startW = m_start.width();
    const qreal startH = m_start.height();
    auto targetPoint = [&](int x, int y) {
        const QPointF global = deformPoint(m_start, m_end, side, x, y, m_progress);
        return QPointF((global.x() - origin.x()) * dpr, (global.y() - origin.y()) * dpr);
    };
    auto sourcePoint = [&](int x, int y) {
        return QPointF(x / startW * sourceW, y / startH * sourceH);
    };

    MeshRasterizer rasterizer(m_source, m_frame);
    for (int yi = 0; yi + 1 < ys.size(); ++yi) {
        const int y0 = ys.at(yi);
        const int y1 = ys.at(yi + 1);
        for (int xi = 0; xi + 1 < xs.size(); ++xi) {
            const int x0 = xs.at(xi);
            const int x1 = xs.at(xi + 1);
            const QPointF t00 = targetPoint(x0, y0);
            const QPointF t10 = targetPoint(x1, y0);
            const QPointF t11 = targetPoint(x1, y1);
            const QPointF t01 = targetPoint(x0, y1);
            const QPointF s00 = sourcePoint(x0, y0);
            const QPointF s10 = sourcePoint(x1, y0);
            const QPointF s11 = sourcePoint(x1, y1);
            const QPointF s01 = sourcePoint(x0, y1);
            rasterizer.drawTriangle(t00, t10, t11, s00, s10, s11);
            rasterizer.drawTriangle(t00, t11, t01, s00, s11, s01);
        }
    }

    QPainter painter(this);
    painter.drawImage(QRectF(0, 0, width(), height()), m_frame);
}

void MagicLampAnimation::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    OverlayWindow::schedule(this);
}
