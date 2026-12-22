#include "ExportSelectionDialog.h"

#include "ElidedLabel.h"
#include "IconFactory.h"
#include "Theme.h"

#include <QAbstractButton>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

class SelectionCheck : public QAbstractButton
{
public:
    explicit SelectionCheck(QWidget *parent = nullptr)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setFixedSize(22, 22);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF box = QRectF(3, 3, 16, 16);
        if (isChecked()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(QStringLiteral("#00C471")));
            painter.drawRoundedRect(box, 4, 4);
            QPen checkPen(QColor(QStringLiteral("#082116")), 2.0);
            checkPen.setCapStyle(Qt::RoundCap);
            checkPen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(checkPen);
            QPainterPath check;
            check.moveTo(6.7, 11.2);
            check.lineTo(9.6, 14.0);
            check.lineTo(15.2, 8.0);
            painter.drawPath(check);
        } else {
            painter.setPen(QPen(QColor(120, 120, 120), 1.5));
            painter.setBrush(QColor(42, 42, 42));
            painter.drawRoundedRect(box, 4, 4);
        }
    }
};

QLabel *colorDot(NoteColor color, const QString &customColor, QWidget *parent)
{
    QPixmap pixmap(14, 14);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Theme::notePalette(color, customColor).paper);
    painter.drawEllipse(QRectF(1, 1, 12, 12));
    painter.end();
    auto *label = new QLabel(parent);
    label->setPixmap(pixmap);
    label->setFixedSize(16, 16);
    return label;
}

QToolButton *closeButton(QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setFixedSize(28, 28);
    button->setCursor(Qt::PointingHandCursor);
    button->setToolTip(QStringLiteral("关闭"));
    button->setIcon(IconFactory::make(IconType::Close, QColor(QStringLiteral("#A7A7A7")), 18));
    button->setIconSize(QSize(18, 18));
    button->setStyleSheet(QStringLiteral(
        "QToolButton { border: none; background: transparent; border-radius: 6px; }"
        "QToolButton:hover { background: rgba(255,255,255,0.08); }"));
    return button;
}

} // namespace

ExportSelectionDialog::ExportSelectionDialog(const QList<Note> &notes, QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , m_notes(notes)
{
    setObjectName(QStringLiteral("exportSelectionDialog"));
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(QStringLiteral("选择要导出的便签"));
    setModal(true);
    setFixedSize(430, 520);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *header = new QWidget(this);
    header->setFixedHeight(68);
    header->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(26, 18, 14, 0);
    headerLayout->setSpacing(8);
    auto *title = new QLabel(QStringLiteral("选择要导出的便签"), header);
    title->setObjectName(QStringLiteral("exportSelectionTitle"));
    title->setStyleSheet(QStringLiteral(
        "color: #E4E4E4; font-size: 15px; font-weight: 500; background: transparent;"));
    headerLayout->addWidget(title);
    headerLayout->addStretch(1);
    auto *close = closeButton(header);
    connect(close, &QToolButton::clicked, this, &QDialog::reject);
    headerLayout->addWidget(close);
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
    rowsLayout->setContentsMargins(20, 10, 20, 10);
    rowsLayout->setSpacing(2);

    for (int index = 0; index < notes.size(); ++index) {
        const Note &note = notes.at(index);
        auto *rowWidget = new QWidget(rowsContainer);
        rowWidget->setObjectName(QStringLiteral("exportSelectionRow_%1").arg(index));
        rowWidget->setFixedHeight(56);
        rowWidget->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(2, 0, 6, 0);
        rowLayout->setSpacing(10);

        auto *check = new SelectionCheck(rowWidget);
        check->setObjectName(QStringLiteral("exportSelectionCheck_%1").arg(index));
        rowLayout->addWidget(check);
        rowLayout->addWidget(colorDot(note.color, note.customColor, rowWidget));

        auto *textLayout = new QVBoxLayout;
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(2);
        auto *rowTitle = new ElidedLabel(note.displayTitle(), rowWidget);
        rowTitle->setStyleSheet(QStringLiteral(
            "color: #E6E6E6; font-size: 14px; background: transparent;"));
        rowTitle->setToolTip(note.displayTitle());
        auto *rowTime = new QLabel(note.updatedAt.isValid()
                                      ? note.updatedAt.toString(QStringLiteral("yyyy/M/d HH:mm"))
                                      : note.createdAt.toString(QStringLiteral("yyyy/M/d HH:mm")),
                                   rowWidget);
        rowTime->setStyleSheet(QStringLiteral(
            "color: #8A8A8A; font-size: 11px; background: transparent;"));
        textLayout->addWidget(rowTitle);
        textLayout->addWidget(rowTime);
        rowLayout->addLayout(textLayout, 1);

        if (note.archived) {
            auto *archived = new QLabel(QStringLiteral("已归档"), rowWidget);
            archived->setStyleSheet(QStringLiteral(
                "color: #A8A8A8; background: rgba(255,255,255,0.08); border-radius: 9px; "
                "padding: 3px 8px; font-size: 11px;"));
            rowLayout->addWidget(archived);
        }

        Row row;
        row.check = check;
        m_rows.append(row);
        connect(check, &QAbstractButton::toggled, this, [this] { updateActionState(); });
        rowsLayout->addWidget(rowWidget);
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
    footerLayout->setContentsMargins(22, 0, 18, 0);
    footerLayout->setSpacing(8);
    m_selectAllButton = new QToolButton(footer);
    m_selectAllButton->setObjectName(QStringLiteral("exportSelectAllButton"));
    m_selectAllButton->setCursor(Qt::PointingHandCursor);
    m_selectAllButton->setStyleSheet(QStringLiteral(
        "QToolButton { border: none; background: transparent; color: #B8B8B8; font-size: 13px; "
        "padding: 5px 6px; border-radius: 6px; }"
        "QToolButton:hover { color: #E6E6E6; background: rgba(255,255,255,0.08); }"));
    connect(m_selectAllButton, &QToolButton::clicked, this, [this] {
        const int selected = selectedCount();
        selectAllNotes(selected < m_rows.size());
    });
    footerLayout->addWidget(m_selectAllButton);
    footerLayout->addStretch(1);

    auto *cancel = new QPushButton(QStringLiteral("取消"), footer);
    cancel->setObjectName(QStringLiteral("exportCancelButton"));
    cancel->setCursor(Qt::PointingHandCursor);
    cancel->setFixedSize(62, 30);
    cancel->setStyleSheet(QStringLiteral(
        "QPushButton { border: 1px solid rgba(255,255,255,0.16); border-radius: 6px; "
        "background: transparent; color: #C8C8C8; font-size: 13px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.08); }"));
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    footerLayout->addWidget(cancel);

    m_exportButton = new QPushButton(QStringLiteral("导出 (0)"), footer);
    m_exportButton->setObjectName(QStringLiteral("exportConfirmButton"));
    m_exportButton->setCursor(Qt::PointingHandCursor);
    m_exportButton->setFixedSize(86, 30);
    m_exportButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; border-radius: 6px; background: #00C471; color: #082116; "
        "font-size: 13px; font-weight: 600; }"
        "QPushButton:hover { background: #14D181; }"
        "QPushButton:pressed { background: #00AD63; }"
        "QPushButton:disabled { background: #3A4A42; color: #7B9387; }"));
    connect(m_exportButton, &QPushButton::clicked, this, [this] {
        if (selectedNoteIds().isEmpty())
            return;
        emit exportRequested(selectedNoteIds());
        accept();
    });
    footerLayout->addWidget(m_exportButton);
    outer->addWidget(footer);

    updateActionState();
}

QStringList ExportSelectionDialog::selectedNoteIds() const
{
    QStringList ids;
    for (int index = 0; index < m_rows.size() && index < m_notes.size(); ++index) {
        if (m_rows.at(index).check->isChecked())
            ids.append(m_notes.at(index).id);
    }
    return ids;
}

int ExportSelectionDialog::selectedCount() const
{
    return selectedNoteIds().size();
}

void ExportSelectionDialog::setNoteSelected(int index, bool selected)
{
    if (index < 0 || index >= m_rows.size())
        return;
    m_rows.at(index).check->setChecked(selected);
}

void ExportSelectionDialog::selectAllNotes(bool selected)
{
    for (const Row &row : m_rows) {
        if (row.check->isChecked() != selected)
            row.check->setChecked(selected);
    }
    updateActionState();
}

void ExportSelectionDialog::updateActionState()
{
    const int selected = selectedCount();
    if (m_exportButton) {
        m_exportButton->setText(QStringLiteral("导出 (%1)").arg(selected));
        m_exportButton->setEnabled(selected > 0);
    }
    if (m_selectAllButton) {
        const bool all = !m_rows.isEmpty() && selected == m_rows.size();
        m_selectAllButton->setText(all ? QStringLiteral("取消全选") : QStringLiteral("全选"));
        m_selectAllButton->setEnabled(!m_rows.isEmpty());
    }
}

void ExportSelectionDialog::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(QColor(255, 255, 255, 18), 1));
    painter.setBrush(QColor(30, 30, 30, 252));
    painter.drawRoundedRect(card, 10, 10);
}
