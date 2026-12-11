#include "ArchiveWindow.h"

#include "IconButton.h"
#include "IconFactory.h"
#include "Theme.h"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace {

QLabel *makeColorDot(NoteColor color, const QString &customColor, QWidget *parent)
{
    QPixmap pixmap(12, 12);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Theme::notePalette(color, customColor).paper);
    painter.drawEllipse(QRectF(0, 0, 12, 12));
    painter.end();
    auto *label = new QLabel(parent);
    label->setPixmap(pixmap);
    label->setFixedSize(14, 14);
    return label;
}

class DragHeader : public QWidget
{
public:
    explicit DragHeader(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(46);
        setCursor(Qt::OpenHandCursor);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            if (window()->windowHandle() && window()->windowHandle()->startSystemMove()) {
                event->accept();
                return;
            }
            m_dragging = true;
            m_offset = event->globalPosition().toPoint() - window()->frameGeometry().topLeft();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_dragging) {
            window()->move(event->globalPosition().toPoint() - m_offset);
            event->accept();
            return;
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        m_dragging = false;
        QWidget::mouseReleaseEvent(event);
    }

private:
    bool m_dragging = false;
    QPoint m_offset;
};

} // namespace

ArchiveWindow::ArchiveWindow(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(QStringLiteral("已归档的便签"));
    resize(760, 620);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                              Theme::ShadowMargin, Theme::ShadowMargin);
    outer->setSpacing(0);

    auto *card = new QWidget(this);
    card->setAttribute(Qt::WA_TranslucentBackground);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(30, 18, 30, 24);
    cardLayout->setSpacing(0);

    auto *header = new DragHeader(card);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(8);

    auto makeLight = [header](const QColor &color) {
        auto *button = new QPushButton(header);
        button->setFixedSize(14, 14);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(QStringLiteral(
            "QPushButton { border: none; border-radius: 7px; background: %1; }"
            "QPushButton:hover { background: %2; }").arg(color.name(), color.lighter(112).name()));
        return button;
    };
    auto *closeLight = makeLight(QColor(QStringLiteral("#FF5F57")));
    headerLayout->addWidget(closeLight);
    headerLayout->addWidget(makeLight(QColor(QStringLiteral("#FEBC2E"))));
    headerLayout->addWidget(makeLight(QColor(QStringLiteral("#28C840"))));
    connect(closeLight, &QPushButton::clicked, this, &QWidget::hide);
    headerLayout->addSpacing(12);
    auto *headerTitle = new QLabel(QStringLiteral("已归档的便签"), header);
    headerTitle->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 13px; font-weight: 600;"));
    headerLayout->addWidget(headerTitle);
    headerLayout->addStretch(1);
    cardLayout->addWidget(header);

    auto *titleRow = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("已归档的便签"), card);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 24px; font-weight: 700;"));
    titleRow->addWidget(title);
    titleRow->addStretch(1);
    m_countLabel = new QLabel(QStringLiteral("0 张"), card);
    m_countLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: #6A6A6A; background: rgba(0,0,0,0.05); border-radius: 12px; padding: 4px 12px; font-size: 12px; }"));
    titleRow->addWidget(m_countLabel);
    cardLayout->addSpacing(14);
    cardLayout->addLayout(titleRow);

    auto *subtitle = new QLabel(QStringLiteral("恢复后，便签会重新显示在桌面。"), card);
    subtitle->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 12px;"));
    cardLayout->addSpacing(6);
    cardLayout->addWidget(subtitle);
    cardLayout->addSpacing(16);

    auto *scrollArea = new QScrollArea(card);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"
                                            "QScrollArea > QWidget > QWidget { background: transparent; }"));
    scrollArea->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *rowsContainer = new QWidget(scrollArea);
    rowsContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_rowsLayout = new QVBoxLayout(rowsContainer);
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(0);
    scrollArea->setWidget(rowsContainer);
    cardLayout->addWidget(scrollArea, 1);

    m_emptyLabel = new QLabel(QStringLiteral("暂无归档便签"), rowsContainer);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 13px; padding: 60px 0;"));
    m_rowsLayout->addWidget(m_emptyLabel);
    m_rowsLayout->addStretch(1);

    outer->addWidget(card);
}

void ArchiveWindow::setNotes(const QList<Note> &notes)
{
    clearRows();
    m_countLabel->setText(QStringLiteral("%1 张").arg(notes.size()));
    if (notes.isEmpty()) {
        m_emptyLabel = new QLabel(QStringLiteral("暂无归档便签"), m_rowsLayout->parentWidget());
        m_emptyLabel->setAlignment(Qt::AlignCenter);
        m_emptyLabel->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 13px; padding: 60px 0;"));
        m_rowsLayout->addWidget(m_emptyLabel);
        m_rowsLayout->addStretch(1);
        return;
    }
    for (const Note &note : notes) {
        m_rowsLayout->addWidget(createRow(note));
        auto *line = new QFrame(m_rowsLayout->parentWidget());
        line->setFrameShape(QFrame::HLine);
        line->setStyleSheet(QStringLiteral("QFrame { color: rgba(0,0,0,0.07); }"));
        m_rowsLayout->addWidget(line);
    }
    m_rowsLayout->addStretch(1);
}

void ArchiveWindow::clearRows()
{
    while (QLayoutItem *item = m_rowsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    m_emptyLabel = nullptr;
}

QWidget *ArchiveWindow::createRow(const Note &note)
{
    auto *row = new QWidget(m_rowsLayout->parentWidget());
    row->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(4, 12, 4, 12);
    layout->setSpacing(12);

    layout->addWidget(makeColorDot(note.color, note.customColor, row));

    auto *textLayout = new QVBoxLayout;
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(3);
    auto *title = new QLabel(note.displayTitle(), row);
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 14px; font-weight: 600;"));
    auto *time = new QLabel(note.updatedAt.isValid()
                                ? note.updatedAt.toString(QStringLiteral("yyyy/M/d HH:mm"))
                                : note.createdAt.toString(QStringLiteral("yyyy/M/d HH:mm")), row);
    time->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 11px;"));
    textLayout->addWidget(title);
    textLayout->addWidget(time);
    layout->addLayout(textLayout, 1);

    auto *restore = new QToolButton(row);
    restore->setText(QStringLiteral("恢复"));
    restore->setIcon(IconFactory::make(IconType::Restore, Theme::link(), 18));
    restore->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    restore->setCursor(Qt::PointingHandCursor);
    restore->setStyleSheet(QStringLiteral(
        "QToolButton { border: none; background: transparent; color: #2F6FEB; padding: 4px 8px; }"
        "QToolButton:hover { background: rgba(47,111,235,0.08); border-radius: 6px; }"));
    connect(restore, &QToolButton::clicked, this, [this, id = note.id] {
        emit restoreRequested(id);
    });
    layout->addWidget(restore);

    auto *remove = new IconButton(IconType::Trash, Theme::textSecondary(), 18, row);
    remove->setToolTip(QStringLiteral("永久删除"));
    connect(remove, &QToolButton::clicked, this, [this, id = note.id] {
        emit deleteRequested(id);
    });
    layout->addWidget(remove);

    return row;
}

void ArchiveWindow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF card = rect().adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                        -Theme::ShadowMargin, -Theme::ShadowMargin);
    for (int i = 8; i >= 1; --i) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 4));
        painter.drawRoundedRect(card.adjusted(-i, -i + 3, i, i + 3),
                                Theme::CornerRadius + i, Theme::CornerRadius + i);
    }
    painter.setBrush(QColor(250, 250, 249));
    painter.setPen(QPen(QColor(0, 0, 0, 28), 1));
    painter.drawRoundedRect(card, Theme::CornerRadius, Theme::CornerRadius);
}
