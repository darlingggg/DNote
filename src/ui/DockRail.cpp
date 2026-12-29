#include "DockRail.h"

#include "OverlayWindow.h"

#include <QEasingCurve>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHideEvent>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QRegularExpression>
#include <QScreen>
#include <QTextDocumentFragment>
#include <QShowEvent>
#include <QTextLayout>
#include <QTextLine>
#include <QTextOption>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>

namespace {

constexpr int TabInset = 4;
constexpr int TabGap = 3;
constexpr int RailEnds = TabInset * 2 - TabGap;
constexpr int EdgeGap = 2;

int tabStep(DockEdge edge)
{
    return (edge == DockEdge::Top ? 28 : 32) + TabGap;
}

// Win branch dock preview geometry and styling.
constexpr int PreviewWidth = 208;
constexpr int PreviewHeight = 58;
constexpr int TaskPreviewHeight = 82;
constexpr int PreviewGap = 8;
constexpr int PreviewRadius = 10;
constexpr int PreviewHoverDelay = 210;
constexpr int PreviewRevealDuration = 155;
constexpr int PreviewHideDuration = 180;
constexpr int PreviewMaxTextLength = 400;

constexpr qreal CardLeft = 4;
constexpr qreal CardTop = 3;
constexpr qreal CardWidth = 200;
constexpr qreal TextLeft = CardLeft + 23;
constexpr qreal TextWidth = CardWidth - 33;
constexpr qreal TextLineHeight = 16.8;

QColor mixColor(const QColor &from, const QColor &to, qreal factor)
{
    const qreal clamped = std::clamp(factor, 0.0, 1.0);
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * clamped,
                            from.greenF() + (to.greenF() - from.greenF()) * clamped,
                            from.blueF() + (to.blueF() - from.blueF()) * clamped,
                            from.alphaF() + (to.alphaF() - from.alphaF()) * clamped);
}

// The outer ends follow the shell. Adjacent tabs have smaller inside radii.
QPainterPath tabShape(const QRectF &rect, bool horizontal, bool first, bool last)
{
    const qreal start = first ? 8 : 5;
    const qreal end = last ? 8 : 5;
    const qreal tr = horizontal ? end : start;
    const qreal bl = horizontal ? start : end;
    const auto x = rect.left(), y = rect.top(), r = rect.right(), b = rect.bottom();
    QPainterPath path;
    path.moveTo(x + start, y);
    path.arcTo(r - 2 * tr, y, 2 * tr, 2 * tr, 90, -90);
    path.arcTo(r - 2 * end, b - 2 * end, 2 * end, 2 * end, 0, -90);
    path.arcTo(x, b - 2 * bl, 2 * bl, 2 * bl, -90, -90);
    path.arcTo(x, y, 2 * start, 2 * start, 180, -90);
    path.closeSubpath();
    return path;
}

void paintShell(QPainter &painter, const QRectF &frame)
{
    QPainterPath shell;
    shell.addRoundedRect(frame, 12, 12);
    painter.fillPath(shell, QColor(57, 69, 82, 184));
    painter.save();
    painter.setClipPath(shell);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(232, 237, 243, 83), 2));
    painter.drawPath(shell);
    QLinearGradient shine(0, 1, 0, 3);
    shine.setColorAt(0, QColor(255, 255, 255, 36));
    shine.setColorAt(1, QColor(255, 255, 255, 0));
    painter.fillRect(frame.adjusted(1, 1, -1, -1), shine);
    painter.restore();
}

} // namespace

DockTasks DockTasks::fromNote(const Note &note)
{
    DockTasks tasks;
    // Web snapshots use marked paragraphs or keep nested task list HTML.
    // Only parse the first open item's label as rich text.
    if (note.contentHtml.contains(QStringLiteral("data-checked"))) {
        static const QRegularExpression item(QStringLiteral(
            R"(<(?:li|p)\b[^>]*\bdata-checked=["'](true|false)["'][^>]*>)"));
        auto matches = item.globalMatch(note.contentHtml);
        while (matches.hasNext()) {
            const auto match = matches.next();
            ++tasks.total;
            if (match.capturedView(1) == QStringLiteral("true")) {
                ++tasks.done;
            } else if (tasks.next.isEmpty()) {
                const auto start = match.capturedEnd();
                const auto end = note.contentHtml.indexOf(QStringLiteral("</p>"), start);
                const auto label = note.contentHtml.mid(start, end < 0 ? 500 : end - start);
                tasks.next = QTextDocumentFragment::fromHtml(label).toPlainText().simplified();
                if (tasks.next.startsWith(QChar(0x2610)))
                    tasks.next = tasks.next.mid(1).trimmed();
            }
        }
        if (tasks.total)
            return tasks;
    }

    // Older native notes have the checkbox in their plain text.
    for (auto line : QStringView(note.plainText).tokenize(QLatin1Char('\n'))) {
        line = line.trimmed();
        if (line.startsWith(QStringLiteral("☑ "))) {
            ++tasks.done;
        } else if (line.startsWith(QStringLiteral("☐ "))) {
            if (tasks.next.isEmpty())
                tasks.next = line.mid(2).trimmed().toString();
        } else {
            continue;
        }
        ++tasks.total;
    }
    return tasks;
}

DockPreview::DockPreview(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::NoDropShadowWindowHint | Qt::WindowTransparentForInput
                   | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    OverlayWindow::apply(this);
    setFixedSize(PreviewWidth, PreviewHeight);
    setObjectName(QStringLiteral("dockPreview"));

    m_font = Theme::uiFont();
    m_font.setPixelSize(12);

    m_animation = new QPropertyAnimation(this, "progress", this);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animation, &QPropertyAnimation::finished, this, [this] {
        if (m_hideOnFinish)
            hide();
    });
}

void DockPreview::setProgress(qreal progress)
{
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    if (qFuzzyCompare(m_progress + 1.0, clamped + 1.0))
        return;
    m_progress = clamped;
    update();
}

void DockPreview::setContent(const QString &preview, const QColor &paper, DockEdge edge,
                             const DockTasks &tasks)
{
    m_tasks = tasks;
    setFixedSize(PreviewWidth, tasks.total ? TaskPreviewHeight : PreviewHeight);
    QString normalized = preview.simplified();
    if (normalized.size() > PreviewMaxTextLength) {
        int cut = PreviewMaxTextLength;
        // Do not split a UTF-16 surrogate pair at the truncation point.
        if (cut > 0 && normalized.at(cut - 1).isHighSurrogate())
            --cut;
        normalized = normalized.left(cut) + QStringLiteral("…");
    }
    m_text = normalized;
    m_paper = paper.isValid() ? paper : Theme::notePalette(NoteColor::Yellow).paper;
    m_edge = edge;
    rebuildLines();
    update();
}

QString DockPreview::previewText() const
{
    return m_text.isEmpty() ? QStringLiteral("空白便签") : m_text;
}

void DockPreview::animateIn()
{
    if (!isVisible()) {
        setProgress(0.0);
        show();
    }
    if (m_progress >= 1.0) {
        update();
        return;
    }
    m_animation->stop();
    m_hideOnFinish = false;
    m_animation->setDuration(PreviewRevealDuration);
    m_animation->setStartValue(m_progress);
    m_animation->setEndValue(1.0);
    m_animation->start();
}

void DockPreview::animateOut()
{
    if (!isVisible())
        return;
    m_animation->stop();
    m_hideOnFinish = true;
    m_animation->setDuration(PreviewHideDuration);
    m_animation->setStartValue(m_progress);
    m_animation->setEndValue(0.0);
    m_animation->start();
}

void DockPreview::hideImmediately()
{
    m_animation->stop();
    m_hideOnFinish = false;
    m_progress = 0.0;
    hide();
    update();
}

void DockPreview::rebuildLines()
{
    m_lines.clear();
    const QString text = previewText();
    const QFontMetricsF metrics(m_font);
    QString remaining = text;
    for (int lineIndex = 0; lineIndex < 2 && !remaining.isEmpty(); ++lineIndex) {
        if (lineIndex == 1) {
            const QString elided = metrics.elidedText(remaining, Qt::ElideRight, TextWidth);
            if (!elided.isEmpty())
                m_lines.append(elided);
            break;
        }
        QTextLayout layout(remaining, m_font);
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);
        layout.beginLayout();
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            layout.endLayout();
            break;
        }
        line.setLineWidth(TextWidth);
        layout.endLayout();
        const int length = line.textLength();
        if (length <= 0 || length >= remaining.size()) {
            m_lines.append(remaining);
            remaining.clear();
            break;
        }
        const QString segment = remaining.left(length).trimmed();
        if (!segment.isEmpty())
            m_lines.append(segment);
        remaining = remaining.mid(length);
        while (!remaining.isEmpty() && remaining.at(0).isSpace())
            remaining.remove(0, 1);
    }
}

void DockPreview::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal progress = std::clamp(m_progress, 0.0, 1.0);
    painter.setOpacity(progress);

    const QRectF card(CardLeft, CardTop, CardWidth, height() - 8);
    const QRectF clipBase = card.adjusted(-5, -5, 5, 5).intersected(QRectF(rect()));
    QRectF reveal = clipBase;
    switch (m_edge) {
    case DockEdge::Left:
        reveal.setWidth(clipBase.width() * (0.45 + 0.55 * progress));
        break;
    case DockEdge::Right: {
        const qreal width = clipBase.width() * (0.45 + 0.55 * progress);
        reveal.setLeft(clipBase.right() - width);
        break;
    }
    case DockEdge::Top: {
        const qreal width = clipBase.width() * (0.44 + 0.56 * progress);
        reveal.setLeft(clipBase.center().x() - width / 2.0);
        reveal.setWidth(width);
        break;
    }
    case DockEdge::None:
    default:
        break;
    }
    painter.setClipRect(reveal);

    painter.setPen(Qt::NoPen);
    for (int i = 4; i >= 1; --i) {
        painter.setBrush(QColor(23, 27, 41, 12));
        const qreal grow = i * 0.5;
        painter.drawRoundedRect(card.adjusted(-grow, -grow + 2.0, grow, grow + 2.0),
                                PreviewRadius + grow, PreviewRadius + grow);
    }

    const QColor background = mixColor(m_paper, QColor(251, 251, 253), 0.64);
    painter.setPen(QPen(QColor(0x29, 0x2d, 0x36, 0x29), 1));
    painter.setBrush(background);
    painter.drawRoundedRect(card, PreviewRadius, PreviewRadius);

    const QRectF strip(card.left() + 10.0, card.center().y() - 10.5, 4.0, 21.0);
    painter.setBrush(m_paper);
    painter.setPen(QPen(QColor(0, 0, 0, 0x15), 1));
    painter.drawRoundedRect(strip.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);

    painter.setFont(m_font);
    painter.setPen(QColor(0x29, 0x2d, 0x36));
    if (m_tasks.total) {
        QFont title = m_font;
        title.setWeight(QFont::DemiBold);
        painter.setFont(title);
        painter.drawText(QRectF(TextLeft, 10, TextWidth, 18), Qt::AlignVCenter,
                         QFontMetrics(title).elidedText(previewText(), Qt::ElideRight, TextWidth));
        painter.setFont(m_font);
        const QString count = QStringLiteral("%1/%2").arg(m_tasks.done).arg(m_tasks.total);
        const QFontMetrics metrics(m_font);
        const qreal width = TextWidth - metrics.horizontalAdvance(count) - 10;
        painter.drawText(QRectF(TextLeft, 31, TextWidth, 18), Qt::AlignVCenter | Qt::AlignRight, count);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(20, 40, 55, 30));
        painter.drawRoundedRect(QRectF(TextLeft, 38, width, 5), 2.5, 2.5);
        painter.setBrush(QColor(36, 157, 102));
        painter.drawRoundedRect(QRectF(TextLeft, 38, width * m_tasks.done / m_tasks.total, 5), 2.5, 2.5);
        painter.setPen(QColor(72, 79, 88));
        const QString next = m_tasks.done == m_tasks.total ? QStringLiteral("待办已全部完成")
                           : m_tasks.next.isEmpty() ? QStringLiteral("未命名待办") : m_tasks.next;
        painter.drawText(QRectF(TextLeft, 51, TextWidth, 18), Qt::AlignVCenter,
                         metrics.elidedText(next, Qt::ElideRight, TextWidth));
        return;
    }
    const QFontMetricsF metrics(m_font);
    qreal y = card.top() + 7.0
        + (card.height() - 14.0 - m_lines.size() * TextLineHeight) / 2.0;
    for (const QString &line : m_lines) {
        const qreal baseline = y + (TextLineHeight - metrics.height()) / 2.0 + metrics.ascent();
        painter.drawText(QPointF(TextLeft, baseline), line);
        y += TextLineHeight;
    }
}

void DockPreview::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    OverlayWindow::schedule(this);
}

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
    OverlayWindow::apply(this);

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(PreviewHoverDelay);
    connect(m_previewTimer, &QTimer::timeout, this, &DockRail::showPreviewForHover);
}

void DockRail::setTabs(const QList<DockTab> &tabs, const QRect &available)
{
    hidePreview(true);
    m_tabs = tabs;
    m_hoverIndex = -1;
    const QSize size = available.isValid() ? railGeometry(available, m_edge, tabs.size()).size()
                                           : railSize(m_edge, tabs.size());
    const int length = m_edge == DockEdge::Top ? size.width() : size.height();
    m_visibleTabs = (length - RailEnds) / tabStep(m_edge);
    m_firstTab = std::clamp(m_firstTab, 0, std::max(0, int(tabs.size()) - m_visibleTabs));
    m_wheelDelta = 0;
    setFixedSize(size);
    update();
}

QSize DockRail::railSize(DockEdge edge, int count)
{
    const int thickness = edge == DockEdge::Top ? 28 : 25;
    const int length = count <= 0 ? thickness : RailEnds + std::min(count, 25) * tabStep(edge);
    return edge == DockEdge::Top ? QSize(length, thickness) : QSize(thickness, length);
}

QRect DockRail::railGeometry(const QRect &available, DockEdge edge, int count)
{
    // Keep whole tabs within the work area, including on short screens.
    const int length = edge == DockEdge::Top ? available.width() : available.height();
    const int capacity = std::max(1, (length - 20 - RailEnds) / tabStep(edge));
    const QSize size = railSize(edge, std::min(count, capacity));
    int x = available.left();
    int y = available.top();
    switch (edge) {
    case DockEdge::Left:
        x += EdgeGap;
        y = available.top() + std::max(0, (available.height() - size.height()) / 2);
        break;
    case DockEdge::Right:
        x = available.right() - size.width() + 1 - EdgeGap;
        y = available.top() + std::max(0, (available.height() - size.height()) / 2);
        break;
    case DockEdge::Top:
        y += EdgeGap;
        x = available.left() + std::max(0, (available.width() - size.width()) / 2);
        break;
    case DockEdge::None:
    default:
        break;
    }
    return QRect(QPoint(x, y), size);
}

QRect DockRail::previewGeometry(const QRect &railRect, const QRect &tabRect,
                                DockEdge edge, const QRect &available, bool withTasks)
{
    const QSize size(PreviewWidth, withTasks ? TaskPreviewHeight : PreviewHeight);
    const QPoint center = tabRect.center();
    int x = railRect.left();
    int y = railRect.top();
    switch (edge) {
    case DockEdge::Left:
        x = railRect.x() + railRect.width() + PreviewGap;
        y = center.y() - size.height() / 2;
        break;
    case DockEdge::Right:
        x = railRect.x() - size.width() - PreviewGap;
        y = center.y() - size.height() / 2;
        break;
    case DockEdge::Top:
        x = center.x() - size.width() / 2;
        y = railRect.y() + railRect.height() + PreviewGap;
        break;
    case DockEdge::None:
    default:
        break;
    }
    const int maxX = std::max(available.x(), available.x() + available.width() - size.width());
    const int maxY = std::max(available.y(), available.y() + available.height() - size.height());
    x = std::clamp(x, available.x(), maxX);
    y = std::clamp(y, available.y(), maxY);
    return QRect(QPoint(x, y), size);
}

DockEdge DockRail::edgeAt(const QPoint &globalPosition, const QRect &available, int margin)
{
    return edgeAt(QRect(), globalPosition, available, margin);
}

DockEdge DockRail::edgeAt(const QRect &window, const QPoint &globalPosition,
                          const QRect &available, int margin)
{
    int left = std::max(0, globalPosition.x() - available.left());
    int right = std::max(0, available.right() - globalPosition.x());
    int top = std::max(0, globalPosition.y() - available.top());
    if (available.intersects(window)) {
        if (top <= margin)
            return DockEdge::Top;
        left = std::min(left, std::max(0, window.left() - available.left()));
        right = std::min(right, std::max(0, available.right() - window.right()));
        // At a corner the side wins unless the pointer itself reaches the top.
        if (left <= margin && right <= margin)
            return globalPosition.x() < available.center().x() ? DockEdge::Left : DockEdge::Right;
        if (left <= margin || right <= margin)
            return left <= margin ? DockEdge::Left : DockEdge::Right;
        top = std::min(top, std::max(0, window.top() - available.top()));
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
    const int start = TabInset + (index - m_firstTab) * tabStep(m_edge);
    if (m_edge == DockEdge::Top)
        return QRect(start, TabInset, 28, height() - TabInset * 2);
    return QRect(TabInset, start, width() - TabInset * 2, 32);
}

int DockRail::tabAt(const QPoint &position) const
{
    for (int i = m_firstTab; i < m_firstTab + m_visibleTabs; ++i) {
        if (tabRect(i).adjusted(-TabInset, -TabInset, TabInset, TabInset).contains(position))
            return i;
    }
    return -1;
}

void DockRail::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    paintShell(painter, rect());
    const bool horizontal = m_edge == DockEdge::Top;
    for (int i = m_firstTab; i < m_firstTab + m_visibleTabs; ++i) {
        const DockTab &tab = m_tabs.at(i);
        QRectF rect = tabRect(i);
        if (m_pressedTab == i && !m_moved)
            rect = rect.marginsRemoved(QMarginsF(rect.width() * .05, rect.height() * .05,
                                                  rect.width() * .05, rect.height() * .05));
        const auto shape = tabShape(rect, horizontal, i == m_firstTab, i + 1 == m_firstTab + m_visibleTabs);
        const QColor base = tab.swatch.isValid() ? tab.swatch : tab.paper;
        painter.fillPath(shape.translated(0, 1), QColor(0, 0, 0, 40));
        painter.setPen(QPen(QColor(0, 0, 0, 24), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(shape.translated(0, 1));
        painter.fillPath(shape, m_hoverIndex == i ? mixColor(base, Qt::white, .25) : base);
        painter.save();
        painter.setClipPath(shape);
        painter.setPen(QPen(QColor(255, 255, 255, 100), 2));
        painter.drawPath(shape);
        painter.fillRect(QRectF(rect.x() + 3, rect.y() + 1, rect.width() - 6, 1), QColor(255, 255, 255, 71));
        painter.restore();
        if (tab.tasks.total) {
            QRectF track(0, 0, horizontal ? 16 : 3, horizontal ? 3 : 16);
            track.moveCenter(rect.center());
            QColor ink = tab.ink;
            ink.setAlpha(66);
            painter.setPen(Qt::NoPen);
            painter.setBrush(ink);
            painter.drawRoundedRect(track, 1.5, 1.5);
            const qreal fraction = qreal(tab.tasks.done) / tab.tasks.total;
            if (horizontal)
                track.setWidth(track.width() * fraction);
            else
                track.setTop(track.bottom() - track.height() * fraction);
            ink.setAlpha(185);
            painter.setBrush(ink);
            painter.drawRoundedRect(track, 1.5, 1.5);
        }
    }
}

void DockRail::mousePressEvent(QMouseEvent *event)
{
    const int index = tabAt(event->pos());
    if (event->button() == Qt::LeftButton) {
        cancelDrag();
        hidePreview(true);
        m_dragging = true;
        m_moved = false;
        m_pressedTab = index;
        m_pressGlobal = event->globalPosition().toPoint();
        m_dragOffset = m_pressGlobal - frameGeometry().topLeft();
        grabMouse();
        update();
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton) {
        // A right click during a left drag consumes the left release; reset the
        // drag before entering the nested menu event loop.
        cancelDrag();
        hidePreview(true);
        if (index >= 0) {
            QMenu menu(this);
            const QString id = m_tabs.at(index).id;
            QAction *expand = menu.addAction(QStringLiteral("展开便签"));
            QAction *store = menu.addAction(QStringLiteral("入库"));
            menu.addSeparator();
            QAction *remove = menu.addAction(QStringLiteral("永久删除"));
            QAction *chosen = menu.exec(event->globalPosition().toPoint());
            if (chosen == expand)
                emit expandRequested(id);
            else if (chosen == store)
                emit storeRequested(id);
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
            hidePreview(true);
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
        hidePreview(false);
        if (index >= 0)
            schedulePreview(index);
    }
    QWidget::mouseMoveEvent(event);
}

void DockRail::wheelEvent(QWheelEvent *event)
{
    if (m_dragging || m_visibleTabs >= m_tabs.size())
        return;
    const QPoint delta = event->angleDelta();
    m_wheelDelta += std::abs(delta.x()) > std::abs(delta.y()) ? delta.x() : delta.y();
    const int steps = m_wheelDelta / 120;
    m_wheelDelta %= 120;
    const int first = std::clamp(m_firstTab - steps, 0, int(m_tabs.size()) - m_visibleTabs);
    if (first != m_firstTab) {
        hidePreview(true);
        m_firstTab = first;
        m_hoverIndex = tabAt(event->position().toPoint());
        schedulePreview(m_hoverIndex);
        update();
    }
    event->accept();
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
        hidePreview(true);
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
    hidePreview(true);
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

void DockRail::schedulePreview(int index)
{
    if (m_dragging || index < 0 || index >= m_tabs.size())
        return;
    m_previewTimer->start();
}

DockPreview *DockRail::ensurePreview()
{
    if (!m_preview)
        m_preview = new DockPreview(this);
    return m_preview;
}

void DockRail::showPreviewForHover()
{
    if (m_dragging || m_hoverIndex < 0 || m_hoverIndex >= m_tabs.size())
        return;
    const DockTab &tab = m_tabs.at(m_hoverIndex);
    DockPreview *preview = ensurePreview();
    const QPoint origin = mapToGlobal(QPoint(0, 0));
    const QRect railRect(origin, size());
    const QRect localTab = tabRect(m_hoverIndex);
    const QRect globalTab(origin + localTab.topLeft(), localTab.size());

    QScreen *screen = nullptr;
    for (QScreen *candidate : QGuiApplication::screens()) {
        if (candidate->name() == m_screenName) {
            screen = candidate;
            break;
        }
    }
    if (!screen)
        screen = QGuiApplication::screenAt(globalTab.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry() : railRect;

    const QString text = tab.tasks.total || tab.preview.isEmpty() ? tab.title : tab.preview;
    preview->setContent(text, tab.paper, m_edge, tab.tasks);
    preview->setGeometry(previewGeometry(railRect, globalTab, m_edge, available, tab.tasks.total > 0));
    preview->animateIn();
    preview->raise();
}

void DockRail::hidePreview(bool immediate)
{
    if (m_previewTimer)
        m_previewTimer->stop();
    if (!m_preview)
        return;
    if (immediate)
        m_preview->hideImmediately();
    else
        m_preview->animateOut();
}

void DockRail::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    OverlayWindow::schedule(this);
}

void DockRail::leaveEvent(QEvent *event)
{
    m_hoverIndex = -1;
    update();
    hidePreview(false);
    QWidget::leaveEvent(event);
}
