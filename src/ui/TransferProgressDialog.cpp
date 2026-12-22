#include "TransferProgressDialog.h"

#include "ElidedLabel.h"
#include "IconFactory.h"

#include <QCloseEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

class TransferStatusIndicator : public QWidget
{
public:
    enum class State {
        Pending,
        Processing,
        Success,
        Failed,
    };

    explicit TransferStatusIndicator(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(18, 18);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        m_timer.setInterval(16);
        connect(&m_timer, &QTimer::timeout, this, [this] {
            m_angle = (m_angle + 12) % 360;
            update();
        });
    }

    void setState(State state)
    {
        if (m_state == state)
            return;
        m_state = state;
        if (m_state == State::Processing)
            m_timer.start();
        else
            m_timer.stop();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF circle = QRectF(2.5, 2.5, 13.0, 13.0);
        if (m_state == State::Pending) {
            painter.setPen(QPen(QColor(126, 126, 126), 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(circle);
            return;
        }
        if (m_state == State::Processing) {
            QPen pen(QColor(196, 196, 196), 1.8);
            pen.setCapStyle(Qt::RoundCap);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            const int start = (90 - m_angle) * 16;
            painter.drawArc(circle, start, -270 * 16);
            return;
        }
        if (m_state == State::Success) {
            painter.setPen(QPen(QColor(205, 205, 205), 1.6));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(circle);
            QPen checkPen(QColor(205, 205, 205), 1.7);
            checkPen.setCapStyle(Qt::RoundCap);
            checkPen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(checkPen);
            QPainterPath check;
            check.moveTo(5.7, 9.2);
            check.lineTo(8.1, 11.6);
            check.lineTo(12.4, 6.6);
            painter.drawPath(check);
            return;
        }
        painter.setPen(QPen(QColor(255, 104, 104), 1.6));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(circle);
        QPen crossPen(QColor(255, 104, 104), 1.7);
        crossPen.setCapStyle(Qt::RoundCap);
        painter.setPen(crossPen);
        painter.drawLine(QPointF(6.2, 6.2), QPointF(11.8, 11.8));
        painter.drawLine(QPointF(11.8, 6.2), QPointF(6.2, 11.8));
    }

private:
    State m_state = State::Pending;
    QTimer m_timer;
    int m_angle = 0;
};

namespace {

QLabel *fileIconLabel(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setFixedSize(24, 24);
    label->setAlignment(Qt::AlignCenter);
    QIcon icon(QStringLiteral(":/icons/ui/file-markdown.svg"));
    if (!icon.isNull())
        label->setPixmap(icon.pixmap(24, 24));
    else
        label->setPixmap(IconFactory::make(IconType::Markdown, QColor(210, 210, 210), 22)
                             .pixmap(22, 22));
    return label;
}

} // namespace

TransferProgressDialog::TransferProgressDialog(Kind kind, const QStringList &fileNames,
                                               QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , m_kind(kind)
{
    setObjectName(QStringLiteral("transferProgressDialog"));
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(kind == Kind::Import ? QStringLiteral("导入中") : QStringLiteral("导出中"));
    setFixedSize(404, 432);
    setWindowModality(Qt::ApplicationModal);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *header = new QWidget(this);
    header->setFixedHeight(68);
    header->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(28, 18, 14, 0);
    headerLayout->setSpacing(8);
    m_titleLabel = new QLabel(windowTitle(), header);
    m_titleLabel->setObjectName(QStringLiteral("transferTitle"));
    m_titleLabel->setStyleSheet(QStringLiteral(
        "color: #E4E4E4; font-size: 15px; font-weight: 500; background: transparent;"));
    headerLayout->addWidget(m_titleLabel);
    headerLayout->addStretch(1);
    m_closeButton = new QToolButton(header);
    m_closeButton->setObjectName(QStringLiteral("transferCloseButton"));
    m_closeButton->setFixedSize(28, 28);
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setToolTip(QStringLiteral("关闭"));
    m_closeButton->setIcon(IconFactory::make(IconType::Close, QColor(QStringLiteral("#A7A7A7")),
                                              18));
    m_closeButton->setIconSize(QSize(18, 18));
    m_closeButton->setStyleSheet(QStringLiteral(
        "QToolButton { border: none; background: transparent; border-radius: 6px; }"
        "QToolButton:hover { background: rgba(255,255,255,0.08); }"));
    connect(m_closeButton, &QToolButton::clicked, this, &TransferProgressDialog::closeRequested);
    headerLayout->addWidget(m_closeButton);
    outer->addWidget(header);

    auto *scrollArea = new QScrollArea(this);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        "QScrollBar:vertical { width: 6px; background: transparent; margin: 2px 2px 2px 0; }"
        "QScrollBar::handle:vertical { background: rgba(255,255,255,0.22); border-radius: 3px; min-height: 24px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"));
    scrollArea->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *rowsContainer = new QWidget(scrollArea);
    rowsContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *rowsLayout = new QVBoxLayout(rowsContainer);
    rowsLayout->setContentsMargins(20, 8, 20, 8);
    rowsLayout->setSpacing(2);

    for (int index = 0; index < fileNames.size(); ++index) {
        const QString &fileName = fileNames.at(index);
        auto *row = new QWidget(rowsContainer);
        row->setObjectName(QStringLiteral("transferRow_%1").arg(index));
        row->setFixedHeight(52);
        row->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(4, 0, 4, 0);
        rowLayout->setSpacing(10);
        rowLayout->addWidget(fileIconLabel(row));

        auto *nameLabel = new ElidedLabel(fileName, row);
        nameLabel->setObjectName(QStringLiteral("transferFileName_%1").arg(index));
        nameLabel->setStyleSheet(QStringLiteral(
            "color: #E6E6E6; font-size: 14px; background: transparent;"));
        nameLabel->setToolTip(fileName);
        rowLayout->addWidget(nameLabel, 1);

        auto *statusLabel = new QLabel(QStringLiteral("等待中"), row);
        statusLabel->setObjectName(QStringLiteral("transferStatus_%1").arg(index));
        statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        statusLabel->setStyleSheet(QStringLiteral(
            "color: #7E7E7E; font-size: 12px; background: transparent;"));
        rowLayout->addWidget(statusLabel);

        auto *indicator = new TransferStatusIndicator(row);
        indicator->setState(TransferStatusIndicator::State::Pending);
        rowLayout->addWidget(indicator);

        Row rowEntry;
        rowEntry.widget = row;
        rowEntry.nameLabel = nameLabel;
        rowEntry.statusLabel = statusLabel;
        rowEntry.indicator = indicator;
        rowEntry.status = Status::Pending;
        m_rows.append(rowEntry);
        rowsLayout->addWidget(row);
    }
    rowsLayout->addStretch(1);
    scrollArea->setWidget(rowsContainer);
    outer->addWidget(scrollArea, 1);

    auto *separator = new QFrame(this);
    separator->setFixedHeight(1);
    separator->setStyleSheet(QStringLiteral("background: rgba(255,255,255,0.12); border: none;"));
    outer->addWidget(separator);

    auto *footer = new QWidget(this);
    footer->setFixedHeight(64);
    footer->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(24, 0, 20, 0);
    footerLayout->setSpacing(8);
    m_footerIndicator = new TransferStatusIndicator(footer);
    m_footerIndicator->setState(TransferStatusIndicator::State::Processing);
    footerLayout->addWidget(m_footerIndicator);
    m_footerLabel = new QLabel(footer);
    m_footerLabel->setObjectName(QStringLiteral("transferFooterLabel"));
    m_footerLabel->setStyleSheet(QStringLiteral(
        "color: #B8B8B8; font-size: 13px; background: transparent;"));
    footerLayout->addWidget(m_footerLabel);
    footerLayout->addStretch(1);
    m_viewButton = new QPushButton(QStringLiteral("查看"), footer);
    m_viewButton->setObjectName(QStringLiteral("transferViewButton"));
    m_viewButton->setCursor(Qt::PointingHandCursor);
    m_viewButton->setFixedSize(62, 30);
    m_viewButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; border-radius: 6px; background: #00C471; color: #082116; "
        "font-size: 13px; font-weight: 600; padding: 0; }"
        "QPushButton:hover { background: #14D181; }"
        "QPushButton:pressed { background: #00AD63; }"));
    connect(m_viewButton, &QPushButton::clicked, this, &TransferProgressDialog::viewRequested);
    footerLayout->addWidget(m_viewButton);
    m_viewButton->hide();
    outer->addWidget(footer);

    updateFooter();
}

QString TransferProgressDialog::operationName() const
{
    return m_kind == Kind::Import ? QStringLiteral("导入") : QStringLiteral("导出");
}

TransferProgressDialog::Status TransferProgressDialog::statusAt(int index) const
{
    if (index < 0 || index >= m_rows.size())
        return Status::Pending;
    return m_rows.at(index).status;
}

QString TransferProgressDialog::statusTextAt(int index) const
{
    if (index < 0 || index >= m_rows.size())
        return QString();
    return m_rows.at(index).statusLabel ? m_rows.at(index).statusLabel->text() : QString();
}

QString TransferProgressDialog::detailAt(int index) const
{
    if (index < 0 || index >= m_rows.size())
        return QString();
    return m_rows.at(index).detail;
}

QString TransferProgressDialog::titleText() const
{
    return m_titleLabel ? m_titleLabel->text() : QString();
}

QString TransferProgressDialog::footerText() const
{
    return m_footerLabel ? m_footerLabel->text() : QString();
}

bool TransferProgressDialog::isViewButtonVisible() const
{
    return m_viewButton && m_viewButton->isVisible();
}

int TransferProgressDialog::successCount() const
{
    return static_cast<int>(std::count_if(m_rows.cbegin(), m_rows.cend(),
                                          [](const Row &row) {
                                              return row.status == Status::Success;
                                          }));
}

int TransferProgressDialog::failureCount() const
{
    return static_cast<int>(std::count_if(m_rows.cbegin(), m_rows.cend(),
                                          [](const Row &row) {
                                              return row.status == Status::Failed;
                                          }));
}

void TransferProgressDialog::setStatus(int index, Status status, const QString &detail)
{
    if (index < 0 || index >= m_rows.size())
        return;
    Row &row = m_rows[index];
    row.status = status;
    row.detail = detail;
    row.widget->setToolTip(detail);
    const QString operation = operationName();
    switch (status) {
    case Status::Pending:
        row.statusLabel->setText(QStringLiteral("等待中"));
        row.statusLabel->setStyleSheet(QStringLiteral(
            "color: #7E7E7E; font-size: 12px; background: transparent;"));
        row.statusLabel->show();
        row.indicator->setState(TransferStatusIndicator::State::Pending);
        break;
    case Status::Processing:
        row.statusLabel->setText(QStringLiteral("处理中"));
        row.statusLabel->setStyleSheet(QStringLiteral(
            "color: #B8B8B8; font-size: 12px; background: transparent;"));
        row.statusLabel->show();
        row.indicator->setState(TransferStatusIndicator::State::Processing);
        break;
    case Status::Success:
        row.statusLabel->clear();
        row.statusLabel->hide();
        row.indicator->setState(TransferStatusIndicator::State::Success);
        break;
    case Status::Failed:
        row.statusLabel->setText(operation + QStringLiteral("失败"));
        row.statusLabel->setStyleSheet(QStringLiteral(
            "color: #FF6868; font-size: 12px; background: transparent;"));
        row.statusLabel->show();
        row.indicator->setState(TransferStatusIndicator::State::Failed);
        break;
    }
    updateFooter();
}

void TransferProgressDialog::finish()
{
    m_finished = true;
    updateFooter();
}

void TransferProgressDialog::updateFooter()
{
    const int success = successCount();
    const int failed = failureCount();
    const int total = m_rows.size();
    if (m_finished) {
        if (total > 0 && success == 0 && failed == total) {
            m_footerLabel->setText(operationName() + QStringLiteral("失败"));
            m_footerLabel->setStyleSheet(QStringLiteral(
                "color: #FF8989; font-size: 13px; background: transparent;"));
            m_footerIndicator->setState(TransferStatusIndicator::State::Failed);
        } else if (failed > 0) {
            m_footerLabel->setText(QStringLiteral("%1完成（成功 %2，失败 %3）")
                                       .arg(operationName()).arg(success).arg(failed));
            m_footerLabel->setStyleSheet(QStringLiteral(
                "color: #B8B8B8; font-size: 13px; background: transparent;"));
            m_footerIndicator->setState(TransferStatusIndicator::State::Success);
        } else {
            m_footerLabel->setText(operationName() + QStringLiteral("完成"));
            m_footerLabel->setStyleSheet(QStringLiteral(
                "color: #B8B8B8; font-size: 13px; background: transparent;"));
            m_footerIndicator->setState(TransferStatusIndicator::State::Success);
        }
        m_viewButton->setVisible(success > 0);
    } else {
        m_footerLabel->setText(QStringLiteral("文件%1中 (%2/%3)")
                                   .arg(operationName()).arg(success + failed).arg(total));
        m_footerLabel->setStyleSheet(QStringLiteral(
            "color: #B8B8B8; font-size: 13px; background: transparent;"));
        m_footerIndicator->setState(TransferStatusIndicator::State::Processing);
        m_viewButton->hide();
    }
}

void TransferProgressDialog::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(QColor(255, 255, 255, 18), 1));
    painter.setBrush(QColor(30, 30, 30, 252));
    painter.drawRoundedRect(card, 10, 10);
}

void TransferProgressDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        emit closeRequested();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void TransferProgressDialog::closeEvent(QCloseEvent *event)
{
    emit closeRequested();
    event->accept();
}
