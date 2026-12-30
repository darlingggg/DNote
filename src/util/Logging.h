#pragma once

#include <QString>

/**
 * @brief Application-wide file logging for Qt diagnostics.
 */
namespace Logging {

/**
 * @brief Installs the Qt message handler and opens the log file for append.
 *
 * Logs are written to `dataRoot()/logs/dnote.log` through TinyLogLibrary's
 * RotatingFileSink: 5 MiB per file with three rotated backups
 * (`dnote.1.log`..`dnote.3.log`). Messages are still forwarded to the previous
 * handler (stderr/console) so terminal diagnostics keep working.
 */
void install();

/**
 * @brief Returns the active log file path, or an empty string before install().
 */
QString logFilePath();

} // namespace Logging
