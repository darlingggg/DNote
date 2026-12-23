#include "platform/linux/SniTrayBackend.h"

#include "platform/linux/DBusMenu.h"
#include "platform/linux/StatusNotifierItem.h"

#include <QMenu>

SniTrayBackend::SniTrayBackend(QObject *parent)
    : TrayBackend(parent)
{
}

SniTrayBackend::~SniTrayBackend() = default;

bool SniTrayBackend::start(QMenu *menu)
{
    m_dbusMenu = new DBusMenu(menu, this);
    // The host renders an exported dbusmenu itself; without it the item falls
    // back to popping up the QMenu at the cursor.
    m_menuExported = m_dbusMenu->registerObject(QStringLiteral("/MenuBar"));

    m_item = new StatusNotifierItem(this);
    m_item->setMenuPath(m_menuExported ? m_dbusMenu->path() : QString());
    connect(m_item, &StatusNotifierItem::activateRequested,
            this, &TrayBackend::activateRequested);
    connect(m_item, &StatusNotifierItem::contextMenuRequested,
            this, &TrayBackend::contextMenuRequested);
    connect(m_item, &StatusNotifierItem::secondaryActivateRequested,
            this, &TrayBackend::secondaryActivateRequested);
    return m_item->registerItem();
}

bool SniTrayBackend::menuExported() const
{
    return m_menuExported;
}

TrayBackend *createTrayBackend(QObject *parent)
{
    return new SniTrayBackend(parent);
}
