#pragma once

#include <QString>

/**
 * @brief Desktop notification helpers.
 */
namespace Notification {

/**
 * @brief Sends a notification through org.freedesktop.Notifications.
 * @param title Notification summary.
 * @param body Notification body.
 * @param icon Icon name or path.
 */
void send(const QString &title, const QString &body, const QString &icon = QStringLiteral("dialog-information"));

} // namespace Notification
