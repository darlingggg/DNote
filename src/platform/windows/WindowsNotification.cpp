#include "platform/Notification.h"

#include "platform/windows/WindowsTrayIcon.h"

#include <QDebug>
#include <QIcon>
#include <QSystemTrayIcon>

namespace Platform::Notification {

void send(const QString &title, const QString &body, const QString &icon)
{
    Q_UNUSED(icon)
    if (!QSystemTrayIcon::isSystemTrayAvailable()
        || !QSystemTrayIcon::supportsMessages()) {
        qWarning() << "DNote: system notifications unavailable";
        return;
    }
    QSystemTrayIcon *trayIcon = Platform::Windows::sharedTrayIcon();
    if (!trayIcon)
        return;
    trayIcon->showMessage(title, body, QSystemTrayIcon::Information, 5000);
}

} // namespace Platform::Notification
