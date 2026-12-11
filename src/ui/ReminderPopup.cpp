#include "ReminderPopup.h"

#include "IconButton.h"
#include "Theme.h"

#include <QDateTimeEdit>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

ReminderPopup::ReminderPopup(QWidget *parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(360, 204);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(10);

    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(6);
    const QStringList presets = {QStringLiteral("15 分钟后"), QStringLiteral("1 小时后"), QStringLiteral("明天 9 点")};
    for (int i = 0; i < presets.size(); ++i) {
        auto *button = new QPushButton(presets.at(i), this);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(QStringLiteral(
            "QPushButton { border: none; background: rgba(0,0,0,0.05); border-radius: 8px; padding: 7px 9px; color: #2B2B2B; }"
            "QPushButton:hover { background: rgba(0,0,0,0.09); }"));
        connect(button, &QPushButton::clicked, this, [this, i] {
            const QDateTime now = QDateTime::currentDateTime();
            if (i == 0)
                setPreset(now.addSecs(15 * 60));
            else if (i == 1)
                setPreset(now.addSecs(60 * 60));
            else
                setPreset(QDateTime(now.date().addDays(1), QTime(9, 0)));
        });
        topRow->addWidget(button, 1);
    }
    auto *close = new IconButton(IconType::Close, Theme::textSecondary(), 16, this);
    close->setToolTip(QStringLiteral("关闭"));
    connect(close, &QToolButton::clicked, this, [this] {
        hide();
        emit dismissed();
    });
    topRow->addWidget(close);
    layout->addLayout(topRow);

    auto *inputRow = new QHBoxLayout;
    inputRow->setSpacing(8);
    m_dateTimeEdit = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(15 * 60), this);
    m_dateTimeEdit->setDisplayFormat(QStringLiteral("yyyy/MM/dd HH:mm"));
    m_dateTimeEdit->setCalendarPopup(true);
    m_dateTimeEdit->setStyleSheet(QStringLiteral(
        "QDateTimeEdit { border: 1px solid rgba(0,0,0,0.12); border-radius: 8px; padding: 6px 10px; background: rgba(255,255,255,0.45); color: #2B2B2B; }"
        "QDateTimeEdit::drop-down { border: none; width: 18px; }"));
    inputRow->addWidget(m_dateTimeEdit, 1);
    auto *setButton = new QPushButton(QStringLiteral("设置"), this);
    setButton->setCursor(Qt::PointingHandCursor);
    setButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: rgba(0,0,0,0.08); border-radius: 8px; padding: 7px 16px; color: #2B2B2B; font-weight: 600; }"
        "QPushButton:hover { background: rgba(0,0,0,0.13); }"));
    connect(setButton, &QPushButton::clicked, this, [this] {
        QDateTime target = m_dateTimeEdit->dateTime();
        // A time in the past would fire immediately; keep at least one minute.
        if (target <= QDateTime::currentDateTime())
            target = QDateTime::currentDateTime().addSecs(60);
        emit reminderSet(target);
        hide();
    });
    inputRow->addWidget(setButton);
    layout->addLayout(inputRow);

    auto *bottomRow = new QHBoxLayout;
    auto *clearButton = new QPushButton(QStringLiteral("清除提醒"), this);
    clearButton->setCursor(Qt::PointingHandCursor);
    clearButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #8A8A8A; padding: 4px 0; text-align: left; }"
        "QPushButton:hover { color: #2B2B2B; }"));
    connect(clearButton, &QPushButton::clicked, this, [this] {
        emit reminderCleared();
        hide();
    });
    bottomRow->addWidget(clearButton);
    bottomRow->addStretch(1);
    layout->addLayout(bottomRow);
}

void ReminderPopup::setReminder(const QDateTime &dateTime)
{
    m_dateTimeEdit->setDateTime(dateTime.isValid() ? dateTime : QDateTime::currentDateTime().addSecs(15 * 60));
}

void ReminderPopup::setPreset(const QDateTime &dateTime)
{
    m_dateTimeEdit->setDateTime(dateTime);
    m_dateTimeEdit->setFocus();
}

void ReminderPopup::showFor(QWidget *anchor)
{
    if (!anchor)
        return;
    m_dateTimeEdit->setMinimumDateTime(QDateTime::currentDateTime());
    const QPoint topRight = anchor->mapToGlobal(QPoint(anchor->width() - 16, Theme::TopBarHeight + 4));
    move(topRight.x() - width(), topRight.y());
    show();
    raise();
    m_dateTimeEdit->setFocus();
}

void ReminderPopup::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF rect = this->rect().adjusted(1, 1, -1, -1);
    painter.setPen(QPen(QColor(0, 0, 0, 30), 1));
    painter.setBrush(QColor(255, 253, 247, 248));
    painter.drawRoundedRect(rect, 12, 12);
}
