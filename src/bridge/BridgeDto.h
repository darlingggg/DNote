#pragma once

#include "model/Note.h"

#include <QJsonObject>
#include <QString>

namespace BridgeDto {

/**
 * @brief Returns the dnote:// URL for an attachment stored under a note.
 */
QString mediaUrl(const QString &noteId, const QString &attachmentPath);

/**
 * @brief Builds {path, filename, url} for one attachment.
 */
QJsonObject attachment(const QString &noteId, const QString &attachmentPath);

} // namespace BridgeDto
