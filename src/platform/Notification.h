#pragma once

#include <QString>

/**
 * @brief Platform-neutral desktop notification facade.
 */
namespace Platform::Notification {

/**
 * @brief Sends a non-blocking desktop notification.
 * @param title Notification summary.
 * @param body Notification body.
 * @param icon Optional platform icon name or path; empty selects the default.
 */
void send(const QString &title, const QString &body, const QString &icon = QString());

} // namespace Platform::Notification
