#include "TrayController.h"

#include "DBusMenu.h"
#include "StatusNotifierItem.h"

#include <QCursor>
#include <QMenu>

TrayController::TrayController(QObject *parent)
    : QObject(parent)
{
}

TrayController::~TrayController()
{
    delete m_menu;
}

bool TrayController::start()
{
    m_menu = new QMenu;
    m_menu->setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 10px; padding: 6px; }"
        "QMenu::item { padding: 7px 22px 7px 14px; border-radius: 6px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"
        "QMenu::separator { height: 1px; background: rgba(0,0,0,0.08); margin: 5px 8px; }"));

    QAction *preferences = m_menu->addAction(QStringLiteral("偏好设置"));
    QAction *recall = m_menu->addAction(QStringLiteral("回忆便签…"));
    m_menu->addSeparator();
    QAction *newNote = m_menu->addAction(QStringLiteral("新建便签"));
    QAction *showAll = m_menu->addAction(QStringLiteral("显示所有便签"));
    QAction *hideAll = m_menu->addAction(QStringLiteral("隐藏所有便签"));
    QAction *library = m_menu->addAction(QStringLiteral("便签库"));
    QAction *importMarkdown = m_menu->addAction(QStringLiteral("导入 Markdown…"));
    QAction *importLibraryFolder =
        m_menu->addAction(QStringLiteral("导入文件夹到便签库…"));
    QAction *exportMarkdown = m_menu->addAction(QStringLiteral("导出 Markdown…"));
    m_menu->addSeparator();
    QAction *about = m_menu->addAction(QStringLiteral("关于 DNote"));
    QAction *quit = m_menu->addAction(QStringLiteral("退出"));

    connect(preferences, &QAction::triggered, this, &TrayController::preferencesRequested);
    connect(recall, &QAction::triggered, this, &TrayController::recallRequested);
    connect(newNote, &QAction::triggered, this, &TrayController::newNoteRequested);
    connect(showAll, &QAction::triggered, this, &TrayController::showAllRequested);
    connect(hideAll, &QAction::triggered, this, &TrayController::hideAllRequested);
    connect(library, &QAction::triggered, this, &TrayController::libraryRequested);
    connect(importMarkdown, &QAction::triggered, this, &TrayController::importMarkdownRequested);
    connect(importLibraryFolder, &QAction::triggered, this,
            &TrayController::importLibraryFolderRequested);
    connect(exportMarkdown, &QAction::triggered, this, &TrayController::exportMarkdownRequested);
    connect(about, &QAction::triggered, this, &TrayController::aboutRequested);
    connect(quit, &QAction::triggered, this, &TrayController::quitRequested);

    m_dbusMenu = new DBusMenu(m_menu, this);
    // The host renders an exported dbusmenu itself; without it the item falls
    // back to popping up the QMenu at the cursor.
    m_menuExported = m_dbusMenu->registerObject(QStringLiteral("/MenuBar"));

    m_item = new StatusNotifierItem(this);
    m_item->setMenuPath(m_menuExported ? m_dbusMenu->path() : QString());
    connect(m_item, &StatusNotifierItem::activateRequested, this, &TrayController::showMenu);
    connect(m_item, &StatusNotifierItem::contextMenuRequested, this, &TrayController::showMenu);
    connect(m_item, &StatusNotifierItem::secondaryActivateRequested, this, &TrayController::newNoteRequested);
    return m_item->registerItem();
}

void TrayController::showMenu()
{
    if (!m_menu || m_menuExported)
        return; // the tray host draws the exported menu
    m_menu->popup(QCursor::pos());
}
