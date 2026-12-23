#include "platform/Notification.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDebug>
#include <QStringList>
#include <QVariantMap>

namespace Platform::Notification {

void send(const QString &title, const QString &body, const QString &icon)
{
    const QString iconName = icon.isEmpty()
        ? QStringLiteral("dialog-information")
        : icon;
    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("Notify"));
    message << QStringLiteral("DNote")
            << 0u
            << iconName
            << title
            << body
            << QStringList()
            << QVariantMap()
            << 5000;
    // Never block the GUI thread on the notification daemon.
    const QDBusPendingCall call = QDBusConnection::sessionBus().asyncCall(message, 2000);
    auto *watcher = new QDBusPendingCallWatcher(call);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher,
                     [](QDBusPendingCallWatcher *self) {
                         if (self->isError())
                             qWarning() << "DNote: notification failed:" << self->error().message();
                         self->deleteLater();
                     });
}

} // namespace Platform::Notification
