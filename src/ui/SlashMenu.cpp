#include "SlashMenu.h"

#include <QApplication>
#include <QBrush>
#include <QHeaderView>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int MaxVisibleRows = 8;
constexpr int RowHeight = 34;
constexpr int MenuWidth = 268;
constexpr int SearchHeight = 34;

} // namespace

SlashMenu::SlashMenu(QWidget *parent)
    : QWidget(parent)
{
    // A child widget must never take focus or the editor would stop receiving
    // the characters that filter the palette.
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(MenuWidth);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("搜索插入内容"));
    m_search->setFixedHeight(SearchHeight);
    m_search->setStyleSheet(QStringLiteral(
        "QLineEdit { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12);"
        " border-radius: 8px; padding: 0 10px; color: #2B2B2B; }"
        "QLineEdit:focus { border-color: rgba(0,0,0,0.24); }"));
    m_search->hide();
    m_search->installEventFilter(this);
    connect(m_search, &QLineEdit::textChanged, this, &SlashMenu::searchChanged);
    layout->addWidget(m_search);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setMouseTracking(true);
    m_tree->setFocusPolicy(Qt::NoFocus);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tree->setStyleSheet(QStringLiteral(
        "QTreeWidget { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12);"
        " border-radius: 9px; padding: 4px; outline: none; }"
        "QTreeWidget::item { padding: 4px 10px; border-radius: 5px; color: #2B2B2B; }"
        "QTreeWidget::item:selected { background: rgba(0,0,0,0.07); }"
        "QScrollBar:vertical { width: 8px; background: transparent; margin: 2px; }"
        "QScrollBar::handle:vertical { background: rgba(0,0,0,0.16); border-radius: 3px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->resizeSection(0, 178);
    m_tree->header()->resizeSection(1, 62);
    layout->addWidget(m_tree);

    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int) {
        emit activated(m_tree->indexOfTopLevelItem(item));
    });
    connect(m_tree, &QTreeWidget::itemEntered, this, [this](QTreeWidgetItem *item, int) {
        m_tree->setCurrentItem(item);
    });
}

void SlashMenu::setItems(const QStringList &titles, const QStringList &hints)
{
    m_tree->clear();
    const QBrush hintColor(QColor(QStringLiteral("#8A8A8A")));
    for (int i = 0; i < titles.size(); ++i) {
        auto *item = new QTreeWidgetItem(m_tree, {titles.at(i), hints.value(i)});
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setForeground(1, hintColor);
        item->setSizeHint(0, QSize(0, RowHeight));
    }
    const int rows = qMin(titles.size(), MaxVisibleRows);
    const int scrollbar = titles.size() > MaxVisibleRows ? 16 : 0;
    setFixedHeight(rows * RowHeight + 12 + scrollbar
                   + (m_searchVisible ? SearchHeight + 4 : 0));
    if (m_tree->topLevelItemCount() > 0)
        m_tree->setCurrentItem(m_tree->topLevelItem(0));
}

void SlashMenu::setSearchVisible(bool visible)
{
    m_searchVisible = visible;
    m_search->setVisible(visible);
    updateSize();
}

void SlashMenu::clearSearch()
{
    QSignalBlocker blocker(m_search);
    m_search->clear();
}

void SlashMenu::focusSearch()
{
    if (m_searchVisible && m_search)
        m_search->setFocus(Qt::OtherFocusReason);
}

bool SlashMenu::searchHasFocus() const
{
    return m_search && m_search->hasFocus();
}

bool SlashMenu::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_search)
        return QWidget::eventFilter(watched, event);
    if (event->type() == QEvent::FocusOut && m_searchVisible) {
        // The new focus widget is only final after the event loop returns.
        QTimer::singleShot(0, this, [this] {
            if (!m_searchVisible)
                return;
            QWidget *focus = QApplication::focusWidget();
            if (!focus || (focus != this && !isAncestorOf(focus)))
                emit focusLost();
        });
        return QWidget::eventFilter(watched, event);
    }
    if (event->type() != QEvent::KeyPress)
        return QWidget::eventFilter(watched, event);
    auto *keyEvent = static_cast<QKeyEvent *>(event);
    switch (keyEvent->key()) {
    case Qt::Key_Down:
        moveSelection(1);
        return true;
    case Qt::Key_Up:
        moveSelection(-1);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        activateCurrent();
        return true;
    case Qt::Key_Escape:
        emit dismissed();
        return true;
    default:
        return QWidget::eventFilter(watched, event);
    }
}

void SlashMenu::updateSize()
{
    const int rows = qMin(m_tree->topLevelItemCount(), MaxVisibleRows);
    const int scrollbar = m_tree->topLevelItemCount() > MaxVisibleRows ? 16 : 0;
    setFixedHeight(rows * RowHeight + 12 + scrollbar
                   + (m_searchVisible ? SearchHeight + 4 : 0));
}

void SlashMenu::showAt(const QPoint &position)
{
    move(position);
    show();
    raise();
    if (m_searchVisible)
        focusSearch();
}

void SlashMenu::moveSelection(int delta)
{
    const int count = m_tree->topLevelItemCount();
    if (count == 0)
        return;
    const int current = qMax(0, m_tree->indexOfTopLevelItem(m_tree->currentItem()));
    const int row = (current + delta + count) % count;
    m_tree->setCurrentItem(m_tree->topLevelItem(row));
    m_tree->scrollToItem(m_tree->topLevelItem(row));
}

int SlashMenu::currentRow() const
{
    return m_tree->indexOfTopLevelItem(m_tree->currentItem());
}

void SlashMenu::activateCurrent()
{
    const int row = currentRow();
    if (row >= 0)
        emit activated(row);
}
