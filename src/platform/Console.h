#pragma once

/**
 * @brief Platform console helpers for process entry points.
 */
namespace Platform::Console {

/**
 * @brief Attaches to the parent terminal when standard streams are unavailable.
 *
 * On Windows GUI builds there is no console by default. When DNote is started
 * from an existing terminal this reconnects stdout/stderr so CLI options and
 * diagnostics remain visible; launching from Explorer creates no console.
 * On Linux this is a no-op because terminal streams are already inherited.
 */
void attachParent();

} // namespace Platform::Console
