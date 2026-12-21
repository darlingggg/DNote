#include "AiResultPopup.h"

#include "ai/AiPrompts.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QtMath>

AiResultPopup::AiResultPopup(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("aiResultPopup"));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setFixedWidth(360);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 11, 14, 11);
    layout->setSpacing(7);

    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("aiPopupTitle"));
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
    m_body->setFixedHeight(96);
    m_body->setStyleSheet(QStringLiteral(
        "QTextBrowser { background: transparent; border: none; color: #2B2B2B; font-size: 12px; }"));
    m_body->document()->setDocumentMargin(2);
    layout->addWidget(m_body);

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
    setButtons(false, QStringLiteral("取消"));
    adjustPopupSize();
    hide();
}

void AiResultPopup::setButtons(bool showApply, const QString &cancelText)
{
    m_copy->setVisible(showApply);
    m_replace->setVisible(showApply);
    m_cancel->setText(cancelText);
}

void AiResultPopup::adjustPopupSize()
{
    if (layout())
        layout()->activate();
    resize(360, qMax(120, sizeHint().height()));
}

void AiResultPopup::showLoading(AiAction action)
{
    m_loading = true;
    m_markdown.clear();
    m_title->setText(aiActionTitle(action));
    m_body->setPlainText(action == AiAction::Translate
                             ? QStringLiteral("正在翻译，请稍候…")
                             : QStringLiteral("正在总结，请稍候…"));
    setButtons(false, QStringLiteral("取消"));
    adjustPopupSize();
}

void AiResultPopup::showResult(AiAction action, const QString &markdown)
{
    m_loading = false;
    m_markdown = markdown;
    m_title->setText(aiActionTitle(action));
    m_body->document()->setMarkdown(markdown);
    setButtons(true, QStringLiteral("取消"));
    adjustPopupSize();
}

void AiResultPopup::showError(AiAction action, const QString &message)
{
    m_loading = false;
    m_markdown.clear();
    m_title->setText(aiActionTitle(action));
    m_body->setPlainText(message);
    setButtons(false, QStringLiteral("关闭"));
    adjustPopupSize();
}

void AiResultPopup::showHint(const QString &message)
{
    m_loading = false;
    m_markdown.clear();
    m_title->setText(QStringLiteral("AI 助手"));
    m_body->setPlainText(message);
    setButtons(false, QStringLiteral("关闭"));
    adjustPopupSize();
}

void AiResultPopup::placeNear(const QPoint &anchor, const QRect &bounds)
{
    adjustPopupSize();
    const int margin = 8;
    int x = anchor.x() - width() / 2;
    int y = anchor.y() + 10;
    if (y + height() > bounds.bottom() - margin)
        y = anchor.y() - height() - 10;
    const int minX = bounds.left() + margin;
    const int maxX = bounds.right() - width() - margin;
    const int minY = bounds.top() + margin;
    const int maxY = bounds.bottom() - height() - margin;
    x = maxX < minX ? minX : qBound(minX, x, maxX);
    y = maxY < minY ? minY : qBound(minY, y, maxY);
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
    painter.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 12, 12);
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
