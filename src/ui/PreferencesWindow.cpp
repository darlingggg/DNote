#ifdef DNOTE_WEB_UI
#include "WebSurface.h"
#include <QJsonArray>
#endif
#include "PreferencesWindow.h"

#include "IconFactory.h"
#include "Theme.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QFrame>
#include <QFontDialog>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QList>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolTip>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <QTimer>

namespace {

class PrefsHeader : public QWidget
{
public:
    explicit PrefsHeader(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(50);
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

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(QStringLiteral("color: #6A6A6A; font-size: 11px;"));
    return label;
}

const QList<QKeySequence> &reservedLocalShortcuts()
{
    static const QList<QKeySequence> shortcuts = {
        QKeySequence(QStringLiteral("Ctrl+C")),
        QKeySequence(QStringLiteral("Ctrl+V")),
        QKeySequence(QStringLiteral("Ctrl+X")),
        QKeySequence(QStringLiteral("Ctrl+Z")),
        QKeySequence(QStringLiteral("Ctrl+Y")),
        QKeySequence(QStringLiteral("Ctrl+A")),
        QKeySequence(QStringLiteral("Ctrl+B")),
        QKeySequence(QStringLiteral("Ctrl+I")),
        QKeySequence(QStringLiteral("Ctrl+U")),
        QKeySequence(QStringLiteral("Ctrl+K")),
        QKeySequence(QStringLiteral("Ctrl+F")),
        QKeySequence(QStringLiteral("Ctrl+E")),
        QKeySequence(QStringLiteral("Ctrl+S")),
        QKeySequence(QStringLiteral("Ctrl+/")),
        QKeySequence(QStringLiteral("Ctrl+Return")),
        QKeySequence(QStringLiteral("Ctrl+Enter")),
        QKeySequence(QStringLiteral("Ctrl+Period")),
        QKeySequence(QStringLiteral("Ctrl+Shift+7")),
        QKeySequence(QStringLiteral("Ctrl+Shift+8")),
        QKeySequence(QStringLiteral("Ctrl+Shift+9")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Z")),
        QKeySequence(QStringLiteral("Ctrl+Backspace")),
        QKeySequence(QStringLiteral("Ctrl+Delete")),
        QKeySequence(QStringLiteral("Ctrl+Left")),
        QKeySequence(QStringLiteral("Ctrl+Right")),
        QKeySequence(QStringLiteral("Ctrl+Up")),
        QKeySequence(QStringLiteral("Ctrl+Down")),
        QKeySequence(QStringLiteral("Ctrl+Home")),
        QKeySequence(QStringLiteral("Ctrl+End")),
        QKeySequence(QStringLiteral("Ctrl+Insert")),
        QKeySequence(QStringLiteral("Shift+Insert")),
        QKeySequence(QStringLiteral("Shift+Delete")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Left")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Right")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Up")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Down")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Home")),
        QKeySequence(QStringLiteral("Ctrl+Shift+End")),
        QKeySequence(Qt::Key_Escape),
    };
    return shortcuts;
}

bool hasRequiredShortcutModifier(const QKeySequence &sequence)
{
    if (sequence.isEmpty())
        return true;
    if (sequence.count() != 1)
        return false;
    const QKeyCombination combination = sequence[0];
    const Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    if (modifiers.testFlag(Qt::ControlModifier) || modifiers.testFlag(Qt::AltModifier)
        || modifiers.testFlag(Qt::MetaModifier)) {
        return true;
    }
    const int key = combination.key();
    return key >= Qt::Key_F1 && key <= Qt::Key_F12;
}

QString shortcutRejectMessage(const QKeySequence &sequence)
{
    if (!sequence.isEmpty() && !hasRequiredShortcutModifier(sequence)) {
        return QStringLiteral("快捷键至少需要 Ctrl/Alt/Meta 修饰键，或使用 F1–F12");
    }
    return QStringLiteral("该快捷键已被其他功能占用");
}

} // namespace

PreferencesWindow::PreferencesWindow(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
#if !defined(DNOTE_WEB_UI) || !defined(Q_OS_WIN)
    setAttribute(Qt::WA_TranslucentBackground);
#endif
    setWindowTitle(QStringLiteral("偏好设置"));
#ifdef DNOTE_WEB_UI
    resize(478, 416);
#else
    resize(760, 600);
#endif
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                              Theme::ShadowMargin, Theme::ShadowMargin);

    auto *card = new QWidget(this);
    card->setAttribute(Qt::WA_TranslucentBackground);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(22, 10, 22, 22);
    cardLayout->setSpacing(0);

    auto *header = new PrefsHeader(card);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(8);
    auto *title = new QLabel(QStringLiteral("偏好设置"), header);
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 18px; font-weight: 600;"));
    headerLayout->addWidget(title);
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

#ifdef DNOTE_WEB_UI
    m_stack = new QStackedWidget(card);
    m_web = new WebSurface(m_stack);
    m_web->handle = [this](const QString &command, const QJsonObject &args) {
        if (command == "ready")
            return m_page;
        if (command == "keys") {
            m_stack->setCurrentIndex(1);
        } else if (command == "data") {
            emit openDataDirRequested();
        } else if (command == "dock") {
            const bool enabled = args.value("value").toString() == "true";
            setDockAtEdges(enabled);
            emit dockAtEdgesChanged(enabled);
        } else if (command == "resetFont") {
            setDefaultFontFamily(QString());
            emit defaultFontFamilyChanged(QString());
        } else if (command == "font") {
            chooseDefaultFont();
        }
        return QJsonObject();
    };
    m_stack->addWidget(m_web->view);
    m_stack->addWidget(buildShortcutsPage());
    cardLayout->addSpacing(6);
    cardLayout->addWidget(m_stack, 1);
#else
    auto *tabs = new QWidget(card);
    tabs->setFixedHeight(44);
    auto *tabLayout = new QHBoxLayout(tabs);
    tabLayout->setContentsMargins(2, 2, 2, 2);
    tabLayout->setSpacing(2);
    tabs->setStyleSheet(QStringLiteral("background: rgba(0,0,0,0.06); border-radius: 10px;"));
    m_shortcutTab = new QPushButton(QStringLiteral("快捷键"), tabs);
    m_generalTab = new QPushButton(QStringLiteral("通用"), tabs);
    m_dataTab = new QPushButton(QStringLiteral("数据"), tabs);
    auto *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (auto *button : {m_shortcutTab, m_generalTab, m_dataTab}) {
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(QStringLiteral(
            "QPushButton { border: none; background: transparent; padding: 7px 20px; border-radius: 8px; color: #4A4A4A; }"
            "QPushButton:checked { background: #FDFDFC; color: #1F1F1F; font-weight: 600; }"
            "QPushButton:hover:!checked { background: rgba(255,255,255,0.45); }"));
        group->addButton(button);
        tabLayout->addWidget(button);
    }
    m_shortcutTab->setChecked(true);
    tabLayout->addStretch(1);
    cardLayout->addSpacing(16);
    cardLayout->addWidget(tabs);

    m_stack = new QStackedWidget(card);
    m_stack->addWidget(buildShortcutsPage());
    m_stack->addWidget(buildGeneralPage());
    m_stack->addWidget(buildDataPage());
    cardLayout->addSpacing(16);
    cardLayout->addWidget(m_stack, 1);

    connect(m_shortcutTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(0); });
    connect(m_generalTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(1); });
    connect(m_dataTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(2); });

#endif
    outer->addWidget(card);
    setDefaultFontFamily(QString());
}

QWidget *PreferencesWindow::buildShortcutsPage()
{
    auto *page = new QWidget;
    page->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *table = new QFrame(page);
    table->setStyleSheet(QStringLiteral(
        "QFrame { background: white; border: 1px solid #E3E5EC; border-radius: 12px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *tableLayout = new QVBoxLayout(table);
    tableLayout->setContentsMargins(0, 0, 0, 0);
    tableLayout->setSpacing(0);

    auto *header = new QWidget(table);
    header->setFixedHeight(40);
    header->setStyleSheet(QStringLiteral("background: rgba(0,0,0,0.035); border-top-left-radius: 10px; border-top-right-radius: 10px;"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(18, 0, 18, 0);
    headerLayout->addWidget(sectionLabel(QStringLiteral("功能"), header), 1);
    headerLayout->addWidget(sectionLabel(QStringLiteral("快捷键"), header));
    tableLayout->addWidget(header);

    auto addRow = [table, tableLayout](const QString &name, QKeySequenceEdit **editOut) {
        auto *row = new QWidget(table);
        row->setFixedHeight(62);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(18, 0, 18, 0);
        auto *label = new QLabel(name, row);
        label->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 14px;"));
        rowLayout->addWidget(label, 1);
        auto *edit = new QKeySequenceEdit(row);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        edit->setMaximumSequenceLength(1);
#endif
        edit->setFixedWidth(210);
        edit->setMinimumHeight(34);
        edit->setStyleSheet(QStringLiteral(
            "QKeySequenceEdit { border: none; background: rgba(0,0,0,0.055); border-radius: 8px; padding: 6px 12px; color: #2B2B2B; }"
            "QKeySequenceEdit QLineEdit { border: none; background: transparent; color: #2B2B2B; }"));
        QPalette editPalette = edit->palette();
        editPalette.setColor(QPalette::Base, QColor(0, 0, 0, 14));
        editPalette.setColor(QPalette::Text, QColor(QStringLiteral("#2B2B2B")));
        editPalette.setColor(QPalette::Highlight, QColor(0, 0, 0, 35));
        editPalette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#2B2B2B")));
        edit->setPalette(editPalette);
        rowLayout->addWidget(edit);
        tableLayout->addWidget(row);
        auto *line = new QFrame(table);
        line->setFrameShape(QFrame::HLine);
        line->setStyleSheet(QStringLiteral("QFrame { color: rgba(0,0,0,0.07); }"));
        tableLayout->addWidget(line);
        *editOut = edit;
    };

    addRow(QStringLiteral("新建便签"), &m_newEdit);
    m_newEdit->setObjectName(QStringLiteral("newShortcutEdit"));
    addRow(QStringLiteral("显示所有便签"), &m_showAllEdit);
    m_showAllEdit->setObjectName(QStringLiteral("showAllShortcutEdit"));
    addRow(QStringLiteral("隐藏所有便签"), &m_hideAllEdit);
    m_hideAllEdit->setObjectName(QStringLiteral("hideAllShortcutEdit"));

    connect(m_newEdit, &QKeySequenceEdit::keySequenceChanged, this, &PreferencesWindow::emitShortcuts);
    connect(m_showAllEdit, &QKeySequenceEdit::keySequenceChanged, this, &PreferencesWindow::emitShortcuts);
    connect(m_hideAllEdit, &QKeySequenceEdit::keySequenceChanged, this, &PreferencesWindow::emitShortcuts);

    layout->addWidget(table);

    auto *bottom = new QHBoxLayout;
    bottom->addStretch(1);
#ifdef DNOTE_WEB_UI
    auto *back = new QPushButton(QStringLiteral("返回偏好设置"), page);
    back->setCursor(Qt::PointingHandCursor);
    back->setStyleSheet(QStringLiteral(
        "QPushButton { color: #2969C6; border: none; border-radius: 7px; padding: 7px 10px; }"
        "QPushButton:hover { background: #DFEBFD; }"));
    connect(back, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(0); });
    bottom->insertWidget(0, back);
#endif
    auto *restore = new QPushButton(QStringLiteral("恢复默认"), page);
    restore->setCursor(Qt::PointingHandCursor);
    restore->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #6A6A6A; padding: 6px 10px; }"
        "QPushButton:hover { color: #2B2B2B; }"));
    connect(restore, &QPushButton::clicked, this, [this] {
        setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                     QKeySequence(QStringLiteral("Alt+2")),
                     QKeySequence(QStringLiteral("Alt+3")));
        emit restoreDefaultsRequested();
    });
    bottom->addWidget(restore);
    layout->addSpacing(8);
    layout->addLayout(bottom);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildGeneralPage()
{
    auto *page = new QWidget;
    page->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto *card = new QFrame(page);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background: white; border: 1px solid #E3E5EC; border-radius: 12px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(20, 18, 20, 18);
    cardLayout->setSpacing(8);

    auto *fontRow = new QHBoxLayout;
    auto *fontLabel = new QLabel(QStringLiteral("默认正文字体"), card);
    fontLabel->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 14px;"));
    fontRow->addWidget(fontLabel, 1);
    m_resetFontButton = new QPushButton(QStringLiteral("恢复内置字体"), card);
    m_resetFontButton->setCursor(Qt::PointingHandCursor);
    m_resetFontButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #6A6A6A; padding: 4px 6px; }"
        "QPushButton:hover { color: #2B2B2B; }"));
    connect(m_resetFontButton, &QPushButton::clicked, this, [this] {
        setDefaultFontFamily(QString());
        emit defaultFontFamilyChanged(QString());
    });
    fontRow->addWidget(m_resetFontButton);
    m_defaultFontButton = new QPushButton(card);
    m_defaultFontButton->setCursor(Qt::PointingHandCursor);
    m_defaultFontButton->setMinimumWidth(190);
    m_defaultFontButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: 1px solid rgba(0,0,0,0.10); background: #FDFDFC; border-radius: 7px; padding: 6px 12px; color: #2B2B2B; }"
        "QPushButton:hover { background: rgba(0,0,0,0.04); }"));
    connect(m_defaultFontButton, &QPushButton::clicked, this, &PreferencesWindow::chooseDefaultFont);
    fontRow->addWidget(m_defaultFontButton);
    cardLayout->addLayout(fontRow);

    auto *fontHint = new QLabel(QStringLiteral("未单独设置字体的便签都会使用这个字体；默认使用内置的 JetBrains Mono。"), card);
    fontHint->setWordWrap(true);
    fontHint->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    cardLayout->addWidget(fontHint);

    m_dockCheckbox = new QCheckBox(QStringLiteral("拖到屏幕边缘时收纳便签"), card);
    m_dockCheckbox->setCursor(Qt::PointingHandCursor);
    m_dockCheckbox->setStyleSheet(QStringLiteral(
        "QCheckBox { color: #2B2B2B; font-size: 14px; spacing: 10px; }"
        "QCheckBox::indicator { width: 18px; height: 18px; }"));
    connect(m_dockCheckbox, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!m_updating)
            emit dockAtEdgesChanged(enabled);
    });
    cardLayout->addWidget(m_dockCheckbox);

    auto *hint = new QLabel(QStringLiteral("把便签拖到屏幕左侧、右侧或顶部，便签会收纳成边缘标签；点击标签即可展开。"), card);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    hint->setContentsMargins(28, 0, 0, 0);
    cardLayout->addWidget(hint);

    layout->addWidget(card);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildDataPage()
{
    auto *page = new QWidget;
    page->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto *card = new QFrame(page);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background: white; border: 1px solid #E3E5EC; border-radius: 12px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(20, 18, 20, 16);
    cardLayout->setSpacing(10);

    auto *row = new QHBoxLayout;
    auto *icon = new QLabel(card);
    icon->setPixmap(IconFactory::make(IconType::Folder, QColor(QStringLiteral("#5B8F6A")), 34).pixmap(34, 34));
    icon->setFixedSize(44, 44);
    icon->setAlignment(Qt::AlignCenter);
    icon->setStyleSheet(QStringLiteral("background: rgba(91,143,106,0.12); border-radius: 10px;"));
    row->addWidget(icon);
    auto *texts = new QVBoxLayout;
    auto *title = new QLabel(QStringLiteral("数据保存在这台电脑"), card);
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 15px; font-weight: 600;"));
    auto *desc = new QLabel(
        QStringLiteral("打开数据目录可查看便签数据库和附件。"),
        card);
    desc->setWordWrap(true);
    desc->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    texts->addWidget(title);
    texts->addWidget(desc);
    row->addLayout(texts, 1);
    cardLayout->addLayout(row);

    auto *line = new QFrame(card);
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("QFrame { color: rgba(0,0,0,0.07); }"));
    cardLayout->addWidget(line);

    auto *bottom = new QHBoxLayout;
    m_countsLabel = new QLabel(QStringLiteral("0 张使用中 · 0 张已入库"), card);
    m_countsLabel->setStyleSheet(QStringLiteral("color: #6A6A6A; font-size: 11px;"));
    bottom->addWidget(m_countsLabel, 1);
    auto *open = new QPushButton(QStringLiteral("在文件管理器中显示"), card);
    open->setCursor(Qt::PointingHandCursor);
    open->setStyleSheet(QStringLiteral(
        "QPushButton { border: 1px solid rgba(0,0,0,0.10); background: #FDFDFC; border-radius: 7px; padding: 6px 12px; color: #2B2B2B; }"
        "QPushButton:hover { background: rgba(0,0,0,0.04); }"));
    connect(open, &QPushButton::clicked, this, &PreferencesWindow::openDataDirRequested);
    bottom->addWidget(open);
    cardLayout->addLayout(bottom);
    layout->addWidget(card);

    auto *note = new QLabel(QStringLiteral("数据文件由 DNote 管理，直接修改或移动可能导致内容无法读取。"), page);
    note->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 10px;"));
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);
    return page;
}

void PreferencesWindow::chooseDefaultFont()
{
    bool accepted = false;
    QFont initial = Theme::editorFont(13);
    if (!m_defaultFontFamily.isEmpty())
        initial.setFamilies(Theme::fontFamiliesFor(m_defaultFontFamily));
    const QFont picked = QFontDialog::getFont(&accepted, initial, this,
                                              QStringLiteral("默认正文字体"));
    if (!accepted)
        return;
    setDefaultFontFamily(picked.family());
    emit defaultFontFamilyChanged(picked.family());
}

void PreferencesWindow::setShortcuts(const QKeySequence &newShortcut,
                                     const QKeySequence &showAllShortcut,
                                     const QKeySequence &hideAllShortcut)
{
    m_updating = true;
    m_newEdit->setKeySequence(newShortcut);
    m_showAllEdit->setKeySequence(showAllShortcut);
    m_hideAllEdit->setKeySequence(hideAllShortcut);
    m_acceptedNew = newShortcut;
    m_acceptedShowAll = showAllShortcut;
    m_acceptedHideAll = hideAllShortcut;
    m_updating = false;
}

void PreferencesWindow::setDataCounts(int active, int library)
{
    const QString counts = QStringLiteral("%1 张使用中 · %2 张已入库").arg(active).arg(library);
#ifdef DNOTE_WEB_UI
    m_page.insert("counts", counts);
    m_page.insert("active", active);
    m_page.insert("stored", library);
    emit m_web->message(QStringLiteral("refresh"), m_page);
#else
    m_countsLabel->setText(counts);
#endif
}

void PreferencesWindow::setDockAtEdges(bool enabled)
{
#ifdef DNOTE_WEB_UI
    m_page.insert("dock", enabled);
    emit m_web->message(QStringLiteral("refresh"), m_page);
#endif
    if (!m_dockCheckbox)
        return;
    QSignalBlocker blocker(m_dockCheckbox);
    m_dockCheckbox->setChecked(enabled);
}

void PreferencesWindow::setDefaultFontFamily(const QString &family)
{
    m_defaultFontFamily = family;
#ifdef DNOTE_WEB_UI
    m_page.insert("font", family);
    emit m_web->message(QStringLiteral("refresh"), m_page);
#endif
    if (m_defaultFontButton) {
        m_defaultFontButton->setText(family.isEmpty()
                                         ? Theme::builtinFontDisplayName()
                                         : family);
    }
    if (m_resetFontButton)
        m_resetFontButton->setVisible(!family.isEmpty());
}

void PreferencesWindow::emitShortcuts()
{
    if (m_updating)
        return;
    const QKeySequence newShortcut = m_newEdit->keySequence();
    const QKeySequence showAll = m_showAllEdit->keySequence();
    const QKeySequence hideAll = m_hideAllEdit->keySequence();

    // One combination can drive only one action: a second XGrabKey on the same
    // key fails silently, so reject the change instead of losing an action.
    QKeySequenceEdit *conflict = nullptr;
    const auto &localShortcuts = reservedLocalShortcuts();
    if (!newShortcut.isEmpty()
        && (!hasRequiredShortcutModifier(newShortcut) || newShortcut == showAll
            || newShortcut == hideAll || localShortcuts.contains(newShortcut)))
        conflict = m_newEdit;
    else if (!showAll.isEmpty()
             && (!hasRequiredShortcutModifier(showAll) || showAll == hideAll
                 || localShortcuts.contains(showAll)))
        conflict = m_showAllEdit;
    else if (!hideAll.isEmpty()
             && (!hasRequiredShortcutModifier(hideAll)
                 || localShortcuts.contains(hideAll)))
        conflict = m_hideAllEdit;
    if (conflict) {
        const QKeySequence rejected = conflict == m_newEdit ? newShortcut
            : (conflict == m_showAllEdit ? showAll : hideAll);
        setShortcuts(m_acceptedNew, m_acceptedShowAll, m_acceptedHideAll);
        QToolTip::showText(conflict->mapToGlobal(QPoint(0, conflict->height())),
                           shortcutRejectMessage(rejected), conflict);
        return;
    }

    m_acceptedNew = newShortcut;
    m_acceptedShowAll = showAll;
    m_acceptedHideAll = hideAll;
    emit shortcutsChanged(newShortcut, showAll, hideAll);
}

void PreferencesWindow::paintEvent(QPaintEvent *)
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

void PreferencesWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    update();
    emit visibilityChanged(true);
    QTimer::singleShot(0, this, [this] {
        m_newEdit->update();
        m_showAllEdit->update();
        m_hideAllEdit->update();
        m_stack->update();
    });
}

void PreferencesWindow::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    emit visibilityChanged(false);
}
