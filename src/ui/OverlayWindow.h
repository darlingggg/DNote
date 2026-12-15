#pragma once

class QWidget;

/**
 * @brief X11 state helpers shared by transparent desktop overlays.
 */
namespace OverlayWindow {

/**
 * @brief Applies normal-window type, all desktops, skip-taskbar/pager and above.
 */
void apply(QWidget *window);

/**
 * @brief Applies the overlay state immediately and again after mapping.
 */
void schedule(QWidget *window);

} // namespace OverlayWindow
