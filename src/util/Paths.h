#pragma once

#include <QString>

/**
 * @brief Default on-disk locations used by DNote.
 */
namespace Paths {

/**
 * @brief Returns the note data root, honouring XDG_DATA_HOME.
 */
QString dataRoot();

/**
 * @brief Returns the settings file path, honouring XDG_CONFIG_HOME.
 */
QString configFile();

/**
 * @brief Creates a directory recursively with owner-only permissions.
 * @return true when the directory exists after the call.
 */
bool ensureDir(const QString &path);

} // namespace Paths
