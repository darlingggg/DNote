#include "PreferencesWindow.h"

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
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolTip>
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
    setWindowTitle(QStringLiteral("偏好设置"));
    resize(760, 600);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                              Theme::ShadowMargin, Theme::ShadowMargin);

    auto *card = new QWidget(this);
    card->setAttribute(Qt::WA_TranslucentBackground);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(34, 20, 34, 26);
    cardLayout->setSpacing(0);

    auto *header = new PrefsHeader(card);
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
    auto *title = new QLabel(QStringLiteral("偏好设置"), header);
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 13px; font-weight: 600;"));
    headerLayout->addWidget(title);
    headerLayout->addStretch(1);
    cardLayout->addWidget(header);

    auto *tabs = new QWidget(card);
    tabs->setFixedHeight(44);
    auto *tabLayout = new QHBoxLayout(tabs);
    tabLayout->setContentsMargins(2, 2, 2, 2);
    tabLayout->setSpacing(2);
    tabs->setStyleSheet(QStringLiteral("background: rgba(0,0,0,0.06); border-radius: 10px;"));
    m_shortcutTab = new QPushButton(QStringLiteral("快捷键"), tabs);
    m_generalTab = new QPushButton(QStringLiteral("通用"), tabs);
    m_dataTab = new QPushButton(QStringLiteral("数据"), tabs);
    m_aiTab = new QPushButton(QStringLiteral("AI"), tabs);
    m_cloudTab = new QPushButton(QStringLiteral("云同步"), tabs);
    auto *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (auto *button : {m_shortcutTab, m_generalTab, m_dataTab, m_aiTab, m_cloudTab}) {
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
    m_stack->addWidget(buildAiPage());
    m_stack->addWidget(buildCloudPage());
    cardLayout->addSpacing(16);
    cardLayout->addWidget(m_stack, 1);

    connect(m_shortcutTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(0); });
    connect(m_generalTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(1); });
    connect(m_dataTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(2); });
    connect(m_aiTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(3); });
    connect(m_cloudTab, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(4); });

    outer->addWidget(card);
    setDefaultFontFamily(QString());
    setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                   QKeySequence(QStringLiteral("Alt+5")));
    setMemoryEnabled(true);
    setCloudSessionState(QString(), QString(), false,
                         QStringLiteral("登录后可将便签、记忆和图片保存到云端；密码不会保存。"));
}

QWidget *PreferencesWindow::buildCloudPage()
{
    auto *page = new QWidget;
    page->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto *card = new QFrame(page);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background: #FDFDFC; border: 1px solid rgba(0,0,0,0.09); border-radius: 10px; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(20, 16, 20, 14);
    cardLayout->setSpacing(9);

    auto *title = new QLabel(QStringLiteral("云端同步"), card);
    title->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 15px; font-weight: 600;"));
    cardLayout->addWidget(title);
    auto *desc = new QLabel(
        QStringLiteral("使用账号密码将本机便签、记忆和图片附件保存到自己的 NoteServer。"
                       "密码只用于本次登录/注册，不会写入配置；登录令牌保存在本机 cloud.json。"),
        card);
    desc->setWordWrap(true);
    desc->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    cardLayout->addWidget(desc);

    const QString editStyle = QStringLiteral(
        "QLineEdit { border: 1px solid rgba(0,0,0,0.10); background: #FDFDFC; border-radius: 7px; "
        "padding: 5px 10px; color: #2B2B2B; }"
        "QLineEdit:disabled { color: #9A9A9A; }");
    auto addEditRow = [card, cardLayout, &editStyle](const QString &name,
                                                      const QString &objectName,
                                                      const QString &placeholder) {
        auto *row = new QHBoxLayout;
        auto *label = new QLabel(name, card);
        label->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 13px;"));
        label->setFixedWidth(70);
        row->addWidget(label);
        auto *edit = new QLineEdit(card);
        edit->setObjectName(objectName);
        edit->setStyleSheet(editStyle);
        edit->setPlaceholderText(placeholder);
        row->addWidget(edit, 1);
        cardLayout->addLayout(row);
        return edit;
    };
    m_cloudServerEdit = addEditRow(QStringLiteral("服务器"), QStringLiteral("cloudServerEdit"),
                                   QStringLiteral("https://8.141.113.19"));
    m_cloudUserEdit = addEditRow(QStringLiteral("账号"), QStringLiteral("cloudUserEdit"),
                                 QStringLiteral("3–32 位小写字母、数字或 _ . -"));
    m_cloudPasswordEdit = addEditRow(QStringLiteral("密码"), QStringLiteral("cloudPasswordEdit"),
                                     QStringLiteral("至少 8 位，只用于登录/注册，不会保存"));
    m_cloudPasswordEdit->setEchoMode(QLineEdit::Password);

    const QString buttonStyle = QStringLiteral(
        "QPushButton { border: 1px solid rgba(0,0,0,0.10); background: #FDFDFC; border-radius: 7px; "
        "padding: 6px 12px; color: #2B2B2B; }"
        "QPushButton:hover { background: rgba(0,0,0,0.04); }"
        "QPushButton:disabled { color: #B0B0B0; background: #F7F7F7; }");
    auto makeButton = [card, &buttonStyle](const QString &text, const QString &objectName) {
        auto *button = new QPushButton(text, card);
        button->setObjectName(objectName);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(buttonStyle);
        return button;
    };
    auto *authRow = new QHBoxLayout;
    m_cloudLoginButton = makeButton(QStringLiteral("登录"), QStringLiteral("cloudLoginButton"));
    m_cloudRegisterButton = makeButton(QStringLiteral("注册并登录"),
                                       QStringLiteral("cloudRegisterButton"));
    m_cloudLogoutButton = makeButton(QStringLiteral("退出登录"), QStringLiteral("cloudLogoutButton"));
    authRow->addWidget(m_cloudLoginButton);
    authRow->addWidget(m_cloudRegisterButton);
    authRow->addWidget(m_cloudLogoutButton);
    authRow->addStretch(1);
    cardLayout->addLayout(authRow);

    m_cloudStatusLabel = new QLabel(card);
    m_cloudStatusLabel->setObjectName(QStringLiteral("cloudStatusLabel"));
    m_cloudStatusLabel->setWordWrap(true);
    m_cloudStatusLabel->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    cardLayout->addWidget(m_cloudStatusLabel);

    auto *line = new QFrame(card);
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("QFrame { color: rgba(0,0,0,0.07); }"));
    cardLayout->addWidget(line);

    auto *syncRow = new QHBoxLayout;
    m_cloudUploadButton = makeButton(QStringLiteral("上传到云端"), QStringLiteral("cloudUploadButton"));
    m_cloudRestoreButton = makeButton(QStringLiteral("从云端恢复"),
                                      QStringLiteral("cloudRestoreButton"));
    m_cloudCancelButton = makeButton(QStringLiteral("取消"), QStringLiteral("cloudCancelButton"));
    syncRow->addWidget(m_cloudUploadButton);
    syncRow->addWidget(m_cloudRestoreButton);
    syncRow->addWidget(m_cloudCancelButton);
    syncRow->addStretch(1);
    cardLayout->addLayout(syncRow);

    auto *hint = new QLabel(
        QStringLiteral("上传前会先检查云端版本，若云端已有新版本会询问是否覆盖；"
                       "恢复会用云端快照替换本地便签、记忆和图片，当前数据会先备份到 backup/cloud-restore-*。"),
        card);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 10px;"));
    cardLayout->addWidget(hint);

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

QWidget *PreferencesWindow::buildShortcutsPage()
{
    auto *page = new QWidget;
    page->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *table = new QFrame(page);
    table->setStyleSheet(QStringLiteral(
        "QFrame { background: #FDFDFC; border: 1px solid rgba(0,0,0,0.09); border-radius: 10px; }"));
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
        edit->setMaximumSequenceLength(1);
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
    addRow(QStringLiteral("回忆便签"), &m_recallEdit);
    m_recallEdit->setObjectName(QStringLiteral("recallShortcutEdit"));

    connect(m_newEdit, &QKeySequenceEdit::keySequenceChanged, this, &PreferencesWindow::emitShortcuts);
    connect(m_showAllEdit, &QKeySequenceEdit::keySequenceChanged, this, &PreferencesWindow::emitShortcuts);
    connect(m_hideAllEdit, &QKeySequenceEdit::keySequenceChanged, this, &PreferencesWindow::emitShortcuts);
    connect(m_recallEdit, &QKeySequenceEdit::keySequenceChanged, this,
            &PreferencesWindow::emitRecallShortcut);

    layout->addWidget(table);

    auto *bottom = new QHBoxLayout;
    bottom->addStretch(1);
    auto *restore = new QPushButton(QStringLiteral("恢复默认"), page);
    restore->setCursor(Qt::PointingHandCursor);
    restore->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; background: transparent; color: #6A6A6A; padding: 6px 10px; }"
        "QPushButton:hover { color: #2B2B2B; }"));
    connect(restore, &QPushButton::clicked, this, [this] {
        setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                     QKeySequence(QStringLiteral("Alt+2")),
                     QKeySequence(QStringLiteral("Alt+3")));
        setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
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
        "QFrame { background: #FDFDFC; border: 1px solid rgba(0,0,0,0.09); border-radius: 10px; }"));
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
        "QFrame { background: #FDFDFC; border: 1px solid rgba(0,0,0,0.09); border-radius: 10px; }"));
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
        QStringLiteral("便签数据库保存在这台电脑；启用 AI 功能或便签记忆时，所选文本或便签正文会发送到 OpenCode 配置的 AI 提供方。"),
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

QWidget *PreferencesWindow::buildAiPage()
{
    auto *page = new QWidget;
    page->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto *card = new QFrame(page);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background: #FDFDFC; border: 1px solid rgba(0,0,0,0.09); border-radius: 10px; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(20, 18, 20, 16);
    cardLayout->setSpacing(10);

    const QString comboStyle = QStringLiteral(
        "QComboBox { border: 1px solid rgba(0,0,0,0.10); background: #FDFDFC; border-radius: 7px; "
        "padding: 5px 10px; color: #2B2B2B; min-width: 220px; }"
        "QComboBox:disabled { color: #9A9A9A; }");

    auto addComboRow = [card, cardLayout, &comboStyle](const QString &name,
                                                       const QString &objectName) {
        auto *row = new QHBoxLayout;
        auto *label = new QLabel(name, card);
        label->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 14px;"));
        row->addWidget(label, 1);
        auto *combo = new QComboBox(card);
        combo->setObjectName(objectName);
        combo->setCursor(Qt::PointingHandCursor);
        combo->setStyleSheet(comboStyle);
        row->addWidget(combo);
        cardLayout->addLayout(row);
        return combo;
    };
    m_aiProviderCombo = addComboRow(QStringLiteral("OpenCode 提供方"),
                                    QStringLiteral("aiProviderCombo"));
    m_aiModelCombo = addComboRow(QStringLiteral("模型"), QStringLiteral("aiModelCombo"));

    m_aiStatusLabel = new QLabel(QStringLiteral("只读读取 OpenCode 配置，API Key 不由 DNote 保存。"), card);
    m_aiStatusLabel->setObjectName(QStringLiteral("aiStatusLabel"));
    m_aiStatusLabel->setWordWrap(true);
    m_aiStatusLabel->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    cardLayout->addWidget(m_aiStatusLabel);

    auto *line = new QFrame(card);
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("QFrame { color: rgba(0,0,0,0.07); }"));
    cardLayout->addWidget(line);

    auto *shortcutTitle = new QLabel(QStringLiteral("划词快捷键（仅当前激活便签）"), card);
    shortcutTitle->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 12px; font-weight: 600;"));
    cardLayout->addWidget(shortcutTitle);

    auto addShortcutRow = [card, cardLayout](const QString &name, const QString &objectName,
                                             QKeySequenceEdit **editOut) {
        auto *row = new QWidget(card);
        row->setFixedHeight(44);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        auto *label = new QLabel(name, row);
        label->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 14px;"));
        rowLayout->addWidget(label, 1);
        auto *edit = new QKeySequenceEdit(row);
        edit->setObjectName(objectName);
        edit->setMaximumSequenceLength(1);
        edit->setFixedWidth(210);
        edit->setMinimumHeight(32);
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
        cardLayout->addWidget(row);
        *editOut = edit;
    };
    addShortcutRow(QStringLiteral("翻译选中文本"), QStringLiteral("aiTranslateShortcutEdit"),
                   &m_aiTranslateEdit);
    addShortcutRow(QStringLiteral("翻译讲解选中文本"), QStringLiteral("aiExplainShortcutEdit"),
                   &m_aiExplainEdit);

    auto *hint = new QLabel(
        QStringLiteral("选中文本后按快捷键触发；快捷键只在当前激活的便签窗口生效。"
                       "API Key 实时从 OpenCode 配置读取，不写入 DNote 配置。"),
        card);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    cardLayout->addWidget(hint);

    auto *memoryLine = new QFrame(card);
    memoryLine->setFrameShape(QFrame::HLine);
    memoryLine->setStyleSheet(QStringLiteral("QFrame { color: rgba(0,0,0,0.07); }"));
    cardLayout->addWidget(memoryLine);

    m_memoryCheckbox = new QCheckBox(
        QStringLiteral("自动整理便签记忆（Ctrl+S/启动静默抽取，正文发送给所选 AI 模型）"), card);
    m_memoryCheckbox->setObjectName(QStringLiteral("memoryEnabledCheckbox"));
    m_memoryCheckbox->setCursor(Qt::PointingHandCursor);
    m_memoryCheckbox->setStyleSheet(QStringLiteral("color: #2B2B2B; font-size: 13px;"));
    cardLayout->addWidget(m_memoryCheckbox);

    auto *memoryRow = new QHBoxLayout;
    m_memoryStatusLabel = new QLabel(QStringLiteral("已整理 0 篇 · 待整理 0 篇"), card);
    m_memoryStatusLabel->setObjectName(QStringLiteral("memoryStatusLabel"));
    m_memoryStatusLabel->setWordWrap(true);
    m_memoryStatusLabel->setStyleSheet(QStringLiteral("color: #7A7A7A; font-size: 11px;"));
    memoryRow->addWidget(m_memoryStatusLabel, 1);
    m_organizeMemoryButton = new QPushButton(QStringLiteral("立即整理"), card);
    m_organizeMemoryButton->setObjectName(QStringLiteral("organizeMemoryButton"));
    m_organizeMemoryButton->setCursor(Qt::PointingHandCursor);
    m_organizeMemoryButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: 1px solid rgba(0,0,0,0.10); background: #FDFDFC; border-radius: 7px; "
        "padding: 6px 12px; color: #2B2B2B; }"
        "QPushButton:hover { background: rgba(0,0,0,0.04); }"
        "QPushButton:disabled { color: #B0B0B0; }"));
    memoryRow->addWidget(m_organizeMemoryButton);
    cardLayout->addLayout(memoryRow);

    layout->addWidget(card);
    layout->addStretch(1);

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
    return page;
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

void PreferencesWindow::setDataCounts(int active, int library)
{
    m_countsLabel->setText(QStringLiteral("%1 张使用中 · %2 张已入库").arg(active).arg(library));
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
            || aiShortcuts.contains(newShortcut) || localShortcuts.contains(newShortcut)))
        conflict = m_newEdit;
    else if (!showAll.isEmpty()
             && (!hasRequiredShortcutModifier(showAll) || showAll == hideAll
                 || showAll == m_acceptedRecall || aiShortcuts.contains(showAll)
                 || localShortcuts.contains(showAll)))
        conflict = m_showAllEdit;
    else if (!hideAll.isEmpty()
             && (!hasRequiredShortcutModifier(hideAll) || hideAll == m_acceptedRecall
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
            QStringLiteral("只读读取 OpenCode 配置；切换后立即保存所选 provider/model，Key 不由 DNote 保存。"));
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
                                              m_acceptedHideAll, m_acceptedRecall};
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
                                       m_acceptedHideAll, m_acceptedAiTranslate,
                                       m_acceptedAiExplain};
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
    painter.setBrush(QColor(250, 250, 249));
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
