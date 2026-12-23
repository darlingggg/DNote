#pragma once

class QWidget;

/**
 * @brief Platform state helpers shared by transparent desktop overlays.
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
