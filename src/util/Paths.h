#pragma once

#include <QString>

/**
 * @brief Default on-disk locations used by DNote.
 */
namespace Paths {

/**
 * @brief Returns the note data root.
 *
 * Linux honours XDG_DATA_HOME; Windows uses %LOCALAPPDATA%\DNote.
 */
QString dataRoot();

/**
 * @brief Returns the settings file path.
 *
 * Linux honours XDG_CONFIG_HOME; Windows uses %APPDATA%\DNote\DNote.conf.
 */
QString configFile();

/**
 * @brief Returns the OpenCode configuration path for the current platform.
 *
 * Both platforms honour XDG_CONFIG_HOME and OPENCODE_CONFIG /
 * OPENCODE_CONFIG_DIR (OpenCode's own overrides). The default global config
 * is ~/.config/opencode/opencode.json, including on Windows where OpenCode
 * uses the XDG layout under the user profile rather than %APPDATA%.
 */
QString openCodeConfigPath();

/**
 * @brief Creates a directory recursively, restricting permissions on POSIX.
 * @return true when the directory exists after the call.
 */
bool ensureDir(const QString &path);

} // namespace Paths
