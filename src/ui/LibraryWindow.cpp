#ifdef DNOTE_WEB_UI
#include "WebSurface.h"
#include <QJsonArray>
#endif
#include "LibraryWindow.h"

#include "IconButton.h"
#include "IconFactory.h"
#include "Theme.h"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QSet>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <functional>
#include <map>

namespace {

constexpr int kFilterRole = Qt::UserRole;
constexpr int kPathRole = Qt::UserRole + 1;
constexpr int kFilterAll = 0;
constexpr int kFilterFolder = 1;
constexpr int kFilterUnclassified = 2;

QPixmap colorDotPixmap(NoteColor color, const QString &customColor)
{
    QPixmap pixmap(12, 12);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Theme::notePalette(color, customColor).paper);
    painter.drawEllipse(QRectF(0, 0, 12, 12));
    painter.end();
    return pixmap;
}

QLabel *makeColorDot(NoteColor color, const QString &customColor, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("libraryNoteColorDot"));
    label->setPixmap(colorDotPixmap(color, customColor));
    label->setFixedSize(14, 14);
    return label;
}

QString noteMetaText(const Note &note)
{
    QString meta = note.location.isEmpty() ? QStringLiteral("未分类") : note.location;
    if (note.updatedAt.isValid())
        meta += QStringLiteral(" · ") + note.updatedAt.toString(QStringLiteral("yyyy/M/d HH:mm"));
    else if (note.createdAt.isValid())
        meta += QStringLiteral(" · ") + note.createdAt.toString(QStringLiteral("yyyy/M/d HH:mm"));
    return meta;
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

QPalette folderTreePalette()
{
    QPalette palette;
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#FAFAF9")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#2B2B2B")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#2B2B2B")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#2B2B2B")));
    palette.setColor(QPalette::Highlight, QColor(47, 111, 235, 31));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#2F6FEB")));
    return palette;
}

struct FolderNode
{
    QString name;
    QString path;
    std::map<QString, FolderNode> children;
    int directCount = 0;
    int totalCount = 0;
};

int computeFolderTotals(FolderNode &node)
{
    int total = node.directCount;
    for (auto &entry : node.children)
        total += computeFolderTotals(entry.second);
    node.totalCount = total;
    return total;
}

void addFolderItems(QTreeWidgetItem *parent, const FolderNode &node)
{
    for (const auto &entry : node.children) {
        const FolderNode &child = entry.second;
        auto *item = new QTreeWidgetItem(parent);
        item->setText(0, QStringLiteral("%1 (%2)").arg(child.name).arg(child.totalCount));
        item->setData(0, kFilterRole, kFilterFolder);
        item->setData(0, kPathRole, child.path);
        item->setIcon(0, IconFactory::make(IconType::Folder, QColor(QStringLiteral("#5B8F6A")), 16));
        addFolderItems(item, child);
    }
}

} // namespace

LibraryWindow::LibraryWindow(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
#if !defined(DNOTE_WEB_UI) || !defined(Q_OS_WIN)
    setAttribute(Qt::WA_TranslucentBackground);
#endif
    setWindowTitle(QStringLiteral("便签库"));
#ifdef DNOTE_WEB_UI
    resize(800, 624);
#else
    resize(880, 620);
#endif
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                              Theme::ShadowMargin, Theme::ShadowMargin);
    outer->setSpacing(0);

    auto *card = new QWidget(this);
    card->setAttribute(Qt::WA_TranslucentBackground);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(22, 10, 22, 22);
    cardLayout->setSpacing(0);

    auto *header = new DragHeader(card);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(8);

    auto *headerTitle = new QLabel(QStringLiteral("便签库"), header);
    headerTitle->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 18px; font-weight: 600;"));
    headerLayout->addWidget(headerTitle);
    headerLayout->addStretch(1);
    auto *closeButton = new QToolButton(header);
    closeButton->setIcon(IconFactory::make(IconType::Close, Theme::textSecondary(), 17));
    closeButton->setToolTip(QStringLiteral("关闭"));
    closeButton->setAutoRaise(true);
    closeButton->setFixedSize(28, 28);
    closeButton->setStyleSheet(QStringLiteral(
        "QToolButton { background: #E9EBF0; border: none; border-radius: 14px; }"
        "QToolButton:hover { background: #DCE0E9; }"));
    closeButton->setCursor(Qt::PointingHandCursor);
    connect(closeButton, &QToolButton::clicked, this, &QWidget::hide);
    headerLayout->addWidget(closeButton);
    cardLayout->addWidget(header);

    cardLayout->addSpacing(8);
#ifndef DNOTE_WEB_UI
    auto *titleRow = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("便签库"), card);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 24px; font-weight: 700;"));
    titleRow->addWidget(title);
    titleRow->addStretch(1);
    m_countLabel = new QLabel(QStringLiteral("0 张"), card);
    m_countLabel->setObjectName(QStringLiteral("libraryCountLabel"));
    m_countLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: #6A6A6A; background: rgba(0,0,0,0.05); border-radius: 12px; padding: 4px 12px; font-size: 12px; }"));
    titleRow->addWidget(m_countLabel);
    cardLayout->addSpacing(14);
    cardLayout->addLayout(titleRow);

    auto *subtitle = new QLabel(QStringLiteral("所有便签按文件夹整理，收起仅临时挂入胶囊方便取用。"), card);
    subtitle->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 12px;"));
    cardLayout->addSpacing(6);
    cardLayout->addWidget(subtitle);
    cardLayout->addSpacing(16);

    auto *contentRow = new QHBoxLayout;
    contentRow->setSpacing(16);

    m_folderTree = new QTreeWidget(card);
    m_folderTree->setObjectName(QStringLiteral("libraryFolderTree"));
    m_folderTree->setHeaderHidden(true);
    m_folderTree->setIndentation(16);
    m_folderTree->setRootIsDecorated(true);
    m_folderTree->setFixedWidth(230);
    m_folderTree->setFrameShape(QFrame::NoFrame);
    m_folderTree->setStyleSheet(QStringLiteral(
        "QTreeWidget { background: #F5F5F4; border: none; border-radius: 10px; "
        "padding: 8px; color: #2B2B2B; font-size: 13px; }"
        "QTreeWidget::item { height: 28px; padding: 0 4px; color: #2B2B2B; border-radius: 6px; }"
        "QTreeWidget::item:hover { background: rgba(47,111,235,0.06); color: #2B2B2B; "
        "border-radius: 6px; }"
        "QTreeWidget::item:selected { background: rgba(47,111,235,0.12); color: #2F6FEB; "
        "border-radius: 6px; }"
        "QTreeWidget::item:selected:hover { background: rgba(47,111,235,0.18); "
        "color: #2F6FEB; border-radius: 6px; }"
        "QTreeWidget::branch { background: transparent; }"));
    m_folderTree->setPalette(folderTreePalette());
    m_folderTree->viewport()->setPalette(folderTreePalette());
    connect(m_folderTree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *, QTreeWidgetItem *) { applyFolderFilter(); });
    contentRow->addWidget(m_folderTree);

    auto *scrollArea = new QScrollArea(card);
    scrollArea->setObjectName(QStringLiteral("libraryNoteScroll"));
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"
                                            "QScrollArea > QWidget > QWidget { background: transparent; }"));
    scrollArea->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *rowsContainer = new QWidget(scrollArea);
    rowsContainer->setObjectName(QStringLiteral("libraryRowsContainer"));
    rowsContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_rowsLayout = new QVBoxLayout(rowsContainer);
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(0);
    scrollArea->setWidget(rowsContainer);
    contentRow->addWidget(scrollArea, 1);

    cardLayout->addLayout(contentRow, 1);

    m_emptyLabel = new QLabel(QStringLiteral("暂无便签"), m_rowsLayout->parentWidget());
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 13px; padding: 60px 0;"));
    m_rowsLayout->addWidget(m_emptyLabel);
    m_rowsLayout->addStretch(1);

#else
    m_web = new WebSurface(card);
    m_web->handle = [this](const QString &command, const QJsonObject &args) {
        if (command == "ready")
            return m_page;
        const QString id = args.value("value").toString();
        if (std::any_of(m_notes.cbegin(), m_notes.cend(), [&id](const Note &n) { return n.id == id; })) {
            if (command == "view")
                emit viewRequested(id);
            else if (command == "delete")
                emit deleteRequested(id);
        }
        return QJsonObject();
    };
    cardLayout->addWidget(m_web->view, 1);
#endif
    outer->addWidget(card);
}

void LibraryWindow::setNotes(const QList<Note> &notes)
{
    m_notes = notes;
#ifdef DNOTE_WEB_UI
    setVisibleNotes(m_notes);
#else
    rebuildFolderTree();
#endif
}

void LibraryWindow::updateNote(const Note &note)
{
    bool found = false;
    bool locationChanged = false;
    for (Note &stored : m_notes) {
        if (stored.id != note.id)
            continue;
        locationChanged =
            normalizeNoteLocation(stored.location) != normalizeNoteLocation(note.location);
        stored = note;
        found = true;
        break;
    }
    if (!found)
        return;
#ifdef DNOTE_WEB_UI
    setVisibleNotes(m_notes);
#else
    if (locationChanged) {
        rebuildFolderTree();
        return;
    }
    QWidget *row = m_rowById.value(note.id);
    if (!row)
        return;
    if (auto *title = row->findChild<QLabel *>(QStringLiteral("libraryNoteTitle")))
        title->setText(note.displayTitle());
    if (auto *meta = row->findChild<QLabel *>(QStringLiteral("libraryNoteMeta")))
        meta->setText(noteMetaText(note));
    if (auto *dot = row->findChild<QLabel *>(QStringLiteral("libraryNoteColorDot")))
        dot->setPixmap(colorDotPixmap(note.color, note.customColor));
#endif
}

void LibraryWindow::rebuildFolderTree()
{
    int previousKind = kFilterAll;
    QString previousPath;
    if (QTreeWidgetItem *current = m_folderTree->currentItem()) {
        previousKind = current->data(0, kFilterRole).toInt();
        previousPath = current->data(0, kPathRole).toString();
    }
    const bool hadTreeItems = m_folderTree->topLevelItemCount() > 0;
    QSet<QString> expandedPaths;
    std::function<void(QTreeWidgetItem *)> collectExpanded = [&](QTreeWidgetItem *item) {
        const QString path = item->data(0, kPathRole).toString();
        if (!path.isEmpty() && item->isExpanded())
            expandedPaths.insert(path);
        for (int i = 0; i < item->childCount(); ++i)
            collectExpanded(item->child(i));
    };
    for (int i = 0; i < m_folderTree->topLevelItemCount(); ++i)
        collectExpanded(m_folderTree->topLevelItem(i));

    QSignalBlocker blocker(m_folderTree);
    m_folderTree->clear();

    FolderNode root;
    int unclassifiedCount = 0;
    for (const Note &note : m_notes) {
        const QString location = normalizeNoteLocation(note.location);
        if (location.isEmpty()) {
            ++unclassifiedCount;
            continue;
        }
        FolderNode *node = &root;
        QString path;
        const QStringList parts = location.split(QLatin1Char('/'));
        for (const QString &part : parts) {
            path = path.isEmpty() ? part : path + QLatin1Char('/') + part;
            FolderNode &child = node->children[part];
            if (child.name.isEmpty()) {
                child.name = part;
                child.path = path;
            }
            node = &child;
        }
        ++node->directCount;
    }
    computeFolderTotals(root);

    auto *allItem = new QTreeWidgetItem(m_folderTree);
    allItem->setText(0, QStringLiteral("全部便签 (%1)").arg(m_notes.size()));
    allItem->setData(0, kFilterRole, kFilterAll);
    allItem->setData(0, kPathRole, QString());
    for (const auto &entry : root.children) {
        const FolderNode &child = entry.second;
        auto *item = new QTreeWidgetItem(m_folderTree);
        item->setText(0, QStringLiteral("%1 (%2)").arg(child.name).arg(child.totalCount));
        item->setData(0, kFilterRole, kFilterFolder);
        item->setData(0, kPathRole, child.path);
        item->setIcon(0, IconFactory::make(IconType::Folder, QColor(QStringLiteral("#5B8F6A")), 16));
        addFolderItems(item, child);
    }
    if (unclassifiedCount > 0) {
        auto *unclassified = new QTreeWidgetItem(m_folderTree);
        unclassified->setText(0, QStringLiteral("未分类 (%1)").arg(unclassifiedCount));
        unclassified->setData(0, kFilterRole, kFilterUnclassified);
        unclassified->setData(0, kPathRole, QString());
    }

    QTreeWidgetItem *selected = nullptr;
    std::function<void(QTreeWidgetItem *)> findSelected = [&](QTreeWidgetItem *item) {
        if (selected)
            return;
        if (item->data(0, kFilterRole).toInt() == previousKind
            && item->data(0, kPathRole).toString() == previousPath)
            selected = item;
        for (int i = 0; i < item->childCount() && !selected; ++i)
            findSelected(item->child(i));
    };
    for (int i = 0; i < m_folderTree->topLevelItemCount() && !selected; ++i)
        findSelected(m_folderTree->topLevelItem(i));
    if (!selected)
        selected = m_folderTree->topLevelItem(0);
    m_folderTree->setCurrentItem(selected);
    for (QTreeWidgetItem *parent = selected->parent(); parent; parent = parent->parent())
        parent->setExpanded(true);
    std::function<void(QTreeWidgetItem *)> restoreExpanded = [&](QTreeWidgetItem *item) {
        const QString path = item->data(0, kPathRole).toString();
        if (!path.isEmpty()
            && (expandedPaths.contains(path)
                || (!hadTreeItems && item->parent() == nullptr)))
            item->setExpanded(true);
        for (int i = 0; i < item->childCount(); ++i)
            restoreExpanded(item->child(i));
    };
    for (int i = 0; i < m_folderTree->topLevelItemCount(); ++i)
        restoreExpanded(m_folderTree->topLevelItem(i));
    blocker.unblock();
    applyFolderFilter();
}

void LibraryWindow::applyFolderFilter()
{
    int kind = kFilterAll;
    QString path;
    if (QTreeWidgetItem *item = m_folderTree->currentItem()) {
        kind = item->data(0, kFilterRole).toInt();
        path = item->data(0, kPathRole).toString();
    }
    const QString prefix = path.isEmpty() ? QString() : path + QLatin1Char('/');
    QList<Note> visible;
    for (const Note &note : m_notes) {
        const QString location = normalizeNoteLocation(note.location);
        bool include = false;
        if (kind == kFilterAll) {
            include = true;
        } else if (kind == kFilterUnclassified) {
            include = location.isEmpty();
        } else if (kind == kFilterFolder) {
            include = location == path || (!prefix.isEmpty() && location.startsWith(prefix));
        }
        if (include)
            visible.append(note);
    }
    std::sort(visible.begin(), visible.end(), [](const Note &left, const Note &right) {
        const int compared = QString::localeAwareCompare(left.displayTitle(), right.displayTitle());
        if (compared != 0)
            return compared < 0;
        return left.id < right.id;
    });
    setVisibleNotes(visible);
}

void LibraryWindow::setVisibleNotes(const QList<Note> &notes)
{
#ifdef DNOTE_WEB_UI
    QJsonArray rows;
    for (const Note &note : notes) {
        const auto color = Theme::notePalette(note.color, note.customColor).paper;
        rows.append(QJsonObject{{"id", note.id}, {"title", note.displayTitle()},
                                {"text", note.plainText}, {"folder", normalizeNoteLocation(note.location)},
                                {"updated", (note.updatedAt.isValid() ? note.updatedAt : note.createdAt).toMSecsSinceEpoch()},
                                {"color", color.name()}, {"stored", note.inLibrary}});
    }
    m_page = {{"page", "library"}, {"rows", rows}};
    emit m_web->message(QStringLiteral("refresh"), m_page);
#else
    clearRows();
    m_countLabel->setText(QStringLiteral("%1 张").arg(notes.size()));
    if (notes.isEmpty()) {
        m_emptyLabel = new QLabel(m_notes.isEmpty() ? QStringLiteral("暂无便签")
                                                    : QStringLiteral("该文件夹暂无便签"),
                                  m_rowsLayout->parentWidget());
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
#endif
}

void LibraryWindow::clearRows()
{
    m_rowById.clear();
    while (QLayoutItem *item = m_rowsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    m_emptyLabel = nullptr;
}

QWidget *LibraryWindow::createRow(const Note &note)
{
    auto *row = new QWidget(m_rowsLayout->parentWidget());
    row->setObjectName(QStringLiteral("libraryNoteRow"));
    row->setProperty("noteId", note.id);
    row->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(4, 12, 4, 12);
    layout->setSpacing(12);

    layout->addWidget(makeColorDot(note.color, note.customColor, row));

    auto *textLayout = new QVBoxLayout;
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(3);
    auto *title = new QLabel(note.displayTitle(), row);
    title->setObjectName(QStringLiteral("libraryNoteTitle"));
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 14px; font-weight: 600;"));
    auto *time = new QLabel(noteMetaText(note), row);
    time->setObjectName(QStringLiteral("libraryNoteMeta"));
    time->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 11px;"));
    textLayout->addWidget(title);
    textLayout->addWidget(time);
    layout->addLayout(textLayout, 1);

    auto *view = new QToolButton(row);
    view->setObjectName(QStringLiteral("libraryViewButton"));
    view->setText(QStringLiteral("查看"));
    view->setToolTip(QStringLiteral("查看便签（仍保存在便签库）"));
    view->setToolButtonStyle(Qt::ToolButtonTextOnly);
    view->setCursor(Qt::PointingHandCursor);
    view->setStyleSheet(QStringLiteral(
        "QToolButton { border: none; background: transparent; color: #2F6FEB; padding: 4px 10px; }"
        "QToolButton:hover { background: rgba(47,111,235,0.08); border-radius: 6px; }"));
    connect(view, &QToolButton::clicked, this, [this, id = note.id] {
        emit viewRequested(id);
    });
    layout->addWidget(view);

    auto *remove = new IconButton(IconType::Trash, Theme::textSecondary(), 18, row);
    remove->setObjectName(QStringLiteral("libraryDeleteButton"));
    remove->setToolTip(QStringLiteral("永久删除"));
    connect(remove, &QToolButton::clicked, this, [this, id = note.id] {
        emit deleteRequested(id);
    });
    layout->addWidget(remove);

    m_rowById.insert(note.id, row);
    return row;
}

void LibraryWindow::paintEvent(QPaintEvent *)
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
    painter.setBrush(QColor(246, 247, 250));
    painter.setPen(QPen(QColor(0, 0, 0, 28), 1));
    painter.drawRoundedRect(card, Theme::CornerRadius, Theme::CornerRadius);
}
