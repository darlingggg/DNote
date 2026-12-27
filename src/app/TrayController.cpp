#include "TrayController.h"

#include "platform/TrayBackend.h"

#include <QCursor>
#include <QMenu>

TrayController::TrayController(QObject *parent)
    : QObject(parent)
{
}

TrayController::~TrayController()
{
    delete m_backend;
    m_backend = nullptr;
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

    QAction *featureCenter = m_menu->addAction(QStringLiteral("功能中心"));
    QAction *about = m_menu->addAction(QStringLiteral("关于 DNote"));
    m_menu->addSeparator();
    QAction *quit = m_menu->addAction(QStringLiteral("退出"));

    connect(featureCenter, &QAction::triggered, this, &TrayController::featureCenterRequested);
    connect(about, &QAction::triggered, this, &TrayController::aboutRequested);
    connect(quit, &QAction::triggered, this, &TrayController::quitRequested);

    m_backend = createTrayBackend(this);
    connect(m_backend, &TrayBackend::activateRequested, this, &TrayController::showMenu);
    connect(m_backend, &TrayBackend::contextMenuRequested, this, &TrayController::showMenu);
    connect(m_backend, &TrayBackend::secondaryActivateRequested,
            this, &TrayController::newNoteRequested);
    return m_backend->start(m_menu);
}

void TrayController::showMenu()
{
    if (!m_menu || (m_backend && m_backend->menuExported()))
        return; // the tray host draws the exported menu
    m_menu->popup(QCursor::pos());
}
