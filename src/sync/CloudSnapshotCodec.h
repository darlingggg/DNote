#pragma once

#include "sync/CloudTypes.h"

#include <QByteArray>
#include <QHash>
#include <QString>

/**
 * @brief JSON manifest serialization, validation and portable HTML helpers.
 */
class CloudSnapshotCodec
{
public:
    /**
     * @brief Returns whether value is a canonical-ish UUID accepted by DNote.
     */
    static bool isValidUuid(const QString &value);

    /**
     * @brief Returns whether value is 64 lowercase hexadecimal characters.
     */
    static bool isValidSha256(const QString &value);

    /**
     * @brief Returns whether value is a safe single attachment file name.
     */
    static bool isSafeFilename(const QString &value);

    /**
     * @brief Computes the lowercase SHA-256 hex digest of bytes.
     */
    static QString sha256Hex(const QByteArray &bytes);

    /**
     * @brief Serializes a portable snapshot into compact manifest JSON.
     */
    static QByteArray serializeManifest(const CloudSnapshot &snapshot, QString *error = nullptr);

    /**
     * @brief Parses and strictly validates manifest JSON.
     */
    static bool parseManifest(const QByteArray &json, CloudSnapshot *snapshot,
                              QString *error = nullptr);

    /**
     * @brief Returns the portable HTML URL placeholder for one attachment.
     */
    static QString attachmentPlaceholder(const QString &noteId, const QString &filename);

    /**
     * @brief Rewrites local attachment image URLs to portable placeholders.
     * @param canonicalToFilename Maps canonical local file paths to file names.
     */
    static bool portableHtml(const QString &html, const QString &noteId,
                             const QHash<QString, QString> &canonicalToFilename,
                             QString *output, QString *error = nullptr);

    /**
     * @brief Rewrites portable attachment placeholders to local file URLs.
     * @param filenameToLocalPath Maps attachment file names to local paths.
     */
    static bool restoreHtml(const QString &html, const QString &noteId,
                            const QHash<QString, QString> &filenameToLocalPath,
                            QString *output, QString *error = nullptr);

    /**
     * @brief Returns the normalized key used for local file paths in maps.
     */
    static QString pathKey(const QString &path);
};
