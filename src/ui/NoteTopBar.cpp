#include "NoteTopBar.h"

#include "ColorDot.h"
#include "IconButton.h"
#include "IconFactory.h"
#include "Theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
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
    layout->setContentsMargins(8, 9, 6, 9);
    layout->setSpacing(0);

    m_grip = new QLabel(this);
    m_grip->setFixedSize(30, 30);
    m_grip->setPixmap(IconFactory::make(IconType::Grip, Theme::textSecondary(), 20).pixmap(20, 20));
    m_grip->setAlignment(Qt::AlignCenter);
    m_grip->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_grip->setToolTip(QStringLiteral("拖动便签"));
    layout->addWidget(m_grip);
    layout->addSpacing(4);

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
    layout->addStretch(1);

    auto *appearanceButton = new IconButton(IconType::Palette, m_palette.ink, 22, this);
    appearanceButton->setToolTip(QStringLiteral("外观与编辑"));
    connect(appearanceButton, &QToolButton::clicked, this, &NoteTopBar::appearanceRequested);
    layout->addWidget(appearanceButton);

    auto *copyMarkdownButton = new IconButton(IconType::Markdown, m_palette.ink, 22, this);
    copyMarkdownButton->setToolTip(QStringLiteral("复制为 Markdown"));
    connect(copyMarkdownButton, &QToolButton::clicked, this, &NoteTopBar::copyMarkdownRequested);
    layout->addWidget(copyMarkdownButton);

    auto *newButton = new IconButton(IconType::Plus, m_palette.ink, 22, this);
    newButton->setToolTip(QStringLiteral("新建便签"));
    connect(newButton, &QToolButton::clicked, this, &NoteTopBar::newNoteRequested);
    layout->addWidget(newButton);

    m_pin = new IconButton(IconType::Pin, m_palette.ink, 22, this);
    m_pin->setCheckable(true);
    m_pin->setToolTip(QStringLiteral("置顶"));
    connect(m_pin, &QToolButton::toggled, this, &NoteTopBar::pinToggled);
    layout->addWidget(m_pin);

    m_bell = new IconButton(IconType::Bell, m_palette.ink, 22, this);
    m_bell->setCheckable(true);
    m_bell->setToolTip(QStringLiteral("设置提醒"));
    connect(m_bell, &QToolButton::clicked, this, &NoteTopBar::reminderRequested);
    layout->addWidget(m_bell);

    auto *hideButton = new IconButton(IconType::EyeOff, m_palette.ink, 22, this);
    hideButton->setToolTip(QStringLiteral("暂时收起"));
    connect(hideButton, &QToolButton::clicked, this, &NoteTopBar::hideRequested);
    layout->addWidget(hideButton);

    // DSticky has no divider between hide and archive; a small gap is enough
    // to keep the two buttons from being mis-clicked.
    layout->addSpacing(6);

    auto *archiveButton = new IconButton(IconType::CheckCircle, m_palette.ink, 22, this);
    archiveButton->setToolTip(QStringLiteral("完成并归档"));
    connect(archiveButton, &QToolButton::clicked, this, &NoteTopBar::archiveRequested);
    layout->addWidget(archiveButton);

    auto *collapseButton = new IconButton(IconType::ChevronDown, m_palette.ink, 22, this);
    collapseButton->setToolTip(QStringLiteral("收起"));
    connect(collapseButton, &QToolButton::clicked, this, &NoteTopBar::collapseRequested);
    layout->addWidget(collapseButton);

    setNoteColor(NoteColor::Yellow);
    setPinned(true);
}

void NoteTopBar::setNoteColor(NoteColor color, const QString &customColor)
{
    m_color = color;
    m_palette = Theme::notePalette(color, customColor);
    const bool custom = !customColor.isEmpty();
    for (ColorDot *dot : m_dots) {
        dot->setSelected(!custom && dot->noteColor() == color);
    }
    if (m_grip)
        m_grip->setPixmap(IconFactory::make(IconType::Grip, m_palette.secondary, 20).pixmap(20, 20));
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
}

void NoteTopBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        grabMouse();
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
        m_dragging = false;
        releaseMouse();
        setCursor(Qt::OpenHandCursor);
        emit dragFinished();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}
