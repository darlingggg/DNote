#pragma once

class QSystemTrayIcon;

namespace Platform::Windows {

/**
 * @brief Returns the single shared Windows tray icon.
 *
 * Tray presentation and toast notifications share the same icon so reminders
 * never create a second notification-area entry.
 */
QSystemTrayIcon *sharedTrayIcon();

} // namespace Platform::Windows
