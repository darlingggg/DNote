#include "NoteTopBar.h"

#include "ColorDot.h"
#include "IconButton.h"
#include "IconFactory.h"
#include "Theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>

#include <algorithm>

NoteTopBar::NoteTopBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(Theme::TopBarHeight);
    setMouseTracking(true);
    setCursor(Qt::OpenHandCursor);
    setAttribute(Qt::WA_TranslucentBackground);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 3, 10, 3);
    layout->setSpacing(0);

    m_grip = new QLabel(this);
    m_grip->setFixedSize(24, 24);
    m_grip->setPixmap(IconFactory::make(IconType::Grip, Theme::textSecondary(), 20).pixmap(20, 20));
    m_grip->setAlignment(Qt::AlignCenter);
    m_grip->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_grip->setToolTip(QStringLiteral("拖动便签"));
    layout->addWidget(m_grip);
    layout->addSpacing(4);

#ifndef DNOTE_WEB_UI
    auto *colors = new QWidget(this);
    auto *colorLayout = new QHBoxLayout(colors);
    colorLayout->setContentsMargins(0, 0, 0, 0);
    colorLayout->setSpacing(0);
    for (int i = 0; i < 4; ++i) {
        auto *dot = new ColorDot(static_cast<NoteColor>(i), colors);
        m_dots.append(dot);
        colorLayout->addWidget(dot);
        connect(dot, &QAbstractButton::clicked, this, [this, dot] {
            setNoteColor(dot->noteColor());
            emit colorSelected(dot->noteColor());
        });
    }
    layout->addWidget(colors);
#endif
    m_title = new QLineEdit(this);
    m_title->setPlaceholderText(QStringLiteral("添加标题"));
    m_title->setAccessibleName(QStringLiteral("便签标题"));
    m_title->setMaxLength(120);
    m_title->setCursor(Qt::IBeamCursor);
    connect(m_title, &QLineEdit::textEdited, this, &NoteTopBar::titleEdited);
    layout->addWidget(m_title, 1);

#ifndef DNOTE_WEB_UI
    auto *appearanceButton = new IconButton(IconType::Palette, m_palette.ink, 16, this);
    appearanceButton->setToolTip(QStringLiteral("外观与编辑"));
    connect(appearanceButton, &QToolButton::clicked, this, &NoteTopBar::appearanceRequested);
    layout->addWidget(appearanceButton);

    auto *copyMarkdownButton = new IconButton(IconType::Markdown, m_palette.ink, 16, this);
    copyMarkdownButton->setToolTip(QStringLiteral("复制为 Markdown"));
    connect(copyMarkdownButton, &QToolButton::clicked, this, &NoteTopBar::copyMarkdownRequested);
    layout->addWidget(copyMarkdownButton);
#endif

    auto *newButton = new IconButton(IconType::Plus, m_palette.ink, 16, this);
    newButton->setToolTip(QStringLiteral("新建便签"));
    connect(newButton, &QToolButton::clicked, this, &NoteTopBar::newNoteRequested);
    layout->addWidget(newButton);

    m_pin = new IconButton(IconType::Pin, m_palette.ink, 16, this);
    m_pin->setCheckable(true);
    m_pin->setToolTip(QStringLiteral("置顶"));
    connect(m_pin, &QToolButton::toggled, this, &NoteTopBar::pinToggled);
    layout->addWidget(m_pin);

#ifndef DNOTE_WEB_UI
    m_bell = new IconButton(IconType::Bell, m_palette.ink, 16, this);
    m_bell->setCheckable(true);
    m_bell->setToolTip(QStringLiteral("设置提醒"));
    connect(m_bell, &QToolButton::clicked, this, &NoteTopBar::reminderRequested);
    layout->addWidget(m_bell);

    auto *hideButton = new IconButton(IconType::EyeOff, m_palette.ink, 16, this);
    hideButton->setToolTip(QStringLiteral("暂时隐藏"));
    connect(hideButton, &QToolButton::clicked, this, &NoteTopBar::hideRequested);
    layout->addWidget(hideButton);

    // DSticky has no divider between hide and store; a small gap is enough
    // to keep the two buttons from being mis-clicked.
    layout->addSpacing(6);
#endif

    auto *storeButton = new IconButton(IconType::CheckCircle, m_palette.ink, 16, this);
    storeButton->setToolTip(QStringLiteral("入库"));
    connect(storeButton, &QToolButton::clicked, this, &NoteTopBar::storeRequested);
    layout->addWidget(storeButton);

#ifdef DNOTE_WEB_UI
    auto *more = new IconButton(IconType::More, m_palette.ink, 17, this);
    more->setObjectName(QStringLiteral("noteActions"));
    more->setToolTip(QStringLiteral("更多便签操作"));
    connect(more, &QToolButton::clicked, this, &NoteTopBar::appearanceRequested);
    layout->addWidget(more);
    layout->setSpacing(2);
    for (auto *button : findChildren<IconButton *>()) {
        button->setFixedSize(29, 28);
        button->setFocusPolicy(Qt::NoFocus);
        button->setStyleSheet(QStringLiteral(
            "QToolButton { border: 1px solid transparent; background: transparent; border-radius: 7px; padding: 0; }"
            "QToolButton:hover, QToolButton:checked { background: rgba(255,255,255,0.36); border-color: rgba(0,0,0,0.08); }"
            "QToolButton:pressed { background: rgba(0,0,0,0.08); }"));
    }
#else
    auto *collapseButton = new IconButton(IconType::ChevronDown, m_palette.ink, 16, this);
    collapseButton->setToolTip(QStringLiteral("收纳到边缘条"));
    connect(collapseButton, &QToolButton::clicked, this, &NoteTopBar::collapseRequested);
    layout->addWidget(collapseButton);

    for (auto *button : findChildren<IconButton *>())
        button->setFixedSize(27, 27);
#endif
    setNoteColor(NoteColor::Yellow);
    setPinned(true);
}

void NoteTopBar::setTitle(const QString &title)
{
    m_title->setText(title);
    m_title->setCursorPosition(0);
}

void NoteTopBar::setNoteColor(NoteColor color, const QString &customColor)
{
    m_color = color;
    m_palette = Theme::notePalette(color, customColor);
    m_title->setStyleSheet(QStringLiteral(
        "QLineEdit { color: %1; font-size: 14px; font-weight: 600; border: 1px solid transparent; "
        "background: transparent; padding: 3px; border-radius: 5px; }"
        "QLineEdit:focus { background: rgba(255,255,255,0.25); border-color: rgba(0,0,0,0.1); }")
        .arg(m_palette.ink.name()));
    auto palette = m_title->palette();
    palette.setColor(QPalette::PlaceholderText, m_palette.muted);
    m_title->setPalette(palette);
    const bool custom = !customColor.isEmpty();
    for (ColorDot *dot : m_dots) {
        dot->setSelected(!custom && dot->noteColor() == color);
    }
    if (m_grip)
        m_grip->setPixmap(IconFactory::make(IconType::Grip, m_palette.muted, 16).pixmap(16, 16));
    for (IconButton *button : findChildren<IconButton *>())
        button->setIconColor(m_palette.ink);
    update();
}

void NoteTopBar::setPinned(bool pinned)
{
    QSignalBlocker blocker(m_pin);
    m_pin->setChecked(pinned);
    // Match the Windows client: pinned shows the Pin icon, unpinned PinOff.
    m_pin->setIconType(pinned ? IconType::Pin : IconType::PinOff);
    m_pin->setToolTip(pinned ? QStringLiteral("取消置顶") : QStringLiteral("置顶"));
}

void NoteTopBar::setReminderActive(bool active)
{
    QSignalBlocker blocker(m_bell);
    if (!m_bell)
        return;
    m_bell->setChecked(active);
    m_bell->setToolTip(active ? QStringLiteral("修改提醒") : QStringLiteral("设置提醒"));
}

void NoteTopBar::setNoteOpacity(qreal opacity)
{
    m_opacity = std::clamp(opacity, 0.35, 1.0);
    update();
}

void NoteTopBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
#ifdef DNOTE_WEB_UI
    // The card paints a single translucent surface underneath the header.
    painter.setPen(m_palette.separator);
    painter.drawLine(16, height() - 1, width() - 16, height() - 1);
#else
    QPainterPath path;
    const QRectF rect = this->rect();
    const qreal radius = Theme::CornerRadius;
    path.moveTo(0, radius);
    path.arcTo(QRectF(0, 0, radius * 2, radius * 2), 180, -90);
    path.lineTo(rect.width() - radius, 0);
    path.arcTo(QRectF(rect.width() - radius * 2, 0, radius * 2, radius * 2), 90, -90);
    path.lineTo(rect.width(), rect.height());
    path.lineTo(0, rect.height());
    path.closeSubpath();
    painter.fillPath(path, [this] {
        QColor color = m_palette.topBar;
        color.setAlphaF(m_opacity);
        return color;
    }());
    painter.setPen(m_palette.separator);
    painter.drawLine(QPointF(0, rect.height() - 1), QPointF(rect.width(), rect.height() - 1));
#endif
}

void NoteTopBar::endDrag()
{
    m_dragging = false;
    if (mouseGrabber() == this)
        releaseMouse();
    if (keyboardGrabber() == this)
        releaseKeyboard();
    setCursor(Qt::OpenHandCursor);
}

bool NoteTopBar::event(QEvent *event)
{
    if (m_dragging && (event->type() == QEvent::Hide || event->type() == QEvent::UngrabMouse
                       || event->type() == QEvent::WindowDeactivate)) {
        endDrag();
        emit dragCancelled();
    }
    return QWidget::event(event);
}

void NoteTopBar::keyPressEvent(QKeyEvent *event)
{
    if (m_dragging && event->key() == Qt::Key_Escape) {
        endDrag();
        emit dragCancelled();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void NoteTopBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        grabMouse();
        grabKeyboard();
        setCursor(Qt::ClosedHandCursor);
        emit dragStarted(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void NoteTopBar::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        emit dragMoved(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void NoteTopBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging && event->button() == Qt::LeftButton) {
        endDrag();
        emit dragFinished(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}
