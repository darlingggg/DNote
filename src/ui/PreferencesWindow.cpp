#include "PreferencesWindow.h"

#include "DNoteVersion.h"
#include "LibraryWindow.h"
#include "IconFactory.h"
#include "Theme.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDebug>
#include <QFrame>
#include <QFontDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWindow>

namespace {

const QString kPageTitleStyle =
    QStringLiteral("color: #F4F4F4; font-size: 24px; font-weight: 700;");
const QString kSectionStyle =
    QStringLiteral("color: #CFCFCF; font-size: 13px; font-weight: 600;");
const QString kRowTitleStyle =
    QStringLiteral("color: #F0F0F0; font-size: 13px; font-weight: 600;");
const QString kRowDescStyle = QStringLiteral("color: #989898; font-size: 11px;");
const QString kButtonStyle = QStringLiteral(
    "QPushButton { border: 1px solid rgba(255,255,255,0.12); background: #2B2B2B; "
    "border-radius: 8px; padding: 7px 14px; color: #F0F0F0; font-size: 12px; }"
    "QPushButton:hover { background: #363636; }"
    "QPushButton:pressed { background: #3F3F3F; }"
    "QPushButton:disabled { color: #6C6C6C; background: #222222; "
    "border-color: rgba(255,255,255,0.05); }");
const QString kInputStyle = QStringLiteral(
    "QLineEdit { border: 1px solid rgba(255,255,255,0.10); background: #262626; "
    "border-radius: 8px; padding: 5px 10px; color: #EDEDED; }"
    "QLineEdit:disabled { color: #777777; background: #222222; }");
const QString kComboStyle = QStringLiteral(
    "QComboBox { border: 1px solid rgba(255,255,255,0.10); background: #262626; "
    "border-radius: 8px; padding: 5px 10px; color: #EDEDED; min-width: 220px; }"
    "QComboBox:disabled { color: #777777; background: #222222; }"
    "QComboBox QAbstractItemView { background: #262626; color: #EDEDED; "
    "selection-background-color: #3A3A3A; border: 1px solid rgba(255,255,255,0.12); }");
const QString kShortcutStyle = QStringLiteral(
    "QKeySequenceEdit { border: 1px solid rgba(255,255,255,0.10); background: #262626; "
    "border-radius: 8px; padding: 5px 10px; color: #EDEDED; }"
    "QKeySequenceEdit QLineEdit { border: none; background: transparent; color: #EDEDED; }");
const QString kCheckStyle = QStringLiteral(
    "QCheckBox { color: #E6E6E6; font-size: 13px; spacing: 10px; }"
    "QCheckBox::indicator { width: 34px; height: 18px; border-radius: 9px; "
    "border: 1px solid rgba(255,255,255,0.18); background: #303030; }"
    "QCheckBox::indicator:checked { background: #F0F0F0; border-color: #F0F0F0; }"
    "QCheckBox::indicator:disabled { background: #242424; }");

class PrefsHeader : public QWidget
{
public:
    explicit PrefsHeader(QWidget *parent = nullptr)
        : QWidget(parent)
    {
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

QFrame *makeSettingsCard(QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("settingsCard"));
    card->setStyleSheet(QStringLiteral(
        "QFrame#settingsCard { background: #202020; border: 1px solid rgba(255,255,255,0.08); "
        "border-radius: 12px; }"));
    return card;
}

QFrame *makeSeparator(QWidget *parent)
{
    auto *line = new QFrame(parent);
    line->setFixedHeight(1);
    line->setStyleSheet(QStringLiteral("background: rgba(255,255,255,0.07); border: none;"));
    return line;
}

QLabel *pageTitle(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(kPageTitleStyle);
    return label;
}

QLabel *sectionTitle(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(kSectionStyle);
    return label;
}

QPushButton *actionButton(const QString &text, const QString &objectName,
                          const QString &tooltip = QString())
{
    auto *button = new QPushButton(text);
    button->setObjectName(objectName);
    button->setCursor(Qt::PointingHandCursor);
    button->setStyleSheet(kButtonStyle);
    if (!tooltip.isEmpty())
        button->setToolTip(tooltip);
    return button;
}

QWidget *makeTextBlock(const QString &title, const QString &description, QWidget *parent)
{
    auto *block = new QWidget(parent);
    block->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(block);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(3);
    auto *titleLabel = new QLabel(title, block);
    titleLabel->setStyleSheet(kRowTitleStyle);
    titleLabel->setWordWrap(true);
    layout->addWidget(titleLabel);
    if (!description.isEmpty()) {
        auto *descLabel = new QLabel(description, block);
        descLabel->setStyleSheet(kRowDescStyle);
        descLabel->setWordWrap(true);
        layout->addWidget(descLabel);
    }
    return block;
}

void appendSettingRow(QVBoxLayout *cardLayout, QWidget *card, const QString &title,
                      const QString &description, QWidget *control, bool last = false)
{
    auto *row = new QWidget(card);
    row->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(20, 14, 20, 14);
    rowLayout->setSpacing(16);
    rowLayout->addWidget(makeTextBlock(title, description, row), 1);
    if (control) {
        control->setParent(row);
        rowLayout->addWidget(control, 0, Qt::AlignVCenter);
    }
    cardLayout->addWidget(row);
    if (!last)
        cardLayout->addWidget(makeSeparator(card));
}

QKeySequenceEdit *makeShortcutEdit(const QString &objectName)
{
    auto *edit = new QKeySequenceEdit;
    edit->setObjectName(objectName);
    edit->setMaximumSequenceLength(1);
    edit->setFixedWidth(210);
    edit->setMinimumHeight(34);
    edit->setStyleSheet(kShortcutStyle);
    QPalette palette = edit->palette();
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#262626")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#EDEDED")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#3A3A3A")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#FFFFFF")));
    edit->setPalette(palette);
    return edit;
}

QWidget *makePage(QWidget *parent, const QString &title, QVBoxLayout **layoutOut)
{
    auto *page = new QWidget(parent);
    page->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(34, 26, 30, 28);
    layout->setSpacing(12);
    layout->addWidget(pageTitle(title, page));
    layout->addSpacing(4);
    *layoutOut = layout;
    return page;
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
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(QStringLiteral("功能中心"));
    resize(920, 640);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                              Theme::ShadowMargin, Theme::ShadowMargin);

    auto *card = new QWidget(this);
    card->setObjectName(QStringLiteral("featureCard"));
    card->setStyleSheet(QStringLiteral(
        "QWidget#featureCard { background: #181818; border-radius: 16px; }"));
    auto *cardLayout = new QHBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    m_stack = new QStackedWidget(card);
    m_stack->setObjectName(QStringLiteral("featurePages"));
    m_stack->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; }"));
    m_stack->addWidget(buildActionsPage());
    m_stack->addWidget(buildLibraryPage());
    m_stack->addWidget(buildTransferPage());
    m_stack->addWidget(buildGeneralPage());
    m_stack->addWidget(buildShortcutsPage());
    m_stack->addWidget(buildDataPage());
    m_stack->addWidget(buildAiPage());
    m_stack->addWidget(buildCloudPage());
    m_stack->addWidget(buildUpdatePage());

    auto *sidebar = new QWidget(card);
    sidebar->setObjectName(QStringLiteral("featureSidebar"));
    sidebar->setFixedWidth(226);
    sidebar->setStyleSheet(QStringLiteral(
        "QWidget#featureSidebar { background: #121212; border-top-left-radius: 16px; "
        "border-bottom-left-radius: 16px; }"));
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(16, 18, 16, 16);
    sidebarLayout->setSpacing(4);

    auto *header = new PrefsHeader(sidebar);
    header->setFixedHeight(42);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(6, 0, 0, 0);
    headerLayout->setSpacing(6);
    auto *title = new QLabel(QStringLiteral("功能中心"), header);
    title->setStyleSheet(QStringLiteral("color: #FFFFFF; font-size: 16px; font-weight: 700;"));
    headerLayout->addWidget(title);
    headerLayout->addStretch(1);
    auto *closeButton = new QPushButton(header);
    closeButton->setObjectName(QStringLiteral("featureCloseButton"));
    closeButton->setFixedSize(28, 28);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setIcon(IconFactory::make(IconType::Close,
                                           QColor(QStringLiteral("#A0A0A0")), 16));
    closeButton->setIconSize(QSize(16, 16));
    closeButton->setToolTip(QStringLiteral("关闭"));
    closeButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; border-radius: 14px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.10); }"));
    connect(closeButton, &QPushButton::clicked, this, &QWidget::hide);
    headerLayout->addWidget(closeButton);
    sidebarLayout->addWidget(header);
    sidebarLayout->addSpacing(12);

    struct NavEntry {
        const char *text;
        IconType icon;
    };
    const NavEntry entries[] = {
        {"便签与操作", IconType::Plus},
        {"便签库", IconType::Folder},
        {"导入与导出", IconType::Markdown},
        {"通用", IconType::Settings},
        {"快捷键", IconType::Keyboard},
        {"数据", IconType::Database},
        {"AI 与记忆", IconType::Sparkles},
        {"云同步", IconType::Cloud},
        {"软件更新", IconType::Refresh},
    };
    auto *group = new QButtonGroup(this);
    group->setExclusive(true);
    int index = 0;
    for (const NavEntry &entry : entries) {
        auto *button = new QPushButton(QString::fromUtf8(entry.text), sidebar);
        button->setObjectName(QStringLiteral("featureNavButton%1").arg(index));
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setIcon(IconFactory::make(entry.icon, QColor(QStringLiteral("#B8B8B8")), 18));
        button->setIconSize(QSize(18, 18));
        button->setStyleSheet(QStringLiteral(
            "QPushButton { text-align: left; border: none; background: transparent; "
            "color: #9C9C9C; padding: 9px 12px; border-radius: 8px; font-size: 13px; }"
            "QPushButton:hover { background: rgba(255,255,255,0.06); color: #D6D6D6; }"
            "QPushButton:checked { background: rgba(255,255,255,0.10); color: #FFFFFF; "
            "font-weight: 600; }"));
        group->addButton(button, index);
        sidebarLayout->addWidget(button);
        const int pageIndex = index;
        connect(button, &QPushButton::clicked, this,
                [this, pageIndex] { m_stack->setCurrentIndex(pageIndex); });
        ++index;
    }
    if (QAbstractButton *first = group->button(0))
        first->setChecked(true);

    sidebarLayout->addStretch(1);
    sidebarLayout->addWidget(makeSeparator(sidebar));
    sidebarLayout->addSpacing(10);
    auto *footer = new QWidget(sidebar);
    footer->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(6, 0, 0, 0);
    footerLayout->setSpacing(8);
    auto *appInfo = new QWidget(footer);
    appInfo->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *appInfoLayout = new QVBoxLayout(appInfo);
    appInfoLayout->setContentsMargins(0, 0, 0, 0);
    appInfoLayout->setSpacing(1);
    auto *appName = new QLabel(QStringLiteral("DNote"), appInfo);
    appName->setStyleSheet(QStringLiteral("color: #F2F2F2; font-size: 13px; font-weight: 600;"));
    auto *appVersion = new QLabel(QStringLiteral(DNOTE_VERSION), appInfo);
    appVersion->setStyleSheet(QStringLiteral("color: #868686; font-size: 11px;"));
    appInfoLayout->addWidget(appName);
    appInfoLayout->addWidget(appVersion);
    footerLayout->addWidget(appInfo, 1);
    auto *quitButton = new QPushButton(footer);
    quitButton->setObjectName(QStringLiteral("quitButton"));
    quitButton->setFixedSize(32, 32);
    quitButton->setCursor(Qt::PointingHandCursor);
    quitButton->setIcon(IconFactory::make(IconType::Power,
                                          QColor(QStringLiteral("#B8B8B8")), 18));
    quitButton->setIconSize(QSize(18, 18));
    quitButton->setToolTip(QStringLiteral("退出 DNote"));
    quitButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; border-radius: 8px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.10); }"));
    connect(quitButton, &QPushButton::clicked, this, &PreferencesWindow::quitRequested);
    footerLayout->addWidget(quitButton);
    sidebarLayout->addWidget(footer);

    auto *scroll = new QScrollArea(card);
    scroll->setObjectName(QStringLiteral("featureScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        "QScrollBar:vertical { width: 8px; background: transparent; margin: 4px 2px; }"
        "QScrollBar::handle:vertical { background: rgba(255,255,255,0.18); min-height: 30px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"));
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    scroll->setWidget(m_stack);

    cardLayout->addWidget(sidebar);
    cardLayout->addWidget(scroll, 1);
    outer->addWidget(card);

    auto *escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escapeShortcut->setContext(Qt::WindowShortcut);
    connect(escapeShortcut, &QShortcut::activated, this, &QWidget::hide);

    setDefaultFontFamily(QString());
    setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    setFeatureCenterShortcut(QKeySequence(QStringLiteral("Alt+6")));
    setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                   QKeySequence(QStringLiteral("Alt+5")));
    setMemoryEnabled(true);
    setCloudSessionState(QString(), QString(), false,
                         QStringLiteral("登录后可将便签、记忆和图片保存到云端；密码不会保存。"));
    setUpdateCurrentVersion(QStringLiteral(DNOTE_VERSION));
    setUpdateAutoCheck(true);
    setUpdateStatusMessage(QStringLiteral("尚未检查更新。"));
    setUpdateReleaseNotes(QString());
    setUpdateAvailable(false, true);
    setUpdateInstallReady(false);
    setUpdateBusy(false, false, false);
}

QWidget *PreferencesWindow::buildActionsPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("便签与操作"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("常用操作"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    auto addActionRow = [card, cardLayout](const QString &title, const QString &description,
                                           const QString &buttonText, const QString &objectName,
                                           const QString &tooltip, bool last = false) {
        auto *button = actionButton(buttonText, objectName, tooltip);
        appendSettingRow(cardLayout, card, title, description, button, last);
        return button;
    };

    QPushButton *newButton = addActionRow(
        QStringLiteral("新建便签"), QStringLiteral("选择位置后创建一个新的桌面便签。"),
        QStringLiteral("新建"), QStringLiteral("actionNewNoteButton"),
        QStringLiteral("新建便签"));
    QPushButton *showAllButton = addActionRow(
        QStringLiteral("显示所有便签"), QStringLiteral("显示桌面上的全部便签和便签库窗口。"),
        QStringLiteral("显示"), QStringLiteral("actionShowAllButton"),
        QStringLiteral("显示所有便签"));
    QPushButton *hideAllButton = addActionRow(
        QStringLiteral("隐藏所有便签"), QStringLiteral("隐藏桌面上的全部便签。"),
        QStringLiteral("隐藏"), QStringLiteral("actionHideAllButton"),
        QStringLiteral("隐藏所有便签"));
    QPushButton *libraryButton = addActionRow(
        QStringLiteral("便签库"), QStringLiteral("浏览已归档的便签，按分类查看和管理。"),
        QStringLiteral("打开便签库"), QStringLiteral("actionLibraryButton"),
        QStringLiteral("打开便签库"));
    QPushButton *recallButton = addActionRow(
        QStringLiteral("回忆便签"),
        QStringLiteral("用自然语言提问，从便签记忆中查找并打开相关便签。"),
        QStringLiteral("打开回忆"), QStringLiteral("actionRecallButton"),
        QStringLiteral("打开回忆便签"), true);

    connect(newButton, &QPushButton::clicked, this, &PreferencesWindow::newNoteRequested);
    connect(showAllButton, &QPushButton::clicked, this, &PreferencesWindow::showAllRequested);
    connect(hideAllButton, &QPushButton::clicked, this, &PreferencesWindow::hideAllRequested);
    connect(libraryButton, &QPushButton::clicked, this, &PreferencesWindow::libraryRequested);
    connect(recallButton, &QPushButton::clicked, this, &PreferencesWindow::recallRequested);

    layout->addWidget(card);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildLibraryPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("便签库"), &layout);
    m_libraryWindow = new LibraryWindow(page, true);
    m_libraryWindow->setObjectName(QStringLiteral("embeddedLibrary"));
    connect(m_libraryWindow, &LibraryWindow::viewRequested, this,
            &PreferencesWindow::libraryViewRequested);
    connect(m_libraryWindow, &LibraryWindow::deleteRequested, this,
            &PreferencesWindow::libraryDeleteRequested);
    layout->addWidget(m_libraryWindow, 1);
    return page;
}

QWidget *PreferencesWindow::buildTransferPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("导入与导出"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("Markdown 转换"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    auto *importButton = actionButton(QStringLiteral("选择文件"),
                                      QStringLiteral("actionImportMarkdownButton"));
    appendSettingRow(cardLayout, card, QStringLiteral("导入 Markdown"),
                     QStringLiteral("选择一个或多个 .md 文件，导入为桌面便签。"),
                     importButton);
    auto *importFolderButton = actionButton(QStringLiteral("选择文件夹"),
                                            QStringLiteral("actionImportFolderButton"));
    appendSettingRow(cardLayout, card, QStringLiteral("导入文件夹到便签库"),
                     QStringLiteral("把文件夹及其子文件夹内的 Markdown 批量导入便签库。"),
                     importFolderButton);
    auto *exportButton = actionButton(QStringLiteral("导出"),
                                      QStringLiteral("actionExportMarkdownButton"));
    appendSettingRow(cardLayout, card, QStringLiteral("导出 Markdown"),
                     QStringLiteral("选择要导出的便签和目标文件夹，保存为 Markdown。"),
                     exportButton, true);

    connect(importButton, &QPushButton::clicked, this,
            &PreferencesWindow::importMarkdownRequested);
    connect(importFolderButton, &QPushButton::clicked, this,
            &PreferencesWindow::importLibraryFolderRequested);
    connect(exportButton, &QPushButton::clicked, this,
            &PreferencesWindow::exportMarkdownRequested);

    layout->addWidget(card);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildGeneralPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("通用"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("外观与行为"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    auto *fontControls = new QWidget(card);
    fontControls->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *fontControlsLayout = new QHBoxLayout(fontControls);
    fontControlsLayout->setContentsMargins(0, 0, 0, 0);
    fontControlsLayout->setSpacing(8);
    m_resetFontButton = new QPushButton(QStringLiteral("恢复内置字体"), fontControls);
    m_resetFontButton->setCursor(Qt::PointingHandCursor);
    m_resetFontButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #9A9A9A; "
        "padding: 5px 6px; }"
        "QPushButton:hover { color: #EDEDED; }"));
    fontControlsLayout->addWidget(m_resetFontButton);
    m_defaultFontButton = new QPushButton(fontControls);
    m_defaultFontButton->setObjectName(QStringLiteral("defaultFontButton"));
    m_defaultFontButton->setCursor(Qt::PointingHandCursor);
    m_defaultFontButton->setMinimumWidth(190);
    m_defaultFontButton->setStyleSheet(kButtonStyle);
    fontControlsLayout->addWidget(m_defaultFontButton);

    connect(m_resetFontButton, &QPushButton::clicked, this, [this] {
        setDefaultFontFamily(QString());
        emit defaultFontFamilyChanged(QString());
    });
    connect(m_defaultFontButton, &QPushButton::clicked, this, [this] {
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
    });

    appendSettingRow(cardLayout, card, QStringLiteral("默认正文字体"),
                     QStringLiteral("未单独设置字体的便签都会使用这个字体；"
                                    "默认使用内置的 JetBrains Mono。"),
                     fontControls);

    m_dockCheckbox = new QCheckBox(card);
    m_dockCheckbox->setObjectName(QStringLiteral("dockAtEdgesCheckbox"));
    m_dockCheckbox->setCursor(Qt::PointingHandCursor);
    m_dockCheckbox->setStyleSheet(kCheckStyle);
    connect(m_dockCheckbox, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!m_updating)
            emit dockAtEdgesChanged(enabled);
    });
    appendSettingRow(cardLayout, card, QStringLiteral("拖到屏幕边缘时收纳便签"),
                     QStringLiteral("把便签拖到屏幕左侧、右侧或顶部，便签会收纳成边缘标签；"
                                    "点击标签即可展开。"),
                     m_dockCheckbox, true);

    layout->addWidget(card);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildDataPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("数据"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("本地存储"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    auto *top = new QWidget(card);
    top->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(20, 14, 20, 14);
    topLayout->setSpacing(14);
    auto *icon = new QLabel(top);
    icon->setPixmap(IconFactory::make(IconType::Folder, QColor(QStringLiteral("#8FBF9F")), 28)
                        .pixmap(28, 28));
    icon->setFixedSize(44, 44);
    icon->setAlignment(Qt::AlignCenter);
    icon->setStyleSheet(QStringLiteral(
        "background: rgba(143,191,159,0.14); border-radius: 10px;"));
    topLayout->addWidget(icon, 0, Qt::AlignTop);
    topLayout->addWidget(
        makeTextBlock(QStringLiteral("数据保存在这台电脑"),
                      QStringLiteral("便签数据库保存在这台电脑；启用 AI 功能或便签记忆时，"
                                     "所选文本或便签正文会发送到 OpenCode 配置的 AI 提供方。"),
                      top),
        1);
    cardLayout->addWidget(top);
    cardLayout->addWidget(makeSeparator(card));

    auto *bottom = new QWidget(card);
    bottom->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *bottomLayout = new QHBoxLayout(bottom);
    bottomLayout->setContentsMargins(20, 14, 20, 14);
    bottomLayout->setSpacing(12);
    m_countsLabel = new QLabel(QStringLiteral("0 张使用中 · 0 张已入库"), bottom);
    m_countsLabel->setStyleSheet(kRowDescStyle);
    bottomLayout->addWidget(m_countsLabel, 1);
    auto *open = actionButton(QStringLiteral("在文件管理器中显示"),
                              QStringLiteral("openDataDirButton"));
    bottomLayout->addWidget(open);
    connect(open, &QPushButton::clicked, this, &PreferencesWindow::openDataDirRequested);
    cardLayout->addWidget(bottom);

    layout->addWidget(card);
    auto *note = new QLabel(
        QStringLiteral("数据文件由 DNote 管理，直接修改或移动可能导致内容无法读取。"), page);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: #7E7E7E; font-size: 10px;"));
    layout->addWidget(note);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildAiPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("AI 与记忆"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("OpenCode 模型"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    m_aiProviderCombo = new QComboBox(card);
    m_aiProviderCombo->setObjectName(QStringLiteral("aiProviderCombo"));
    m_aiProviderCombo->setCursor(Qt::PointingHandCursor);
    m_aiProviderCombo->setStyleSheet(kComboStyle);
    appendSettingRow(cardLayout, card, QStringLiteral("OpenCode 提供方"),
                     QStringLiteral("只读读取 OpenCode 配置中的 OpenAI 兼容提供方。"),
                     m_aiProviderCombo);

    m_aiModelCombo = new QComboBox(card);
    m_aiModelCombo->setObjectName(QStringLiteral("aiModelCombo"));
    m_aiModelCombo->setCursor(Qt::PointingHandCursor);
    m_aiModelCombo->setStyleSheet(kComboStyle);
    appendSettingRow(cardLayout, card, QStringLiteral("模型"),
                     QStringLiteral("切换后立即保存所选 provider/model。"),
                     m_aiModelCombo);

    auto *statusRow = new QWidget(card);
    statusRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *statusLayout = new QHBoxLayout(statusRow);
    statusLayout->setContentsMargins(20, 6, 20, 14);
    m_aiStatusLabel = new QLabel(
        QStringLiteral("只读读取 OpenCode 配置，API Key 不由 DNote 保存。"), statusRow);
    m_aiStatusLabel->setObjectName(QStringLiteral("aiStatusLabel"));
    m_aiStatusLabel->setWordWrap(true);
    m_aiStatusLabel->setStyleSheet(kRowDescStyle);
    statusLayout->addWidget(m_aiStatusLabel, 1);
    cardLayout->addWidget(statusRow);
    layout->addWidget(card);

    layout->addWidget(sectionTitle(QStringLiteral("划词快捷键（仅当前激活便签）"), page));
    auto *shortcutCard = makeSettingsCard(page);
    auto *shortcutLayout = new QVBoxLayout(shortcutCard);
    shortcutLayout->setContentsMargins(0, 4, 0, 4);
    shortcutLayout->setSpacing(0);
    m_aiTranslateEdit = makeShortcutEdit(QStringLiteral("aiTranslateShortcutEdit"));
    appendSettingRow(shortcutLayout, shortcutCard, QStringLiteral("翻译选中文本"),
                     QStringLiteral("在当前激活的便签中触发翻译。"), m_aiTranslateEdit);
    m_aiExplainEdit = makeShortcutEdit(QStringLiteral("aiExplainShortcutEdit"));
    appendSettingRow(shortcutLayout, shortcutCard, QStringLiteral("翻译讲解选中文本"),
                     QStringLiteral("在当前激活的便签中触发讲解。"), m_aiExplainEdit, true);
    auto *hintRow = new QWidget(shortcutCard);
    hintRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *hintLayout = new QHBoxLayout(hintRow);
    hintLayout->setContentsMargins(20, 0, 20, 14);
    auto *hint = new QLabel(
        QStringLiteral("选中文本后按快捷键触发；快捷键只在当前激活的便签窗口生效。"
                       "API Key 实时从 OpenCode 配置读取，不写入 DNote 配置。"),
        hintRow);
    hint->setWordWrap(true);
    hint->setStyleSheet(kRowDescStyle);
    hintLayout->addWidget(hint, 1);
    shortcutLayout->addWidget(hintRow);
    layout->addWidget(shortcutCard);

    layout->addWidget(sectionTitle(QStringLiteral("便签记忆"), page));
    auto *memoryCard = makeSettingsCard(page);
    auto *memoryLayout = new QVBoxLayout(memoryCard);
    memoryLayout->setContentsMargins(0, 4, 0, 4);
    memoryLayout->setSpacing(0);

    m_memoryCheckbox = new QCheckBox(memoryCard);
    m_memoryCheckbox->setObjectName(QStringLiteral("memoryEnabledCheckbox"));
    m_memoryCheckbox->setCursor(Qt::PointingHandCursor);
    m_memoryCheckbox->setStyleSheet(kCheckStyle);
    appendSettingRow(memoryLayout, memoryCard, QStringLiteral("自动整理便签记忆"),
                     QStringLiteral("Ctrl+S 或启动时静默抽取，正文会发送给所选 AI 模型。"),
                     m_memoryCheckbox);

    auto *memoryRow = new QWidget(memoryCard);
    memoryRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *memoryRowLayout = new QHBoxLayout(memoryRow);
    memoryRowLayout->setContentsMargins(20, 10, 20, 14);
    memoryRowLayout->setSpacing(12);
    m_memoryStatusLabel = new QLabel(QStringLiteral("已整理 0 篇 · 待整理 0 篇"), memoryRow);
    m_memoryStatusLabel->setObjectName(QStringLiteral("memoryStatusLabel"));
    m_memoryStatusLabel->setWordWrap(true);
    m_memoryStatusLabel->setStyleSheet(kRowDescStyle);
    memoryRowLayout->addWidget(m_memoryStatusLabel, 1);
    m_organizeMemoryButton = actionButton(QStringLiteral("立即整理"),
                                          QStringLiteral("organizeMemoryButton"));
    memoryRowLayout->addWidget(m_organizeMemoryButton);
    memoryLayout->addWidget(memoryRow);

    connect(m_aiProviderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                if (m_updating)
                    return;
                const QString providerId = m_aiProviderCombo->currentData().toString();
                m_updating = true;
                populateAiModels(providerId, QString());
                m_updating = false;
                emitAiSelection();
            });
    connect(m_aiModelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                if (!m_updating)
                    emitAiSelection();
            });
    connect(m_aiTranslateEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitAiShortcuts);
    connect(m_aiExplainEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitAiShortcuts);
    connect(m_memoryCheckbox, &QCheckBox::toggled, this, [this](bool enabled) {
        if (m_organizeMemoryButton)
            m_organizeMemoryButton->setEnabled(enabled);
        emit memoryEnabledChanged(enabled);
    });
    connect(m_organizeMemoryButton, &QPushButton::clicked, this,
            &PreferencesWindow::organizeMemoryRequested);
    layout->addWidget(memoryCard);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildShortcutsPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("快捷键"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("全局快捷键"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    m_newEdit = makeShortcutEdit(QStringLiteral("newShortcutEdit"));
    appendSettingRow(cardLayout, card, QStringLiteral("新建便签"),
                     QStringLiteral("在任何应用中快速创建便签。"), m_newEdit);
    m_showAllEdit = makeShortcutEdit(QStringLiteral("showAllShortcutEdit"));
    appendSettingRow(cardLayout, card, QStringLiteral("显示所有便签"),
                     QStringLiteral("显示桌面上的所有便签。"), m_showAllEdit);
    m_hideAllEdit = makeShortcutEdit(QStringLiteral("hideAllShortcutEdit"));
    appendSettingRow(cardLayout, card, QStringLiteral("隐藏所有便签"),
                     QStringLiteral("隐藏桌面上的所有便签。"), m_hideAllEdit);
    m_recallEdit = makeShortcutEdit(QStringLiteral("recallShortcutEdit"));
    appendSettingRow(cardLayout, card, QStringLiteral("回忆便签"),
                     QStringLiteral("打开回忆便签窗口。"), m_recallEdit);
    m_featureCenterEdit = makeShortcutEdit(QStringLiteral("featureCenterShortcutEdit"));
    appendSettingRow(cardLayout, card, QStringLiteral("功能中心"),
                     QStringLiteral("快速唤醒功能中心窗口。"), m_featureCenterEdit, true);

    connect(m_newEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitShortcuts);
    connect(m_showAllEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitShortcuts);
    connect(m_hideAllEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitShortcuts);
    connect(m_recallEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitRecallShortcut);
    connect(m_featureCenterEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitFeatureCenterShortcut);

    layout->addWidget(card);

    auto *bottom = new QHBoxLayout;
    bottom->addStretch(1);
    auto *restore = new QPushButton(QStringLiteral("恢复默认"), page);
    restore->setCursor(Qt::PointingHandCursor);
    restore->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #9A9A9A; "
        "padding: 6px 10px; }"
        "QPushButton:hover { color: #EDEDED; }"));
    connect(restore, &QPushButton::clicked, this, [this] {
        setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                     QKeySequence(QStringLiteral("Alt+2")),
                     QKeySequence(QStringLiteral("Alt+3")));
        setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
        setFeatureCenterShortcut(QKeySequence(QStringLiteral("Alt+6")));
        emit restoreDefaultsRequested();
    });
    bottom->addWidget(restore);
    layout->addSpacing(2);
    layout->addLayout(bottom);
    layout->addStretch(1);
    return page;
}

QWidget *PreferencesWindow::buildCloudPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("云同步"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("NoteServer 账号"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    auto makeEdit = [](const QString &objectName, const QString &placeholder) {
        auto *edit = new QLineEdit;
        edit->setObjectName(objectName);
        edit->setStyleSheet(kInputStyle);
        edit->setPlaceholderText(placeholder);
        edit->setMinimumWidth(280);
        return edit;
    };
    m_cloudServerEdit = makeEdit(QStringLiteral("cloudServerEdit"),
                                 QStringLiteral("https://8.141.113.19"));
    m_cloudServerEdit->setText(QStringLiteral("https://8.141.113.19"));
    appendSettingRow(cardLayout, card, QStringLiteral("服务器"),
                     QStringLiteral("登录后可将便签、记忆和图片保存到自己的 NoteServer；"
                                    "密码只用于本次登录/注册，不会写入配置。"),
                     m_cloudServerEdit);
    m_cloudUserEdit = makeEdit(QStringLiteral("cloudUserEdit"),
                               QStringLiteral("3–32 位小写字母、数字或 _ . -"));
    appendSettingRow(cardLayout, card, QStringLiteral("账号"), QString(), m_cloudUserEdit);
    m_cloudPasswordEdit = makeEdit(QStringLiteral("cloudPasswordEdit"),
                                   QStringLiteral("至少 8 位，只用于登录/注册，不会保存"));
    m_cloudPasswordEdit->setEchoMode(QLineEdit::Password);
    appendSettingRow(cardLayout, card, QStringLiteral("密码"), QString(),
                     m_cloudPasswordEdit);

    auto *authRow = new QWidget(card);
    authRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *authLayout = new QHBoxLayout(authRow);
    authLayout->setContentsMargins(20, 12, 20, 8);
    authLayout->setSpacing(8);
    m_cloudLoginButton = actionButton(QStringLiteral("登录"),
                                      QStringLiteral("cloudLoginButton"));
    m_cloudRegisterButton = actionButton(QStringLiteral("注册并登录"),
                                         QStringLiteral("cloudRegisterButton"));
    m_cloudLogoutButton = actionButton(QStringLiteral("退出登录"),
                                       QStringLiteral("cloudLogoutButton"));
    authLayout->addWidget(m_cloudLoginButton);
    authLayout->addWidget(m_cloudRegisterButton);
    authLayout->addWidget(m_cloudLogoutButton);
    authLayout->addStretch(1);
    cardLayout->addWidget(authRow);

    auto *statusRow = new QWidget(card);
    statusRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *statusLayout = new QHBoxLayout(statusRow);
    statusLayout->setContentsMargins(20, 0, 20, 10);
    m_cloudStatusLabel = new QLabel(statusRow);
    m_cloudStatusLabel->setObjectName(QStringLiteral("cloudStatusLabel"));
    m_cloudStatusLabel->setWordWrap(true);
    m_cloudStatusLabel->setStyleSheet(kRowDescStyle);
    statusLayout->addWidget(m_cloudStatusLabel, 1);
    cardLayout->addWidget(statusRow);
    cardLayout->addWidget(makeSeparator(card));

    auto *syncRow = new QWidget(card);
    syncRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *syncLayout = new QHBoxLayout(syncRow);
    syncLayout->setContentsMargins(20, 12, 20, 8);
    syncLayout->setSpacing(8);
    m_cloudUploadButton = actionButton(QStringLiteral("上传到云端"),
                                       QStringLiteral("cloudUploadButton"));
    m_cloudRestoreButton = actionButton(QStringLiteral("从云端恢复"),
                                        QStringLiteral("cloudRestoreButton"));
    m_cloudCancelButton = actionButton(QStringLiteral("取消"),
                                       QStringLiteral("cloudCancelButton"));
    syncLayout->addWidget(m_cloudUploadButton);
    syncLayout->addWidget(m_cloudRestoreButton);
    syncLayout->addWidget(m_cloudCancelButton);
    syncLayout->addStretch(1);
    cardLayout->addWidget(syncRow);

    auto *hintRow = new QWidget(card);
    hintRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *hintLayout = new QHBoxLayout(hintRow);
    hintLayout->setContentsMargins(20, 0, 20, 14);
    auto *hint = new QLabel(
        QStringLiteral("上传前会先检查云端版本，若云端已有新版本会询问是否覆盖；"
                       "恢复会用云端快照替换本地便签、记忆和图片，当前数据会先备份到 "
                       "backup/cloud-restore-*。"),
        hintRow);
    hint->setWordWrap(true);
    hint->setStyleSheet(kRowDescStyle);
    hintLayout->addWidget(hint, 1);
    cardLayout->addWidget(hintRow);
    layout->addWidget(card);
    layout->addStretch(1);

    connect(m_cloudLoginButton, &QPushButton::clicked, this, [this] {
        if (!m_cloudBusy) {
            emit cloudLoginRequested(m_cloudServerEdit->text().trimmed(),
                                     m_cloudUserEdit->text().trimmed(),
                                     m_cloudPasswordEdit->text());
        }
    });
    connect(m_cloudRegisterButton, &QPushButton::clicked, this, [this] {
        if (!m_cloudBusy) {
            emit cloudRegisterRequested(m_cloudServerEdit->text().trimmed(),
                                        m_cloudUserEdit->text().trimmed(),
                                        m_cloudPasswordEdit->text());
        }
    });
    connect(m_cloudLogoutButton, &QPushButton::clicked, this,
            &PreferencesWindow::cloudLogoutRequested);
    connect(m_cloudUploadButton, &QPushButton::clicked, this,
            &PreferencesWindow::cloudUploadRequested);
    connect(m_cloudRestoreButton, &QPushButton::clicked, this,
            &PreferencesWindow::cloudRestoreRequested);
    connect(m_cloudCancelButton, &QPushButton::clicked, this,
            &PreferencesWindow::cloudCancelRequested);
    updateCloudActionState();
    return page;
}

QWidget *PreferencesWindow::buildUpdatePage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = makePage(nullptr, QStringLiteral("软件更新"), &layout);
    layout->addWidget(sectionTitle(QStringLiteral("版本与更新"), page));

    auto *card = makeSettingsCard(page);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 4, 0, 4);
    cardLayout->setSpacing(0);

    auto *versionRow = new QWidget(card);
    versionRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *versionLayout = new QHBoxLayout(versionRow);
    versionLayout->setContentsMargins(20, 14, 20, 14);
    versionLayout->setSpacing(16);
    auto *versionText = new QWidget(versionRow);
    versionText->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *versionTextLayout = new QVBoxLayout(versionText);
    versionTextLayout->setContentsMargins(0, 0, 0, 0);
    versionTextLayout->setSpacing(3);
    m_updateCurrentLabel = new QLabel(
        QStringLiteral("当前版本 %1").arg(QStringLiteral(DNOTE_VERSION)), versionText);
    m_updateCurrentLabel->setObjectName(QStringLiteral("updateCurrentVersionLabel"));
    m_updateCurrentLabel->setStyleSheet(kRowTitleStyle);
    versionTextLayout->addWidget(m_updateCurrentLabel);
    auto *versionDesc = new QLabel(
        QStringLiteral("从 NoteServer 检查新版本；下载后校验 SHA-256，确认后再安装并重启。"),
        versionText);
    versionDesc->setWordWrap(true);
    versionDesc->setStyleSheet(kRowDescStyle);
    versionTextLayout->addWidget(versionDesc);
    versionLayout->addWidget(versionText, 1);
    m_updateCheckButton = actionButton(QStringLiteral("检查更新"),
                                       QStringLiteral("updateCheckButton"));
    versionLayout->addWidget(m_updateCheckButton, 0, Qt::AlignVCenter);
    cardLayout->addWidget(versionRow);
    cardLayout->addWidget(makeSeparator(card));

    m_updateAutoCheck = new QCheckBox(card);
    m_updateAutoCheck->setObjectName(QStringLiteral("updateAutoCheckCheckbox"));
    m_updateAutoCheck->setCursor(Qt::PointingHandCursor);
    m_updateAutoCheck->setStyleSheet(kCheckStyle);
    appendSettingRow(cardLayout, card, QStringLiteral("自动检查更新"),
                     QStringLiteral("启动后后台静默检查；发现新版本只在功能中心提示，"
                                    "不会自动下载或安装。"),
                     m_updateAutoCheck, true);
    cardLayout->addWidget(makeSeparator(card));

    auto *statusRow = new QWidget(card);
    statusRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *statusLayout = new QHBoxLayout(statusRow);
    statusLayout->setContentsMargins(20, 12, 20, 10);
    m_updateStatusLabel = new QLabel(statusRow);
    m_updateStatusLabel->setObjectName(QStringLiteral("updateStatusLabel"));
    m_updateStatusLabel->setWordWrap(true);
    m_updateStatusLabel->setStyleSheet(kRowDescStyle);
    statusLayout->addWidget(m_updateStatusLabel, 1);
    cardLayout->addWidget(statusRow);

    auto *progressRow = new QWidget(card);
    progressRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *progressLayout = new QHBoxLayout(progressRow);
    progressLayout->setContentsMargins(20, 0, 20, 10);
    m_updateProgress = new QProgressBar(progressRow);
    m_updateProgress->setObjectName(QStringLiteral("updateProgressBar"));
    m_updateProgress->setRange(0, 100);
    m_updateProgress->setValue(0);
    m_updateProgress->setFixedHeight(16);
    m_updateProgress->setStyleSheet(QStringLiteral(
        "QProgressBar { border: none; background: #2A2A2A; border-radius: 4px; "
        "color: #DDDDDD; font-size: 10px; text-align: center; }"
        "QProgressBar::chunk { background: #8FBF9F; border-radius: 4px; }"));
    progressLayout->addWidget(m_updateProgress, 1);
    m_updateProgress->setVisible(false);
    cardLayout->addWidget(progressRow);

    auto *notesRow = new QWidget(card);
    notesRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *notesLayout = new QHBoxLayout(notesRow);
    notesLayout->setContentsMargins(20, 0, 20, 10);
    m_updateNotesLabel = new QLabel(notesRow);
    m_updateNotesLabel->setObjectName(QStringLiteral("updateNotesLabel"));
    m_updateNotesLabel->setWordWrap(true);
    m_updateNotesLabel->setTextFormat(Qt::PlainText);
    m_updateNotesLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_updateNotesLabel->setStyleSheet(QStringLiteral("color: #B8B8B8; font-size: 12px;"));
    notesLayout->addWidget(m_updateNotesLabel, 1);
    m_updateNotesLabel->setVisible(false);
    cardLayout->addWidget(notesRow);

    auto *hintRow = new QWidget(card);
    hintRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *hintLayout = new QHBoxLayout(hintRow);
    hintLayout->setContentsMargins(20, 0, 20, 10);
    m_updateInstallHintLabel = new QLabel(hintRow);
    m_updateInstallHintLabel->setObjectName(QStringLiteral("updateInstallHintLabel"));
    m_updateInstallHintLabel->setWordWrap(true);
    m_updateInstallHintLabel->setStyleSheet(QStringLiteral("color: #D9A45B; font-size: 11px;"));
    hintLayout->addWidget(m_updateInstallHintLabel, 1);
    m_updateInstallHintLabel->setVisible(false);
    cardLayout->addWidget(hintRow);

    auto *actionRow = new QWidget(card);
    actionRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *actionLayout = new QHBoxLayout(actionRow);
    actionLayout->setContentsMargins(20, 2, 20, 8);
    actionLayout->setSpacing(8);
    m_updateDownloadButton = actionButton(QStringLiteral("下载并安装"),
                                          QStringLiteral("updateDownloadButton"));
    m_updateCancelButton = actionButton(QStringLiteral("取消下载"),
                                        QStringLiteral("updateCancelButton"));
    m_updateInstallButton = actionButton(QStringLiteral("安装并重启"),
                                         QStringLiteral("updateInstallButton"));
    m_updateSkipButton = actionButton(QStringLiteral("跳过此版本"),
                                      QStringLiteral("updateSkipButton"));
    actionLayout->addWidget(m_updateDownloadButton);
    actionLayout->addWidget(m_updateCancelButton);
    actionLayout->addWidget(m_updateInstallButton);
    actionLayout->addWidget(m_updateSkipButton);
    actionLayout->addStretch(1);
    cardLayout->addWidget(actionRow);
    cardLayout->addWidget(makeSeparator(card));

    auto *footerRow = new QWidget(card);
    footerRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *footerLayout = new QHBoxLayout(footerRow);
    footerLayout->setContentsMargins(20, 10, 20, 14);
    auto *footerHint = new QLabel(
        QStringLiteral("更新包下载到系统临时目录并校验完整性与 SHA-256；"
                       "安装时会退出当前 DNote 并在完成后重启。"),
        footerRow);
    footerHint->setWordWrap(true);
    footerHint->setStyleSheet(kRowDescStyle);
    footerLayout->addWidget(footerHint, 1);
    cardLayout->addWidget(footerRow);

    layout->addWidget(card);
    layout->addStretch(1);

    connect(m_updateCheckButton, &QPushButton::clicked, this,
            &PreferencesWindow::checkUpdateRequested);
    connect(m_updateDownloadButton, &QPushButton::clicked, this,
            &PreferencesWindow::downloadUpdateRequested);
    connect(m_updateCancelButton, &QPushButton::clicked, this,
            &PreferencesWindow::cancelUpdateDownloadRequested);
    connect(m_updateInstallButton, &QPushButton::clicked, this,
            &PreferencesWindow::installUpdateRequested);
    connect(m_updateSkipButton, &QPushButton::clicked, this,
            &PreferencesWindow::skipUpdateVersionRequested);
    connect(m_updateAutoCheck, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!m_updating)
            emit updateAutoCheckChanged(enabled);
    });

    updateUpdateActionState();
    return page;
}

void PreferencesWindow::updateUpdateActionState()
{
    if (!m_updateCheckButton)
        return;
    const bool idle = !m_updateChecking && !m_updateDownloading && !m_updateInstalling;
    m_updateCheckButton->setEnabled(idle);
    if (m_updateAutoCheck)
        m_updateAutoCheck->setEnabled(!m_updateInstalling);
    if (m_updateProgress)
        m_updateProgress->setVisible(m_updateDownloading);

    const bool showAvailable = m_updateAvailable && !m_updateInstalling;
    if (m_updateDownloadButton) {
        const bool show = showAvailable && !m_updateDownloading && !m_updateInstallReady;
        m_updateDownloadButton->setVisible(show);
        m_updateDownloadButton->setEnabled(show);
    }
    if (m_updateCancelButton) {
        m_updateCancelButton->setVisible(m_updateDownloading);
        m_updateCancelButton->setEnabled(m_updateDownloading);
    }
    if (m_updateInstallButton) {
        const bool show = showAvailable && m_updateInstallReady && !m_updateDownloading;
        m_updateInstallButton->setVisible(show);
        m_updateInstallButton->setEnabled(show && m_updateCanInstall);
        m_updateInstallButton->setToolTip(m_updateCanInstall ? QString()
                                                             : m_updateInstallReason);
    }
    if (m_updateSkipButton) {
        const bool show = showAvailable && !m_updateDownloading && !m_updateInstallReady;
        m_updateSkipButton->setVisible(show);
        m_updateSkipButton->setEnabled(show);
    }
    if (m_updateInstallHintLabel) {
        const bool show = showAvailable && !m_updateCanInstall
            && !m_updateInstallReason.isEmpty();
        m_updateInstallHintLabel->setText(m_updateInstallReason);
        m_updateInstallHintLabel->setVisible(show);
    }
}

void PreferencesWindow::updateCloudActionState()
{
    if (!m_cloudLoginButton)
        return;
    const bool idle = !m_cloudBusy;
    if (m_cloudServerEdit)
        m_cloudServerEdit->setEnabled(idle);
    if (m_cloudUserEdit)
        m_cloudUserEdit->setEnabled(idle);
    if (m_cloudPasswordEdit)
        m_cloudPasswordEdit->setEnabled(idle);
    m_cloudLoginButton->setEnabled(idle);
    m_cloudRegisterButton->setEnabled(idle);
    m_cloudLogoutButton->setEnabled(idle && m_cloudLoggedIn);
    m_cloudUploadButton->setEnabled(idle && m_cloudLoggedIn);
    m_cloudRestoreButton->setEnabled(idle && m_cloudLoggedIn);
    m_cloudCancelButton->setEnabled(!idle && m_cloudCancelEnabled);
}

void PreferencesWindow::setCloudSessionState(const QString &serverUrl, const QString &username,
                                             bool loggedIn, const QString &statusMessage)
{
    if (m_cloudServerEdit && !serverUrl.isEmpty())
        m_cloudServerEdit->setText(serverUrl);
    if (m_cloudUserEdit && !username.isEmpty())
        m_cloudUserEdit->setText(username);
    m_cloudLoggedIn = loggedIn;
    updateCloudActionState();
    if (!statusMessage.isEmpty())
        setCloudStatusMessage(statusMessage);
}

void PreferencesWindow::setCloudStatusMessage(const QString &message)
{
    if (m_cloudStatusLabel)
        m_cloudStatusLabel->setText(message);
}

void PreferencesWindow::setCloudBusy(bool busy)
{
    m_cloudBusy = busy;
    if (busy)
        m_cloudCancelEnabled = true;
    updateCloudActionState();
}

void PreferencesWindow::setCloudCancelEnabled(bool enabled)
{
    m_cloudCancelEnabled = enabled;
    updateCloudActionState();
}

void PreferencesWindow::clearCloudPassword()
{
    if (m_cloudPasswordEdit)
        m_cloudPasswordEdit->clear();
}

void PreferencesWindow::setUpdateAutoCheck(bool enabled)
{
    if (!m_updateAutoCheck)
        return;
    const QSignalBlocker blocker(m_updateAutoCheck);
    m_updateAutoCheck->setChecked(enabled);
}

void PreferencesWindow::setUpdateCurrentVersion(const QString &version)
{
    if (m_updateCurrentLabel)
        m_updateCurrentLabel->setText(QStringLiteral("当前版本 %1").arg(version));
}

void PreferencesWindow::setUpdateStatusMessage(const QString &message)
{
    if (m_updateStatusLabel)
        m_updateStatusLabel->setText(message);
}

void PreferencesWindow::setUpdateReleaseNotes(const QString &notes)
{
    if (!m_updateNotesLabel)
        return;
    const QString trimmed = notes.trimmed();
    m_updateNotesLabel->setText(trimmed);
    m_updateNotesLabel->setVisible(!trimmed.isEmpty());
}

void PreferencesWindow::setUpdateAvailable(bool available, bool canInstall,
                                           const QString &installBlockReason)
{
    m_updateAvailable = available;
    m_updateCanInstall = canInstall;
    m_updateInstallReason = installBlockReason;
    if (!available)
        m_updateInstallReady = false;
    updateUpdateActionState();
}

void PreferencesWindow::setUpdateInstallReady(bool ready)
{
    m_updateInstallReady = ready;
    updateUpdateActionState();
}

void PreferencesWindow::setUpdateBusy(bool checking, bool downloading, bool installing)
{
    m_updateChecking = checking;
    m_updateDownloading = downloading;
    m_updateInstalling = installing;
    updateUpdateActionState();
}

void PreferencesWindow::setUpdateDownloadProgress(qint64 received, qint64 total)
{
    if (!m_updateProgress)
        return;
    if (total > 0) {
        m_updateProgress->setRange(0, 100);
        const qint64 clamped = qBound<qint64>(0, received, total);
        m_updateProgress->setValue(static_cast<int>(clamped * 100 / total));
        m_updateProgress->setFormat(QStringLiteral("%p%"));
    } else {
        m_updateProgress->setRange(0, 0);
        m_updateProgress->setFormat(QString());
    }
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

void PreferencesWindow::setRecallShortcut(const QKeySequence &shortcut)
{
    m_updating = true;
    if (m_recallEdit)
        m_recallEdit->setKeySequence(shortcut);
    m_acceptedRecall = shortcut;
    m_updating = false;
}

void PreferencesWindow::setFeatureCenterShortcut(const QKeySequence &shortcut)
{
    m_updating = true;
    if (m_featureCenterEdit)
        m_featureCenterEdit->setKeySequence(shortcut);
    m_acceptedFeatureCenter = shortcut;
    m_updating = false;
}

void PreferencesWindow::setDataCounts(int active, int library)
{
    m_countsLabel->setText(QStringLiteral("%1 张使用中 · %2 张已入库").arg(active).arg(library));
}

void PreferencesWindow::setLibraryNotes(const QList<Note> &notes)
{
    if (m_libraryWindow)
        m_libraryWindow->setNotes(notes);
}

void PreferencesWindow::updateLibraryNote(const Note &note)
{
    if (m_libraryWindow)
        m_libraryWindow->updateNote(note);
}

void PreferencesWindow::showLibraryPage()
{
    if (!m_stack)
        return;
    m_stack->setCurrentIndex(1);
    if (auto *nav = findChild<QPushButton *>(QStringLiteral("featureNavButton1")))
        nav->setChecked(true);
}

void PreferencesWindow::setDockAtEdges(bool enabled)
{
    if (!m_dockCheckbox)
        return;
    QSignalBlocker blocker(m_dockCheckbox);
    m_dockCheckbox->setChecked(enabled);
}

void PreferencesWindow::setDefaultFontFamily(const QString &family)
{
    m_defaultFontFamily = family;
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
    const QList<QKeySequence> aiShortcuts{m_acceptedAiTranslate, m_acceptedAiExplain};
    const QList<QKeySequence> localShortcuts = reservedLocalShortcuts();
    if (!newShortcut.isEmpty()
        && (!hasRequiredShortcutModifier(newShortcut) || newShortcut == showAll
            || newShortcut == hideAll || newShortcut == m_acceptedRecall
            || newShortcut == m_acceptedFeatureCenter
            || aiShortcuts.contains(newShortcut) || localShortcuts.contains(newShortcut)))
        conflict = m_newEdit;
    else if (!showAll.isEmpty()
             && (!hasRequiredShortcutModifier(showAll) || showAll == hideAll
                 || showAll == m_acceptedRecall || showAll == m_acceptedFeatureCenter
                 || aiShortcuts.contains(showAll) || localShortcuts.contains(showAll)))
        conflict = m_showAllEdit;
    else if (!hideAll.isEmpty()
             && (!hasRequiredShortcutModifier(hideAll) || hideAll == m_acceptedRecall
                 || hideAll == m_acceptedFeatureCenter
                 || aiShortcuts.contains(hideAll) || localShortcuts.contains(hideAll)))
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

void PreferencesWindow::setAiShortcuts(const QKeySequence &translateShortcut,
                                       const QKeySequence &explainShortcut)
{
    m_updating = true;
    if (m_aiTranslateEdit)
        m_aiTranslateEdit->setKeySequence(translateShortcut);
    if (m_aiExplainEdit)
        m_aiExplainEdit->setKeySequence(explainShortcut);
    m_acceptedAiTranslate = translateShortcut;
    m_acceptedAiExplain = explainShortcut;
    m_updating = false;
}

void PreferencesWindow::setAiProviders(const QList<OpenCodeProvider> &providers,
                                       const QString &providerId, const QString &modelId,
                                       const QString &errorMessage)
{
    if (!m_aiProviderCombo || !m_aiModelCombo || !m_aiStatusLabel)
        return;
    m_updating = true;
    m_aiProviders = providers;
    // The UI only needs non-sensitive identifiers; never retain API keys there.
    for (OpenCodeProvider &provider : m_aiProviders)
        provider.apiKey.clear();
    m_aiProviderCombo->clear();
    for (const OpenCodeProvider &provider : providers) {
        const QString label = provider.displayName == provider.id
            ? provider.id
            : QStringLiteral("%1 (%2)").arg(provider.displayName, provider.id);
        m_aiProviderCombo->addItem(label, provider.id);
    }
    int providerIndex = m_aiProviderCombo->findData(providerId);
    if (providerIndex < 0 && m_aiProviderCombo->count() > 0)
        providerIndex = 0;
    if (providerIndex >= 0)
        m_aiProviderCombo->setCurrentIndex(providerIndex);
    const QString effectiveProvider = m_aiProviderCombo->currentData().toString();
    populateAiModels(effectiveProvider, modelId);
    m_aiProviderCombo->setEnabled(!providers.isEmpty());
    m_aiModelCombo->setEnabled(!providers.isEmpty() && m_aiModelCombo->count() > 0);
    if (!errorMessage.isEmpty()) {
        m_aiStatusLabel->setText(errorMessage);
    } else if (providers.isEmpty()) {
        m_aiStatusLabel->setText(
            QStringLiteral("未在 OpenCode 配置中找到可用的 OpenAI 兼容 provider。"));
    } else {
        m_aiStatusLabel->setText(
            QStringLiteral("只读读取 OpenCode 配置；切换后立即保存所选 provider/model，"
                           "Key 不由 DNote 保存。"));
    }
    m_updating = false;
}

void PreferencesWindow::setAiStatusMessage(const QString &message)
{
    if (m_aiStatusLabel)
        m_aiStatusLabel->setText(message);
}

void PreferencesWindow::setMemoryEnabled(bool enabled)
{
    if (m_memoryCheckbox) {
        const QSignalBlocker blocker(m_memoryCheckbox);
        m_memoryCheckbox->setChecked(enabled);
    }
    if (m_organizeMemoryButton)
        m_organizeMemoryButton->setEnabled(enabled);
}

void PreferencesWindow::setMemoryStatus(int extractedNotes, int pendingNotes,
                                        const QString &lastError, bool organizing)
{
    if (!m_memoryStatusLabel)
        return;
    if (organizing) {
        m_memoryStatusLabel->setText(QStringLiteral("正在整理..."));
        return;
    }
    QString text = QStringLiteral("已整理 %1 篇 · 待整理 %2 篇")
                       .arg(extractedNotes)
                       .arg(pendingNotes);
    if (!lastError.trimmed().isEmpty()) {
        QString error = lastError.simplified();
        if (error.size() > 120)
            error = error.left(120) + QStringLiteral("…");
        text += QStringLiteral("\n上次错误：%1").arg(error);
    }
    m_memoryStatusLabel->setText(text);
}

void PreferencesWindow::populateAiModels(const QString &providerId,
                                         const QString &preferredModel)
{
    if (!m_aiModelCombo)
        return;
    m_aiModelCombo->clear();
    for (const OpenCodeProvider &provider : m_aiProviders) {
        if (provider.id != providerId)
            continue;
        for (const QString &model : provider.models)
            m_aiModelCombo->addItem(model, model);
        break;
    }
    int modelIndex = m_aiModelCombo->findData(preferredModel);
    if (modelIndex < 0 && m_aiModelCombo->count() > 0)
        modelIndex = 0;
    if (modelIndex >= 0)
        m_aiModelCombo->setCurrentIndex(modelIndex);
}

void PreferencesWindow::emitAiSelection()
{
    if (m_updating)
        return;
    const QString provider = m_aiProviderCombo ? m_aiProviderCombo->currentData().toString() : QString();
    const QString model = m_aiModelCombo ? m_aiModelCombo->currentData().toString() : QString();
    if (!provider.isEmpty() && !model.isEmpty())
        emit aiSelectionChanged(provider, model);
}

void PreferencesWindow::emitAiShortcuts()
{
    if (m_updating || !m_aiTranslateEdit || !m_aiExplainEdit)
        return;
    const QKeySequence translate = m_aiTranslateEdit->keySequence();
    const QKeySequence explain = m_aiExplainEdit->keySequence();
    const QList<QKeySequence> globalShortcuts{m_acceptedNew, m_acceptedShowAll,
                                              m_acceptedHideAll, m_acceptedRecall,
                                              m_acceptedFeatureCenter};
    const QList<QKeySequence> localShortcuts = reservedLocalShortcuts();
    const bool translateConflict = !translate.isEmpty()
        && (!hasRequiredShortcutModifier(translate) || translate == explain
            || globalShortcuts.contains(translate) || localShortcuts.contains(translate));
    const bool explainConflict = !explain.isEmpty()
        && (!hasRequiredShortcutModifier(explain) || explain == translate
            || globalShortcuts.contains(explain) || localShortcuts.contains(explain));
    if (translateConflict || explainConflict) {
        QKeySequenceEdit *focus = translateConflict ? m_aiTranslateEdit : m_aiExplainEdit;
        m_updating = true;
        m_aiTranslateEdit->setKeySequence(m_acceptedAiTranslate);
        m_aiExplainEdit->setKeySequence(m_acceptedAiExplain);
        m_updating = false;
        QToolTip::showText(focus->mapToGlobal(QPoint(0, focus->height())),
                           shortcutRejectMessage(focus == m_aiTranslateEdit ? translate : explain),
                           focus);
        return;
    }
    m_acceptedAiTranslate = translate;
    m_acceptedAiExplain = explain;
    emit aiShortcutsChanged(translate, explain);
}

void PreferencesWindow::emitRecallShortcut()
{
    if (m_updating || !m_recallEdit)
        return;
    const QKeySequence recall = m_recallEdit->keySequence();
    const QList<QKeySequence> reserved{m_acceptedNew, m_acceptedShowAll,
                                       m_acceptedHideAll, m_acceptedFeatureCenter,
                                       m_acceptedAiTranslate, m_acceptedAiExplain};
    const QList<QKeySequence> localShortcuts = reservedLocalShortcuts();
    if (!recall.isEmpty()
        && (!hasRequiredShortcutModifier(recall) || reserved.contains(recall)
            || localShortcuts.contains(recall))) {
        setRecallShortcut(m_acceptedRecall);
        QToolTip::showText(m_recallEdit->mapToGlobal(QPoint(0, m_recallEdit->height())),
                           shortcutRejectMessage(recall), m_recallEdit);
        return;
    }
    m_acceptedRecall = recall;
    emit recallShortcutChanged(recall);
}

void PreferencesWindow::emitFeatureCenterShortcut()
{
    if (m_updating || !m_featureCenterEdit)
        return;
    const QKeySequence featureCenter = m_featureCenterEdit->keySequence();
    const QList<QKeySequence> reserved{m_acceptedNew, m_acceptedShowAll,
                                       m_acceptedHideAll, m_acceptedRecall,
                                       m_acceptedAiTranslate, m_acceptedAiExplain};
    const QList<QKeySequence> localShortcuts = reservedLocalShortcuts();
    if (!featureCenter.isEmpty()
        && (!hasRequiredShortcutModifier(featureCenter) || reserved.contains(featureCenter)
            || localShortcuts.contains(featureCenter))) {
        setFeatureCenterShortcut(m_acceptedFeatureCenter);
        QToolTip::showText(
            m_featureCenterEdit->mapToGlobal(QPoint(0, m_featureCenterEdit->height())),
            shortcutRejectMessage(featureCenter), m_featureCenterEdit);
        return;
    }
    m_acceptedFeatureCenter = featureCenter;
    emit featureCenterShortcutChanged(featureCenter);
}

void PreferencesWindow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF card = rect().adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                        -Theme::ShadowMargin, -Theme::ShadowMargin);
    for (int i = 8; i >= 1; --i) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 7));
        painter.drawRoundedRect(card.adjusted(-i, -i + 3, i, i + 3),
                                Theme::CornerRadius + i, Theme::CornerRadius + i);
    }
    painter.setBrush(QColor(QStringLiteral("#181818")));
    painter.setPen(QPen(QColor(QStringLiteral("#303030")), 1));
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

void PreferencesWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        event->accept();
        hide();
        return;
    }
    QWidget::keyPressEvent(event);
}
