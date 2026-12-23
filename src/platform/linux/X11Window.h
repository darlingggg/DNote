#pragma once

#include <QByteArray>
#include <QGuiApplication>

class QWidget;

/**
 * @brief X11/KWin window-state helpers used by note windows.
 */
namespace X11Window {

/**
 * @brief Returns true when running on the XCB platform with a live display.
 */
bool isAvailable();

/**
 * @brief Sets _NET_WM_WINDOW_TYPE_NORMAL before/after mapping.
 */
void setWindowTypeNormal(WId window);

/**
 * @brief Makes a window sticky across virtual desktops.
 * @param on True for all desktops, false for the current desktop.
 */
void setAllDesktops(WId window, bool on);

/**
 * @brief Adds or removes _NET_WM_STATE_ABOVE for always-on-top behavior.
 */
void setAbove(WId window, bool on);

/**
 * @brief Adds or removes SKIP_TASKBAR and SKIP_PAGER states.
 */
void setSkipTaskbar(WId window, bool on);

} // namespace X11Window
