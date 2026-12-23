#pragma once

#include "platform/TrayBackend.h"

class DBusMenu;
class StatusNotifierItem;

/**
 * @brief Linux StatusNotifierItem/DDE tray backend.
 */
class SniTrayBackend : public TrayBackend
{
    Q_OBJECT
public:
    explicit SniTrayBackend(QObject *parent = nullptr);
    ~SniTrayBackend() override;

    bool start(QMenu *menu) override;
    bool menuExported() const override;

private:
    DBusMenu *m_dbusMenu = nullptr;
    StatusNotifierItem *m_item = nullptr;
    bool m_menuExported = false;
};
