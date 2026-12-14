#include "EditorToolBar.h"

#include "IconButton.h"
#include "Theme.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QToolButton>

namespace {

constexpr Qt::Alignment HorizontalAlignmentMask =
    Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter | Qt::AlignJustify;

// One colour swatch per highlight entry, shared by both highlight menus.
QIcon highlightIcon(const QColor &color)
{
    QPixmap pixmap(14, 14);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(0, 0, 0, 45), 1.0));
    painter.setBrush(color.alpha() == 0 ? QColor(Qt::transparent) : color);
    painter.drawEllipse(QRectF(2, 2, 10, 10));
    return QIcon(pixmap);
}

// Text color choices shared by the toolbar popup and the overflow menu.
const QList<QPair<QString, QColor>> &inkColors()
{
    static const QList<QPair<QString, QColor>> colors = {
        {QStringLiteral("深灰"), QColor(QStringLiteral("#242429"))},
        {QStringLiteral("红色"), QColor(QStringLiteral("#A3273A"))},
        {QStringLiteral("橙色"), QColor(QStringLiteral("#855100"))},
        {QStringLiteral("绿色"), QColor(QStringLiteral("#146648"))},
        {QStringLiteral("蓝色"), QColor(QStringLiteral("#1657AD"))},
        {QStringLiteral("紫色"), QColor(QStringLiteral("#753797"))},
    };
    return colors;
}

} // namespace

EditorToolBar::EditorToolBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(Theme::ToolBarHeight);
    setAttribute(Qt::WA_TranslucentBackground);
    buildUi();
}

void EditorToolBar::buildUi()
{
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(14, 9, 14, 9);
    m_layout->setSpacing(1);

    m_styleCombo = new QComboBox(this);
    m_styleCombo->addItems({QStringLiteral("正文"), QStringLiteral("标题 1"),
                            QStringLiteral("标题 2"), QStringLiteral("标题 3")});
    m_styleCombo->setFixedWidth(72);
    m_styleCombo->setCursor(Qt::PointingHandCursor);
    m_styleCombo->setStyleSheet(QStringLiteral(
        "QComboBox { border: none; background: transparent; padding: 2px 4px; color: #2B2B2B; }"
        "QComboBox:hover { background: rgba(0,0,0,0.05); border-radius: 6px; }"
        "QComboBox::drop-down { border: none; width: 14px; }"
        "QComboBox QAbstractItemView { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.10); }"));
    connect(m_styleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &EditorToolBar::headingLevelChanged);
    m_layout->addWidget(m_styleCombo);
    addSeparator();

    auto *insert = addButton(IconType::Plus, QStringLiteral("插入内容  Ctrl+/"),
                             Action::InsertMenu, false);

    const QColor iconColor = m_palette.ink;
    auto add = [this](IconType type, const QString &tip, Action action, bool checkable) {
        return addButton(type, tip, action, checkable);
    };
    add(IconType::Bold, QStringLiteral("加粗  Ctrl+B"), Action::Bold, true);
    add(IconType::Italic, QStringLiteral("斜体  Ctrl+I"), Action::Italic, true);
    add(IconType::BulletList, QStringLiteral("无序列表"), Action::BulletList, true);
    add(IconType::Todo, QStringLiteral("待办清单  Ctrl+Shift+9"), Action::Todo, true);

    m_fontCombo = new QComboBox(this);
    m_fontCombo->addItem(QStringLiteral("正文"), 0);
    for (int size : {12, 14, 16, 18, 20, 24, 30, 36})
        m_fontCombo->addItem(QStringLiteral("%1").arg(size), size);
    m_fontCombo->setFixedWidth(58);
    m_fontCombo->setCursor(Qt::PointingHandCursor);
    m_fontCombo->setToolTip(QStringLiteral("选中文字字号"));
    m_fontCombo->setStyleSheet(m_styleCombo->styleSheet());
    connect(m_fontCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        emit selectionFontSizeChanged(m_fontCombo->itemData(index).toInt());
    });
    m_layout->addWidget(m_fontCombo);

    auto *undo = add(IconType::Undo, QStringLiteral("撤销  Ctrl+Z"), Action::Undo, false);
    auto *redo = add(IconType::Redo, QStringLiteral("重做  Ctrl+Y"), Action::Redo, false);
    auto *link = add(IconType::Link, QStringLiteral("链接  Ctrl+K"), Action::Link, false);
    auto *image = add(IconType::Image, QStringLiteral("插入图片"), Action::Image, false);

    auto *underline = add(IconType::Underline, QStringLiteral("下划线  Ctrl+U"), Action::Underline, true);
    auto *strike = add(IconType::Strike, QStringLiteral("删除线"), Action::Strike, true);
    auto *code = add(IconType::Code, QStringLiteral("行内代码"), Action::InlineCode, true);
    auto *codeBlock = add(IconType::CodeBlock, QStringLiteral("代码块"), Action::CodeBlock, true);
    auto *rule = add(IconType::HorizontalRule, QStringLiteral("分隔线"), Action::HorizontalRule, false);

    m_highlight = new IconButton(IconType::TextColor, iconColor, 20, this);
    m_highlight->setFixedSize(28, 28);
    m_highlight->setToolTip(QStringLiteral("高亮"));
    m_highlight->setPopupMode(QToolButton::InstantPopup);
    m_highlight->setMenu(buildHighlightMenu());
    m_layout->addWidget(m_highlight);

    m_textColor = new IconButton(IconType::TextInk, iconColor, 20, this);
    m_textColor->setFixedSize(28, 28);
    m_textColor->setToolTip(QStringLiteral("文字颜色"));
    m_textColor->setPopupMode(QToolButton::InstantPopup);
    m_textColor->setMenu(buildTextColorMenu());
    m_layout->addWidget(m_textColor);

    m_table = new IconButton(IconType::Table, iconColor, 20, this);
    m_table->setFixedSize(28, 28);
    m_table->setToolTip(QStringLiteral("表格"));
    m_table->setPopupMode(QToolButton::InstantPopup);
    auto *tableMenu = new QMenu(this);
    tableMenu->setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 8px; padding: 5px; }"
        "QMenu::item { padding: 6px 18px 6px 10px; border-radius: 5px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"
        "QMenu::item:disabled { color: #ADADAD; }"));
    populateTableMenu(tableMenu);
    m_table->setMenu(tableMenu);
    m_layout->addWidget(m_table);

    m_alignment = new IconButton(IconType::AlignLeft, iconColor, 20, this);
    m_alignment->setFixedSize(28, 28);
    m_alignment->setToolTip(QStringLiteral("对齐"));
    m_alignment->setPopupMode(QToolButton::InstantPopup);
    auto *alignmentMenu = new QMenu(this);
    alignmentMenu->setStyleSheet(tableMenu->styleSheet());
    populateAlignmentMenu(alignmentMenu);
    m_alignment->setMenu(alignmentMenu);
    m_layout->addWidget(m_alignment);

    m_primaryWidgets = {link, image, undo, redo, m_fontCombo};
    m_compactWidgets = {insert, underline, strike, code, codeBlock, rule, m_highlight,
                        m_textColor, m_table, m_alignment};

    m_more = new IconButton(IconType::More, iconColor, 20, this);
    m_more->setFixedSize(28, 28);
    m_more->setCheckable(true);
    m_more->setToolTip(QStringLiteral("更多格式"));
    m_more->setPopupMode(QToolButton::InstantPopup);
    addMoreMenu();
    m_layout->addWidget(m_more);

    setTableState(false);
    setTextAlignment(Qt::AlignLeft);

    m_layout->addStretch(1);
    m_status = new QLabel(QStringLiteral("已保存"), this);
    m_status->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 11px;"));
    m_status->setMinimumWidth(40);
    m_status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_layout->addWidget(m_status);

    updateResponsiveLayout();
}

IconButton *EditorToolBar::addButton(IconType type, const QString &tooltip, Action action, bool checkable)
{
    auto *button = new IconButton(type, m_palette.ink, 20, this);
    button->setFixedSize(28, 28);
    button->setToolTip(tooltip);
    button->setCheckable(checkable);
    connect(button, &QToolButton::clicked, this, [this, action] {
        emit actionTriggered(action);
    });
    m_layout->addWidget(button);
    m_buttons.insert(action, button);
    return button;
}

void EditorToolBar::addSeparator()
{
    auto *separator = new QFrame(this);
    separator->setFrameShape(QFrame::VLine);
    separator->setFixedHeight(18);
    separator->setStyleSheet(QStringLiteral("QFrame { color: rgba(0,0,0,0.10); }"));
    m_layout->addSpacing(3);
    m_layout->addWidget(separator);
    m_layout->addSpacing(3);
}

QMenu *EditorToolBar::buildHighlightMenu()
{
    auto *menu = new QMenu(this);
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 8px; padding: 5px; }"
        "QMenu::item { padding: 6px 18px 6px 10px; border-radius: 5px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"));
    for (const auto &entry : Theme::highlightColors()) {
        QAction *action = menu->addAction(highlightIcon(entry.second), entry.first);
        connect(action, &QAction::triggered, this, [this, color = entry.second] {
            emit highlightRequested(color);
        });
    }
    return menu;
}

QMenu *EditorToolBar::buildTextColorMenu()
{
    auto *menu = new QMenu(this);
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 8px; padding: 5px; }"
        "QMenu::item { padding: 6px 18px 6px 10px; border-radius: 5px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"));
    QAction *reset = menu->addAction(QStringLiteral("默认文字颜色"));
    connect(reset, &QAction::triggered, this, [this] { emit textColorRequested(QColor()); });
    menu->addSeparator();
    for (const auto &entry : inkColors()) {
        QAction *action = menu->addAction(highlightIcon(entry.second), entry.first);
        connect(action, &QAction::triggered, this, [this, color = entry.second] {
            emit textColorRequested(color);
        });
    }
    return menu;
}

void EditorToolBar::populateTableMenu(QMenu *menu)
{
    QAction *insert = menu->addAction(QStringLiteral("插入 3×3 表格"));
    connect(insert, &QAction::triggered, this, [this] {
        emit tableActionRequested(TableAction::Insert);
    });
    menu->addSeparator();

    auto addEditAction = [menu, this](const QString &text, TableAction action) {
        QAction *item = menu->addAction(text);
        connect(item, &QAction::triggered, this, [this, action] {
            emit tableActionRequested(action);
        });
        m_tableEditActions.append(item);
    };
    addEditAction(QStringLiteral("下方插入行"), TableAction::AddRowAfter);
    addEditAction(QStringLiteral("右侧插入列"), TableAction::AddColumnAfter);
    addEditAction(QStringLiteral("切换表头"), TableAction::ToggleHeader);
    menu->addSeparator();
    addEditAction(QStringLiteral("删除当前行"), TableAction::DeleteRow);
    addEditAction(QStringLiteral("删除当前列"), TableAction::DeleteColumn);
    addEditAction(QStringLiteral("删除表格"), TableAction::DeleteTable);
}

void EditorToolBar::populateAlignmentMenu(QMenu *menu)
{
    auto addAlignment = [menu, this](const QString &text, Qt::Alignment alignment) {
        QAction *item = menu->addAction(text);
        item->setCheckable(true);
        item->setData(static_cast<int>(alignment));
        connect(item, &QAction::triggered, this, [this, alignment] {
            emit alignmentRequested(alignment);
        });
        m_alignmentActions.append(item);
    };
    addAlignment(QStringLiteral("左对齐"), Qt::AlignLeft);
    addAlignment(QStringLiteral("居中"), Qt::AlignHCenter);
    addAlignment(QStringLiteral("右对齐"), Qt::AlignRight);
}

void EditorToolBar::addMoreMenu()
{
    auto *menu = new QMenu(this);
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 8px; padding: 5px; }"
        "QMenu::item { padding: 6px 18px 6px 10px; border-radius: 5px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"));

    auto *highlightMenu = menu->addMenu(QStringLiteral("高亮"));
    highlightMenu->setStyleSheet(menu->styleSheet());
    for (const auto &entry : Theme::highlightColors()) {
        QAction *action = highlightMenu->addAction(highlightIcon(entry.second), entry.first);
        connect(action, &QAction::triggered, this, [this, color = entry.second] {
            emit highlightRequested(color);
        });
    }
    auto *textColorMenu = menu->addMenu(QStringLiteral("文字颜色"));
    textColorMenu->setStyleSheet(menu->styleSheet());
    QAction *resetInk = textColorMenu->addAction(QStringLiteral("默认文字颜色"));
    connect(resetInk, &QAction::triggered, this, [this] { emit textColorRequested(QColor()); });
    for (const auto &entry : inkColors()) {
        QAction *action = textColorMenu->addAction(highlightIcon(entry.second), entry.first);
        connect(action, &QAction::triggered, this, [this, color = entry.second] {
            emit textColorRequested(color);
        });
    }
    menu->addSeparator();

    QAction *insertItem = menu->addAction(QStringLiteral("插入内容…"));
    connect(insertItem, &QAction::triggered, this, &EditorToolBar::insertMenuRequested);
    QMenu *tableMenu = menu->addMenu(QStringLiteral("表格"));
    tableMenu->setStyleSheet(menu->styleSheet());
    populateTableMenu(tableMenu);
    QMenu *alignmentMenu = menu->addMenu(QStringLiteral("对齐"));
    alignmentMenu->setStyleSheet(menu->styleSheet());
    populateAlignmentMenu(alignmentMenu);
    menu->addSeparator();

    auto addMenuAction = [menu, this](const QString &text, Action action) {
        QAction *actionItem = menu->addAction(text);
        connect(actionItem, &QAction::triggered, this, [this, action] {
            emit actionTriggered(action);
        });
    };
    addMenuAction(QStringLiteral("代码块"), Action::CodeBlock);
    addMenuAction(QStringLiteral("有序列表"), Action::NumberList);
    addMenuAction(QStringLiteral("下划线"), Action::Underline);
    addMenuAction(QStringLiteral("删除线"), Action::Strike);
    addMenuAction(QStringLiteral("行内代码"), Action::InlineCode);
    addMenuAction(QStringLiteral("链接"), Action::Link);
    addMenuAction(QStringLiteral("插入图片"), Action::Image);
    addMenuAction(QStringLiteral("撤销"), Action::Undo);
    addMenuAction(QStringLiteral("重做"), Action::Redo);
    addMenuAction(QStringLiteral("分隔线"), Action::HorizontalRule);
    addMenuAction(QStringLiteral("清除格式"), Action::ClearFormat);

    m_more->setMenu(menu);
}

void EditorToolBar::setNoteColor(NoteColor color, const QString &customColor)
{
    m_color = color;
    m_palette = Theme::notePalette(color, customColor);

    const QString comboStyle = QStringLiteral(
        "QComboBox { border: none; background: transparent; padding: 2px 4px; color: %1; }"
        "QComboBox:hover { background: rgba(127,127,127,0.12); border-radius: 6px; }"
        "QComboBox::drop-down { border: none; width: 14px; }"
        "QComboBox QAbstractItemView { background: %2; color: %1; border: 1px solid rgba(127,127,127,0.25); }")
        .arg(m_palette.ink.name(QColor::HexRgb), m_palette.paper.name(QColor::HexRgb));
    if (m_styleCombo)
        m_styleCombo->setStyleSheet(comboStyle);
    if (m_fontCombo)
        m_fontCombo->setStyleSheet(comboStyle);
    for (IconButton *button : m_buttons)
        button->setIconColor(m_palette.ink);
    if (m_highlight)
        m_highlight->setIconColor(m_palette.ink);
    if (m_textColor)
        m_textColor->setIconColor(m_palette.ink);
    if (m_table)
        m_table->setIconColor(m_palette.ink);
    if (m_alignment)
        m_alignment->setIconColor(m_palette.ink);
    if (m_more)
        m_more->setIconColor(m_palette.ink);
    if (m_status)
        m_status->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;")
                                    .arg(m_palette.muted.name(QColor::HexRgb)));
    update();
}

void EditorToolBar::setSaveState(const QString &state)
{
    if (!m_status)
        return;
    m_status->setText(state);
    if (state == QStringLiteral("保存失败"))
        m_status->setStyleSheet(QStringLiteral("color: #C43B3B; font-size: 11px;"));
    else if (state == QStringLiteral("保存中"))
        m_status->setStyleSheet(QStringLiteral("color: #5A5A5A; font-size: 11px;"));
    else
        m_status->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 11px;"));
}

void EditorToolBar::setFormatState(bool bold, bool italic, bool underline, bool strike,
                                   bool bullet, bool number, bool todo, bool code)
{
    auto setChecked = [this](Action action, bool checked) {
        if (IconButton *button = m_buttons.value(action, nullptr))
            button->setChecked(checked);
    };
    setChecked(Action::Bold, bold);
    setChecked(Action::Italic, italic);
    setChecked(Action::Underline, underline);
    setChecked(Action::Strike, strike);
    setChecked(Action::BulletList, bullet && !number);
    setChecked(Action::NumberList, number);
    setChecked(Action::Todo, todo);
    setChecked(Action::CodeBlock, code);
    if (m_more)
        m_more->setChecked(code);
}

void EditorToolBar::setHeadingLevel(int level)
{
    QSignalBlocker blocker(m_styleCombo);
    m_styleCombo->setCurrentIndex(qBound(0, level, 3));
}

void EditorToolBar::setTableState(bool inTable)
{
    for (QAction *action : m_tableEditActions)
        action->setEnabled(inTable);
    if (m_table)
        m_table->setToolTip(inTable ? QStringLiteral("表格（编辑当前表格）")
                                    : QStringLiteral("插入表格"));
}

void EditorToolBar::setTextAlignment(Qt::Alignment alignment)
{
    const Qt::Alignment current = alignment & HorizontalAlignmentMask;
    for (QAction *action : m_alignmentActions) {
        const Qt::Alignment value =
            static_cast<Qt::Alignment>(action->data().toInt()) & HorizontalAlignmentMask;
        action->setChecked(value == current);
    }
    if (m_alignment) {
        if (current == Qt::AlignHCenter)
            m_alignment->setIconType(IconType::AlignCenter);
        else if (current == Qt::AlignRight)
            m_alignment->setIconType(IconType::AlignRight);
        else
            m_alignment->setIconType(IconType::AlignLeft);
    }
}

void EditorToolBar::setFontSize(int pointSize)
{
    m_notePointSize = pointSize;
}

void EditorToolBar::setTextPointSize(int pointSize)
{
    if (!m_fontCombo)
        return;
    int index = 0;
    if (pointSize > 0 && pointSize != m_notePointSize) {
        const int found = m_fontCombo->findData(pointSize);
        if (found >= 0)
            index = found;
    }
    QSignalBlocker blocker(m_fontCombo);
    m_fontCombo->setCurrentIndex(index);
}

void EditorToolBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setPen(m_palette.separator);
    painter.drawLine(0, 0, width(), 0);
}

void EditorToolBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateResponsiveLayout();
}

void EditorToolBar::updateResponsiveLayout()
{
    // Buttons are 28px wide, so the full set only fits on a wide window; every
    // hidden control stays reachable through the overflow menu.
    const bool medium = width() >= 490;
    const bool wide = width() >= 700;
    for (QWidget *widget : m_primaryWidgets)
        widget->setVisible(medium);
    for (QWidget *widget : m_compactWidgets)
        widget->setVisible(wide);
    if (m_more)
        m_more->setVisible(true);
}
