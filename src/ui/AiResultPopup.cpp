#include "AiResultPopup.h"

#include "ai/AiPrompts.h"

#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSizePolicy>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QtMath>

namespace {

constexpr int kDefaultPopupWidth = 360;
constexpr int kMinBodyHeight = 56;
constexpr int kMaxBodyHeight = 220;
constexpr int kResizeBorder = 8;

} // namespace

AiResultPopup::AiResultPopup(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                         | Qt::WindowDoesNotAcceptFocus)
{
    setObjectName(QStringLiteral("aiResultPopup"));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    setMinimumSize(280, 140);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 11, 14, 11);
    layout->setSpacing(7);

    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("aiPopupTitle"));
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 13px; font-weight: 600;"));
    layout->addWidget(m_title);

    m_body = new QTextBrowser(this);
    m_body->setObjectName(QStringLiteral("aiPopupBody"));
    m_body->setReadOnly(true);
    m_body->setOpenExternalLinks(false);
    m_body->setFocusPolicy(Qt::NoFocus);
    m_body->setFrameShape(QFrame::NoFrame);
    m_body->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_body->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_body->setMinimumHeight(56);
    m_body->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_body->setStyleSheet(QStringLiteral(
        "QTextBrowser { background: transparent; border: none; color: #2B2B2B; font-size: 14px; }"));
    m_body->document()->setDocumentMargin(2);
    layout->addWidget(m_body, 1);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(6);
    buttons->addStretch(1);

    const QString buttonStyle = QStringLiteral(
        "QPushButton { border: 1px solid rgba(0,0,0,0.12); background: #FDFDFC; border-radius: 7px; "
        "padding: 5px 10px; color: #2B2B2B; font-size: 12px; }"
        "QPushButton:hover { background: rgba(0,0,0,0.05); }"
        "QPushButton:disabled { color: #9A9A9A; }");
    auto makeButton = [this, buttons, &buttonStyle](const QString &text, const QString &objectName) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(objectName);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(buttonStyle);
        buttons->addWidget(button);
        return button;
    };
    m_copy = makeButton(QStringLiteral("复制"), QStringLiteral("aiCopyButton"));
    m_replace = makeButton(QStringLiteral("替换"), QStringLiteral("aiReplaceButton"));
    m_cancel = makeButton(QStringLiteral("取消"), QStringLiteral("aiCancelButton"));
    layout->addLayout(buttons);

    connect(m_copy, &QPushButton::clicked, this, &AiResultPopup::copyRequested);
    connect(m_replace, &QPushButton::clicked, this, &AiResultPopup::replaceRequested);
    connect(m_cancel, &QPushButton::clicked, this, &AiResultPopup::cancelRequested);
    setButtons(false, false, QStringLiteral("取消"));
    adjustPopupSize();
    hide();
}

Qt::Edges AiResultPopup::edgesAt(const QPoint &position) const
{
    Qt::Edges edges;
    if (position.x() <= kResizeBorder)
        edges |= Qt::LeftEdge;
    if (position.x() >= width() - 1 - kResizeBorder)
        edges |= Qt::RightEdge;
    if (position.y() <= kResizeBorder)
        edges |= Qt::TopEdge;
    if (position.y() >= height() - 1 - kResizeBorder)
        edges |= Qt::BottomEdge;
    return edges;
}

Qt::CursorShape AiResultPopup::cursorForEdges(Qt::Edges edges) const
{
    const bool left = edges.testFlag(Qt::LeftEdge);
    const bool right = edges.testFlag(Qt::RightEdge);
    const bool top = edges.testFlag(Qt::TopEdge);
    const bool bottom = edges.testFlag(Qt::BottomEdge);
    if ((left && top) || (right && bottom))
        return Qt::SizeFDiagCursor;
    if ((right && top) || (left && bottom))
        return Qt::SizeBDiagCursor;
    if (left || right)
        return Qt::SizeHorCursor;
    if (top || bottom)
        return Qt::SizeVerCursor;
    return Qt::OpenHandCursor;
}

void AiResultPopup::setButtons(bool showCopy, bool showReplace, const QString &cancelText)
{
    m_copy->setVisible(showCopy);
    m_replace->setVisible(showReplace);
    m_cancel->setText(cancelText);
}

void AiResultPopup::clampToBounds()
{
    if (!m_bounds.isValid())
        return;
    const int targetWidth = qMin(width(), m_bounds.width());
    const int targetHeight = qMin(height(), m_bounds.height());
    if (targetWidth != width() || targetHeight != height())
        resize(targetWidth, targetHeight);
    const int maxX = m_bounds.right() - width() + 1;
    const int maxY = m_bounds.bottom() - height() + 1;
    const int x = qBound(m_bounds.left(), this->x(), qMax(m_bounds.left(), maxX));
    const int y = qBound(m_bounds.top(), this->y(), qMax(m_bounds.top(), maxY));
    if (x != this->x() || y != this->y())
        move(x, y);
}

void AiResultPopup::adjustPopupSize()
{
    if (!layout() || !m_body || !m_title || !m_cancel)
        return;
    if (!m_userResized) {
        const QMargins margins = layout()->contentsMargins();
        const int spacing = layout()->spacing();
        const int chromeHeight = margins.top() + margins.bottom()
            + m_title->sizeHint().height() + m_cancel->sizeHint().height()
            + spacing * 2;
        const int bodyWidth = kDefaultPopupWidth - margins.left() - margins.right() - 4;
        m_body->document()->setTextWidth(qMax(80, bodyWidth));
        const int bodyHeight = qBound(kMinBodyHeight,
                                      qCeil(m_body->document()->size().height()) + 12,
                                      kMaxBodyHeight);
        resize(kDefaultPopupWidth, qMax(minimumHeight(), chromeHeight + bodyHeight));
    } else {
        resize(qMax(minimumWidth(), width()), qMax(minimumHeight(), height()));
    }
    clampToBounds();
}

void AiResultPopup::showLoading(AiAction action)
{
    m_loading = true;
    m_markdown.clear();
    m_userResized = false;
    m_title->setText(aiActionTitle(action));
    m_body->setPlainText(action == AiAction::Translate
                             ? QStringLiteral("正在翻译，请稍候…")
                             : QStringLiteral("正在准备翻译讲解，请稍候…"));
    setButtons(false, false, QStringLiteral("取消"));
    adjustPopupSize();
}

void AiResultPopup::showResult(AiAction action, const QString &markdown)
{
    m_loading = false;
    m_markdown = markdown;
    m_title->setText(aiActionTitle(action));
    m_body->document()->setMarkdown(markdown);
    const bool canReplace = action != AiAction::TranslateExplain;
    setButtons(true, canReplace, canReplace ? QStringLiteral("取消") : QStringLiteral("关闭"));
    adjustPopupSize();
}

void AiResultPopup::showError(AiAction action, const QString &message)
{
    m_loading = false;
    m_markdown.clear();
    m_title->setText(aiActionTitle(action));
    m_body->setPlainText(message);
    setButtons(false, false, QStringLiteral("关闭"));
    adjustPopupSize();
}

void AiResultPopup::showHint(const QString &message)
{
    m_loading = false;
    m_markdown.clear();
    m_userResized = false;
    m_title->setText(QStringLiteral("AI 助手"));
    m_body->setPlainText(message);
    setButtons(false, false, QStringLiteral("关闭"));
    adjustPopupSize();
}

void AiResultPopup::placeNear(const QPoint &globalAnchor, const QRect &screenBounds)
{
    m_bounds = screenBounds;
    adjustPopupSize();
    const int margin = 8;
    int x = globalAnchor.x() - width() / 2;
    int y = globalAnchor.y() + 10;
    if (m_bounds.isValid()) {
        if (y + height() > m_bounds.bottom() - margin + 1)
            y = globalAnchor.y() - height() - 10;
        const int minX = m_bounds.left() + margin;
        const int maxX = m_bounds.right() - width() + 1 - margin;
        const int minY = m_bounds.top() + margin;
        const int maxY = m_bounds.bottom() - height() + 1 - margin;
        x = maxX < minX ? minX : qBound(minX, x, maxX);
        y = maxY < minY ? minY : qBound(minY, y, maxY);
    }
    move(x, y);
}

QString AiResultPopup::contentText() const
{
    return m_body ? m_body->toPlainText() : QString();
}

void AiResultPopup::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(0, 0, 0, 40), 1));
    painter.setBrush(QColor(253, 253, 252, 250));
    const QRect card = rect().adjusted(0, 0, -1, -1);
    painter.drawRoundedRect(card, 12, 12);

    painter.setPen(QPen(QColor(0, 0, 0, 70), 1));
    for (int index = 0; index < 3; ++index) {
        const int offset = 2 + index * 2;
        painter.drawLine(width() - 2 - offset, height() - 2,
                         width() - 2, height() - 2 - offset);
    }
}

void AiResultPopup::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        emit cancelRequested();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void AiResultPopup::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    m_pressGlobal = event->globalPosition().toPoint();
    m_startGeometry = geometry();
    const Qt::Edges edges = edgesAt(event->position().toPoint());
    if (edges != Qt::Edges()) {
        m_resizing = true;
        m_dragging = false;
        m_resizeEdges = edges;
        setCursor(cursorForEdges(edges));
    } else {
        m_dragging = true;
        m_resizing = false;
        m_resizeEdges = Qt::Edges();
        setCursor(Qt::ClosedHandCursor);
    }
    grabMouse();
    event->accept();
}

void AiResultPopup::mouseMoveEvent(QMouseEvent *event)
{
    if ((m_dragging || m_resizing) && !(event->buttons() & Qt::LeftButton)) {
        // The mouse grab can be lost without a release event (e.g. WM handoff).
        m_dragging = false;
        m_resizing = false;
        m_resizeEdges = Qt::Edges();
        if (QWidget::mouseGrabber() == this)
            releaseMouse();
        setCursor(Qt::OpenHandCursor);
        QWidget::mouseMoveEvent(event);
        return;
    }
    const QPoint delta = event->globalPosition().toPoint() - m_pressGlobal;
    if (m_resizing) {
        const QRect bounds = m_bounds.isValid() ? m_bounds : m_startGeometry;
        int left = m_startGeometry.left();
        int top = m_startGeometry.top();
        int right = m_startGeometry.right();
        int bottom = m_startGeometry.bottom();
        const int minW = minimumWidth();
        const int minH = minimumHeight();
        if (m_resizeEdges.testFlag(Qt::LeftEdge))
            left = qBound(bounds.left(), left + delta.x(), right - minW + 1);
        if (m_resizeEdges.testFlag(Qt::RightEdge))
            right = qBound(left + minW - 1, right + delta.x(), bounds.right());
        if (m_resizeEdges.testFlag(Qt::TopEdge))
            top = qBound(bounds.top(), top + delta.y(), bottom - minH + 1);
        if (m_resizeEdges.testFlag(Qt::BottomEdge))
            bottom = qBound(top + minH - 1, bottom + delta.y(), bounds.bottom());
        const QRect resized(QPoint(left, top), QPoint(right, bottom));
        if (resized != geometry()) {
            setGeometry(resized);
            m_userResized = true;
        }
        event->accept();
        return;
    }
    if (m_dragging) {
        QPoint target = m_startGeometry.topLeft() + delta;
        if (m_bounds.isValid()) {
            const int maxX = m_bounds.right() - width() + 1;
            const int maxY = m_bounds.bottom() - height() + 1;
            target.setX(maxX < m_bounds.left()
                            ? m_bounds.left()
                            : qBound(m_bounds.left(), target.x(), maxX));
            target.setY(maxY < m_bounds.top()
                            ? m_bounds.top()
                            : qBound(m_bounds.top(), target.y(), maxY));
        }
        move(target);
        event->accept();
        return;
    }
    const Qt::Edges edges = edgesAt(event->position().toPoint());
    setCursor(edges != Qt::Edges() ? cursorForEdges(edges) : Qt::OpenHandCursor);
    QWidget::mouseMoveEvent(event);
}

void AiResultPopup::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_dragging && !m_resizing) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    m_dragging = false;
    m_resizing = false;
    m_resizeEdges = Qt::Edges();
    if (QWidget::mouseGrabber() == this)
        releaseMouse();
    const Qt::Edges edges = edgesAt(event->position().toPoint());
    setCursor(edges != Qt::Edges() ? cursorForEdges(edges) : Qt::OpenHandCursor);
    event->accept();
}

void AiResultPopup::hideEvent(QHideEvent *event)
{
    if ((m_dragging || m_resizing) && QWidget::mouseGrabber() == this)
        releaseMouse();
    m_dragging = false;
    m_resizing = false;
    m_resizeEdges = Qt::Edges();
    QWidget::hideEvent(event);
}
