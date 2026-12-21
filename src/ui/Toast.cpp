#include "Toast.h"

#include "Theme.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QTimer>

Toast::Toast(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedHeight(50);
    setFixedWidth(330);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(18, 8, 16, 8);
    layout->setSpacing(10);

    m_label = new QLabel(this);
    m_label->setStyleSheet(QStringLiteral("color: white; font-size: 12px;"));
    layout->addWidget(m_label, 1);

    m_undo = new QPushButton(this);
    m_undo->setCursor(Qt::PointingHandCursor);
    m_undo->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #6EA8FF; font-size: 12px; padding: 4px 6px; }"
        "QPushButton:hover { color: #9CC3FF; }"));
    connect(m_undo, &QPushButton::clicked, this, [this] {
        hide();
        emit undoClicked();
    });
    layout->addWidget(m_undo);

    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(4000);
    connect(m_timer, &QTimer::timeout, this, &QWidget::hide);
}

void Toast::showMessage(const QString &message, const QString &undoText,
                        const QRect &anchorRect)
{
    m_label->setText(message);
    m_undo->setText(undoText);
    m_undo->setVisible(!undoText.isEmpty());
    adjustSize();
    setFixedWidth(qMax(300, m_label->sizeHint().width() + m_undo->sizeHint().width() + 70));
    if (anchorRect.isValid()) {
        const int x = anchorRect.center().x() - width() / 2;
        const int y = anchorRect.bottom() - 20 - height() + 1;
        move(x, y);
    } else if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        move(available.center().x() - width() / 2, available.bottom() - height() - 46);
    }
    show();
    raise();
    m_timer->start();
}

void Toast::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(32, 32, 32, 236));
    painter.drawRoundedRect(rect(), 12, 12);
}
