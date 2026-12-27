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

constexpr int kDefaultPopupWidth = 720;
constexpr int kDefaultPopupHeight = 405;
constexpr int kMinPopupWidth = 480;
constexpr int kMinPopupHeight = 270;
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
    setMinimumSize(kMinPopupWidth, kMinPopupHeight);
    m_palette = Theme::notePalette(NoteColor::Yellow);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 11, 14, 11);
    layout->setSpacing(7);

    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("aiPopupTitle"));
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 15px; font-weight: 600;"));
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
        "QTextBrowser { background: transparent; border: none; color: #2B2B2B; font-size: 15px; }"));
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
    applyPaletteToWidgets();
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
        QSize target(kDefaultPopupWidth, kDefaultPopupHeight);
        if (m_bounds.isValid()) {
            const QSize available(qMax(1, m_bounds.width() - 24),
                                  qMax(1, m_bounds.height() - 24));
            if (target.width() > available.width() || target.height() > available.height())
                target = target.scaled(available, Qt::KeepAspectRatio);
        }
        resize(qMax(kMinPopupWidth, target.width()),
               qMax(kMinPopupHeight, target.height()));
    } else {
        resize(qMax(minimumWidth(), width()), qMax(minimumHeight(), height()));
    }
    clampToBounds();
}

void AiResultPopup::setNoteColor(NoteColor color, const QString &customColor)
{
    m_palette = Theme::notePalette(color, customColor);
    applyPaletteToWidgets();
    update();
}

void AiResultPopup::applyPaletteToWidgets()
{
    const QColor ink = m_palette.ink;
    if (m_title) {
        m_title->setStyleSheet(QStringLiteral("color: %1; font-size: 15px; font-weight: 600;")
                                   .arg(ink.name(QColor::HexRgb)));
    }
    if (m_body) {
        m_body->setStyleSheet(
            QStringLiteral("QTextBrowser { background: transparent; border: none; color: %1; "
                           "font-size: 15px; selection-background-color: %2; "
                           "selection-color: %3; }")
                .arg(ink.name(QColor::HexRgb),
                     m_palette.selection.name(QColor::HexRgb),
                     m_palette.selectionText.name(QColor::HexRgb)));
    }
    const QString buttonStyle =
        QStringLiteral("QPushButton { border: 1px solid %1; background: %2; border-radius: 8px; "
                       "padding: 7px 16px; color: %3; font-size: 13px; }"
                       "QPushButton:hover { background: %4; }"
                       "QPushButton:pressed { background: %5; }"
                       "QPushButton:disabled { color: %6; }")
            .arg(m_palette.separator.name(QColor::HexRgb),
                 m_palette.topBar.name(QColor::HexRgb),
                 ink.name(QColor::HexRgb),
                 m_palette.selection.name(QColor::HexRgb),
                 m_palette.selection.name(QColor::HexRgb),
                 m_palette.muted.name(QColor::HexRgb));
    for (QPushButton *button : {m_copy, m_replace, m_cancel}) {
        if (button)
            button->setStyleSheet(buttonStyle);
    }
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
    QColor border = m_palette.ink;
    border.setAlpha(48);
    painter.setPen(QPen(border, 1));
    QColor paper = m_palette.paper;
    paper.setAlpha(250);
    painter.setBrush(paper);
    const QRect card = rect().adjusted(0, 0, -1, -1);
    painter.drawRoundedRect(card, 14, 14);

    QColor grip = m_palette.ink;
    grip.setAlpha(85);
    painter.setPen(QPen(grip, 1));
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
