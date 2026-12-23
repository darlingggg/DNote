#include "NewNoteLocationDialog.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QPalette lightPalette()
{
    QPalette palette;
    const QColor window(QStringLiteral("#FAFAF9"));
    const QColor base(QStringLiteral("#FFFFFF"));
    const QColor text(QStringLiteral("#2B2B2B"));
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#F3F3F1")));
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#8A8A8A")));
    palette.setColor(QPalette::Button, base);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Highlight, QColor(47, 111, 235, 31));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#2F6FEB")));
    palette.setColor(QPalette::ToolTipBase, base);
    palette.setColor(QPalette::ToolTipText, text);
    return palette;
}

void styleMessageBox(QMessageBox &box)
{
    box.setPalette(lightPalette());
    box.setStyleSheet(QStringLiteral(
        "QMessageBox { background: #FAFAF9; }"
        "QMessageBox QLabel { color: #2B2B2B; }"
        "QPushButton { border: 1px solid rgba(0,0,0,0.16); border-radius: 6px; "
        "padding: 6px 16px; background: white; color: #2B2B2B; min-width: 64px; }"
        "QPushButton:hover { background: rgba(0,0,0,0.04); }"));
}

bool hasParentSegment(const QString &raw)
{
    QString text = raw;
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList segments = text.split(QLatin1Char('/'));
    for (const QString &segment : segments) {
        if (segment.trimmed() == QLatin1String(".."))
            return true;
    }
    return false;
}

} // namespace

NewNoteLocationDialog::NewNoteLocationDialog(const QList<Note> &notes, QWidget *parent)
    : QDialog(parent)
    , m_locations(existingLocations(notes))
{
    setObjectName(QStringLiteral("newNoteLocationDialog"));
    setWindowTitle(QStringLiteral("新建便签"));
    setModal(true);
    resize(460, 420);
    setPalette(lightPalette());
    setStyleSheet(QStringLiteral(
        "QDialog { background: #FAFAF9; color: #2B2B2B; }"
        "QLabel { color: #2B2B2B; }"
        "QLineEdit { border: 1px solid rgba(0,0,0,0.16); border-radius: 6px; "
        "padding: 6px 8px; font-size: 13px; background: #FFFFFF; color: #2B2B2B; "
        "selection-background-color: #BBD4FF; selection-color: #1F1F1F; }"
        "QLineEdit:focus { border-color: #2F6FEB; }"
        "QListWidget { border: 1px solid rgba(0,0,0,0.10); border-radius: 6px; "
        "background: #FFFFFF; color: #2B2B2B; font-size: 13px; }"
        "QListWidget::item { padding: 5px 6px; color: #2B2B2B; }"
        "QListWidget::item:selected { background: rgba(47,111,235,0.12); color: #2F6FEB; }"
        "QPushButton { border: 1px solid rgba(0,0,0,0.16); border-radius: 6px; "
        "padding: 6px 16px; background: white; color: #2B2B2B; }"
        "QPushButton:hover { background: rgba(0,0,0,0.04); }"
        "QPushButton#locationConfirmButton { background: #2F6FEB; border-color: #2F6FEB; "
        "color: white; }"
        "QPushButton#locationConfirmButton:hover { background: #245FD1; }"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 20, 22, 18);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("选择便签位置"), this);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 18px; font-weight: 600;"));
    layout->addWidget(title);

    auto *subtitle = new QLabel(
        QStringLiteral("输入或选择便签所属的 location，留空将放入未分类。"), this);
    subtitle->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 12px;"));
    layout->addWidget(subtitle);

    m_input = new QLineEdit(this);
    m_input->setObjectName(QStringLiteral("locationPathInput"));
    m_input->setPlaceholderText(QStringLiteral("例如 /英语 或 /C++/C++11新特性"));
    m_input->setPalette(lightPalette());
    m_input->installEventFilter(this);
    layout->addWidget(m_input);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("locationSuggestionsList"));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setPalette(lightPalette());
    m_list->viewport()->setPalette(lightPalette());
    layout->addWidget(m_list, 1);

    auto *hint = new QLabel(QStringLiteral("按 Tab 可补全已有路径，点击列表项可选择位置。"), this);
    hint->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 11px;"));
    layout->addWidget(hint);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 4, 0, 0);
    buttons->addStretch(1);
    m_cancel = new QPushButton(QStringLiteral("取消"), this);
    m_cancel->setObjectName(QStringLiteral("locationCancelButton"));
    m_cancel->setAutoDefault(false);
    buttons->addWidget(m_cancel);
    m_confirm = new QPushButton(QStringLiteral("确定"), this);
    m_confirm->setObjectName(QStringLiteral("locationConfirmButton"));
    m_confirm->setDefault(true);
    buttons->addWidget(m_confirm);
    layout->addLayout(buttons);

    connect(m_cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_confirm, &QPushButton::clicked, this, &NewNoteLocationDialog::confirmSelection);
    connect(m_input, &QLineEdit::textChanged, this, [this] { filterLocations(); });
    connect(m_list, &QListWidget::itemClicked, this, &NewNoteLocationDialog::chooseListItem);

    filterLocations();
    m_input->setFocus();
}

QStringList NewNoteLocationDialog::existingLocations(const QList<Note> &notes)
{
    QSet<QString> paths;
    for (const Note &note : notes) {
        const QString location = normalizeNoteLocation(note.location);
        if (location.isEmpty())
            continue;
        const QStringList parts = location.split(QLatin1Char('/'));
        QString current;
        for (const QString &part : parts) {
            current = current.isEmpty() ? part : current + QLatin1Char('/') + part;
            paths.insert(current);
        }
    }
    QStringList result = paths.values();
    std::sort(result.begin(), result.end(), [](const QString &left, const QString &right) {
        const int compared = QString::localeAwareCompare(left, right);
        return compared != 0 ? compared < 0 : left < right;
    });
    return result;
}

bool NewNoteLocationDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_input && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Tab && keyEvent->modifiers() == Qt::NoModifier) {
            completeInput();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

QString NewNoteLocationDialog::normalizedPrefix(const QString &raw)
{
    QString text = raw;
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    text = text.trimmed();
    while (text.startsWith(QLatin1Char('/')))
        text.remove(0, 1);
    return text;
}

QString NewNoteLocationDialog::longestCommonPrefix(const QStringList &values)
{
    if (values.isEmpty())
        return QString();
    QString prefix = values.first();
    for (int i = 1; i < values.size(); ++i) {
        const QString &value = values.at(i);
        int length = 0;
        const int limit = std::min(prefix.size(), value.size());
        while (length < limit && prefix.at(length) == value.at(length))
            ++length;
        prefix.truncate(length);
        if (prefix.isEmpty())
            break;
    }
    return prefix;
}

void NewNoteLocationDialog::filterLocations()
{
    const QString prefix = normalizedPrefix(m_input->text());
    m_list->clear();
    if (prefix.isEmpty()) {
        auto *unclassified = new QListWidgetItem(QStringLiteral("未分类"), m_list);
        unclassified->setData(Qt::UserRole, QString());
    }
    for (const QString &location : m_locations) {
        if (!prefix.isEmpty() && !location.startsWith(prefix))
            continue;
        auto *item = new QListWidgetItem(QStringLiteral("/") + location, m_list);
        item->setData(Qt::UserRole, location);
    }
}

void NewNoteLocationDialog::completeInput()
{
    const QString prefix = normalizedPrefix(m_input->text());
    if (prefix.isEmpty())
        return;
    QStringList matches;
    for (const QString &location : m_locations) {
        if (location.startsWith(prefix))
            matches.append(location);
    }
    if (matches.isEmpty())
        return;
    const QString completion = matches.size() == 1
        ? matches.first()
        : longestCommonPrefix(matches);
    if (completion.isEmpty())
        return;
    const QString text = QStringLiteral("/") + completion;
    if (m_input->text() == text)
        return;
    m_input->setText(text);
    m_input->setCursorPosition(text.size());
}

void NewNoteLocationDialog::chooseListItem(QListWidgetItem *item)
{
    if (!item)
        return;
    const QString location = item->data(Qt::UserRole).toString();
    {
        QSignalBlocker blocker(m_input);
        m_input->setText(location.isEmpty() ? QString()
                                            : QStringLiteral("/") + location);
    }
    m_input->setCursorPosition(m_input->text().size());
    m_input->setFocus();
}

void NewNoteLocationDialog::confirmSelection()
{
    const QString raw = m_input->text().trimmed();
    if (hasParentSegment(raw)) {
        QMessageBox warning(QMessageBox::Warning, QStringLiteral("路径无效"),
                            QStringLiteral("该路径无效，请重新输入。"), QMessageBox::Ok, this);
        styleMessageBox(warning);
        warning.exec();
        return;
    }
    const QString normalized = normalizeNoteLocation(raw);
    if (!normalized.isEmpty() && !m_locations.contains(normalized)) {
        QMessageBox question(QMessageBox::Question, QStringLiteral("创建位置"),
                             QStringLiteral("该路径不存在，是否创建？"),
                             QMessageBox::Yes | QMessageBox::No, this);
        styleMessageBox(question);
        question.setDefaultButton(QMessageBox::No);
        if (question.exec() != QMessageBox::Yes)
            return;
    }
    m_selectedLocation = normalized;
    accept();
}
