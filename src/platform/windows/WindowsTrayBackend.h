#pragma once

#include "platform/TrayBackend.h"

class QSystemTrayIcon;
class QMenu;

/**
 * @brief Windows notification-area tray backend using QSystemTrayIcon.
 */
class WindowsTrayBackend : public TrayBackend
{
    Q_OBJECT
public:
    explicit WindowsTrayBackend(QObject *parent = nullptr);
    ~WindowsTrayBackend() override;

    bool start(QMenu *menu) override;

private:
    QSystemTrayIcon *m_icon = nullptr;
};
