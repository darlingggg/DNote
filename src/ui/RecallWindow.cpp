#include "RecallWindow.h"

#include "Theme.h"

#include <QCloseEvent>
#include <QCursor>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QWindow>

namespace {

const QString kDefaultHint = QStringLiteral(
    "输入问题，按 Enter 回忆；问题与命中的便签片段会发送到 OpenCode 所选模型。");

class RecallHeader : public QWidget
{
public:
    explicit RecallHeader(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(42);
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

RecallWindow::RecallWindow(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(QStringLiteral("回忆便签"));
    resize(580, 520);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                              Theme::ShadowMargin, Theme::ShadowMargin);

    auto *card = new QWidget(this);
    card->setAttribute(Qt::WA_TranslucentBackground);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(24, 16, 24, 20);
    cardLayout->setSpacing(10);

    auto *header = new RecallHeader(card);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    auto *title = new QLabel(QStringLiteral("回忆便签"), header);
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 14px; font-weight: 600;"));
    headerLayout->addWidget(title);
    headerLayout->addStretch(1);
    auto *close = new QPushButton(QStringLiteral("关闭"), header);
    close->setCursor(Qt::PointingHandCursor);
    close->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #6A6A6A; padding: 4px 8px; }"
        "QPushButton:hover { color: #2B2B2B; }"));
    connect(close, &QPushButton::clicked, this, &QWidget::close);
    headerLayout->addWidget(close);
    cardLayout->addWidget(header);

    auto *inputRow = new QHBoxLayout;
    inputRow->setSpacing(8);
    m_questionEdit = new QLineEdit(card);
    m_questionEdit->setObjectName(QStringLiteral("recallQuestionEdit"));
    m_questionEdit->setPlaceholderText(
        QStringLiteral("例如：还记得 12 月 21 号那篇讲 SQLite 的文章吗？"));
    m_questionEdit->setMaxLength(1000);
    m_questionEdit->setMinimumHeight(36);
    m_questionEdit->setStyleSheet(QStringLiteral(
        "QLineEdit { border: 1px solid rgba(0,0,0,0.10); background: #FFFFFF; "
        "border-radius: 8px; padding: 6px 12px; color: #2B2B2B; font-size: 14px; }"
        "QLineEdit:disabled { color: #9A9A9A; }"));
    inputRow->addWidget(m_questionEdit, 1);
    m_askButton = new QPushButton(QStringLiteral("询问"), card);
    m_askButton->setObjectName(QStringLiteral("recallAskButton"));
    m_askButton->setCursor(Qt::PointingHandCursor);
    m_askButton->setMinimumHeight(36);
    m_askButton->setFixedWidth(78);
    m_askButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: #3F7D5A; color: #FFFFFF; border-radius: 8px; "
        "padding: 6px 14px; font-size: 13px; }"
        "QPushButton:hover { background: #356C4D; }"
        "QPushButton:disabled { background: #B9C9BF; }"));
    inputRow->addWidget(m_askButton);
    cardLayout->addLayout(inputRow);

    m_statusLabel = new QLabel(kDefaultHint, card);
    m_statusLabel->setObjectName(QStringLiteral("recallStatusLabel"));
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    cardLayout->addWidget(m_statusLabel);

    m_answerView = new QTextBrowser(card);
    m_answerView->setObjectName(QStringLiteral("recallAnswerView"));
    m_answerView->setOpenLinks(false);
    m_answerView->setOpenExternalLinks(false);
    m_answerView->setFrameShape(QFrame::NoFrame);
    m_answerView->setStyleSheet(QStringLiteral(
        "QTextBrowser { background: transparent; color: #2B2B2B; font-size: 14px; }"));
    m_answerView->hide();
    cardLayout->addWidget(m_answerView, 1);

    m_sourcesTitle = new QLabel(QStringLiteral("来源便签"), card);
    m_sourcesTitle->setObjectName(QStringLiteral("recallSourcesTitle"));
    m_sourcesTitle->setStyleSheet(
        QStringLiteral("color: #2B2B2B; font-size: 12px; font-weight: 600;"));
    m_sourcesTitle->hide();
    cardLayout->addWidget(m_sourcesTitle);

    m_sourcesScroll = new QScrollArea(card);
    m_sourcesScroll->setObjectName(QStringLiteral("recallSourcesScroll"));
    m_sourcesScroll->setWidgetResizable(true);
    m_sourcesScroll->setFrameShape(QFrame::NoFrame);
    m_sourcesScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sourcesScroll->setMaximumHeight(210);
    m_sourcesScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));
    m_sourcesContainer = new QWidget(m_sourcesScroll);
    m_sourcesContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_sourcesLayout = new QVBoxLayout(m_sourcesContainer);
    m_sourcesLayout->setContentsMargins(0, 0, 0, 0);
    m_sourcesLayout->setSpacing(8);
    m_sourcesLayout->addStretch(1);
    m_sourcesScroll->setWidget(m_sourcesContainer);
    m_sourcesScroll->hide();
    cardLayout->addWidget(m_sourcesScroll);

    outer->addWidget(card);

    connect(m_questionEdit, &QLineEdit::returnPressed, this, &RecallWindow::submit);
    connect(m_askButton, &QPushButton::clicked, this, &RecallWindow::submit);
}

void RecallWindow::showWithFocus()
{
    if (!isVisible()) {
        if (QScreen *screen = QGuiApplication::screenAt(QCursor::pos()))
            move(screen->availableGeometry().center() - rect().center());
    }
    show();
    raise();
    activateWindow();
    m_questionEdit->setFocus();
    m_questionEdit->selectAll();
}

void RecallWindow::submit()
{
    if (m_loading)
        return;
    const QString question = m_questionEdit->text().trimmed();
    if (question.isEmpty()) {
        setStatus(QStringLiteral("请输入要回忆的问题。"));
        m_questionEdit->setFocus();
        return;
    }
    setLoading(true);
    setStatus(QStringLiteral("正在回忆…"));
    emit questionSubmitted(question);
}

void RecallWindow::setLoading(bool loading)
{
    m_loading = loading;
    m_askButton->setEnabled(!loading);
    m_askButton->setText(loading ? QStringLiteral("回忆中…") : QStringLiteral("询问"));
    m_questionEdit->setEnabled(!loading);
}

void RecallWindow::setStatus(const QString &message)
{
    m_statusLabel->setText(message);
}

void RecallWindow::clearSources()
{
    while (m_sourcesLayout->count() > 1) {
        QLayoutItem *item = m_sourcesLayout->takeAt(0);
        if (item) {
            if (item->widget())
                item->widget()->deleteLater();
            delete item;
        }
    }
    m_sourcesScroll->hide();
    m_sourcesTitle->hide();
}

void RecallWindow::showLoading()
{
    clearSources();
    m_answerView->clear();
    m_answerView->hide();
    setLoading(true);
    setStatus(QStringLiteral("正在回忆…"));
}

void RecallWindow::showAnswer(const QString &markdown, const QList<RecallSource> &sources)
{
    setLoading(false);
    clearSources();
    m_answerView->setMarkdown(markdown);
    m_answerView->show();
    setStatus(kDefaultHint);
    if (!sources.isEmpty()) {
        m_sourcesTitle->show();
        for (int index = 0; index < sources.size(); ++index)
            addSourceCard(sources.at(index), index);
        m_sourcesScroll->show();
    }
}

void RecallWindow::addSourceCard(const RecallSource &source, int index)
{
    auto *frame = new QFrame(m_sourcesContainer);
    frame->setObjectName(QStringLiteral("recallSourceCard"));
    frame->setStyleSheet(QStringLiteral(
        "QFrame#recallSourceCard { background: #F6F6F3; border: 1px solid rgba(0,0,0,0.06); "
        "border-radius: 8px; }"));
    auto *layout = new QHBoxLayout(frame);
    layout->setContentsMargins(12, 10, 10, 10);
    layout->setSpacing(10);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(3);
    const int number = source.index > 0 ? source.index : index + 1;
    auto *title = new QLabel(QStringLiteral("[%1] %2").arg(number).arg(source.title), frame);
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 13px; font-weight: 600;"));
    title->setWordWrap(true);
    texts->addWidget(title);
    QString meta;
    if (!source.location.isEmpty() && !source.date.isEmpty())
        meta = QStringLiteral("%1 · %2").arg(source.location, source.date);
    else if (!source.location.isEmpty())
        meta = source.location;
    else
        meta = source.date;
    if (!meta.isEmpty()) {
        auto *date = new QLabel(meta, frame);
        date->setTextFormat(Qt::PlainText);
        date->setWordWrap(true);
        date->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
        texts->addWidget(date);
    }
    if (!source.snippet.isEmpty()) {
        auto *snippet = new QLabel(source.snippet, frame);
        snippet->setTextFormat(Qt::PlainText);
        snippet->setWordWrap(true);
        snippet->setStyleSheet(QStringLiteral("color: #555555; font-size: 12px;"));
        texts->addWidget(snippet);
    }
    layout->addLayout(texts, 1);
    auto *open = new QPushButton(QStringLiteral("打开便签"), frame);
    open->setObjectName(QStringLiteral("recallOpenNoteButton"));
    open->setProperty("noteId", source.noteId);
    open->setCursor(Qt::PointingHandCursor);
    open->setStyleSheet(QStringLiteral(
        "QPushButton { border: 1px solid rgba(0,0,0,0.10); background: #FDFDFC; border-radius: 7px; "
        "padding: 5px 10px; color: #2B2B2B; }"
        "QPushButton:hover { background: rgba(0,0,0,0.04); }"));
    connect(open, &QPushButton::clicked, this,
            [this, noteId = source.noteId] { emit openNoteRequested(noteId); });
    layout->addWidget(open, 0, Qt::AlignTop);
    m_sourcesLayout->insertWidget(m_sourcesLayout->count() - 1, frame);
}

void RecallWindow::showError(const QString &message)
{
    setLoading(false);
    clearSources();
    m_answerView->clear();
    m_answerView->hide();
    setStatus(QStringLiteral("回忆失败：%1").arg(message));
}

QString RecallWindow::questionText() const
{
    return m_questionEdit->text();
}

void RecallWindow::setQuestionText(const QString &text)
{
    m_questionEdit->setText(text);
}

void RecallWindow::paintEvent(QPaintEvent *)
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
    painter.setBrush(QColor(QStringLiteral("#FDFDFC")));
    painter.setPen(QPen(QColor(0, 0, 0, 60), 1.0));
    painter.drawRoundedRect(card, Theme::CornerRadius, Theme::CornerRadius);
}

void RecallWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        if (m_loading) {
            setLoading(false);
            emit cancelRequested();
            setStatus(QStringLiteral("已取消。"));
        } else {
            hide();
        }
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void RecallWindow::closeEvent(QCloseEvent *event)
{
    if (m_loading) {
        setLoading(false);
        emit cancelRequested();
        setStatus(QStringLiteral("已取消。"));
    }
    event->accept();
    hide();
}
