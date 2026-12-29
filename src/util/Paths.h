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

// Per-user browser cache, kept outside the notes database.
QString webCacheDir();

/**
 * @brief Returns the settings file path.
 *
 * Linux honours XDG_CONFIG_HOME; Windows uses %APPDATA%\DNote\DNote.conf.
 */
QString configFile();

/**
 * @brief Creates a directory recursively, restricting permissions on POSIX.
 * @return true when the directory exists after the call.
 */
bool ensureDir(const QString &path);

} // namespace Paths
