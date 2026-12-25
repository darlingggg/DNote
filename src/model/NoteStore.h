#pragma once

#include "model/Note.h"

#include <QList>
#include <QString>

class QImage;

/**
 * @brief Local SQLite store for notes and managed attachments.
 *
 * Layout under the root directory:
 * - dnote.db
 * - attachments/<uuid>/
 * - legacy notes/<uuid>.json (migrated once into dnote.db)
 * - backup/notes-<timestamp>/ (old JSON files after a successful migration)
 */
class NoteStore
{
public:
    /**
     * @brief Maximum size of one managed attachment (10 MiB).
     */
    static constexpr qint64 MaxAttachmentBytes = 10 * 1024 * 1024;

    /**
     * @brief Creates a store at rootPath, or the default application data path.
     * @param rootPath Optional custom root used by tests and portable launches.
     */
    explicit NoteStore(QString rootPath = QString());

    /**
     * @brief Returns the configured data root.
     */
    QString rootPath() const { return m_rootPath; }

    /**
     * @brief Returns the path of the SQLite database.
     */
    QString databasePath() const;

    /**
     * @brief Returns the legacy directory containing note JSON files.
     */
    QString notesDir() const;

    /**
     * @brief Returns the directory containing per-note attachment folders.
     */
    QString attachmentsRoot() const;

    /**
     * @brief Returns the attachment directory for a note, or empty for an invalid ID.
     */
    QString attachmentDir(const QString &noteId) const;

    /**
     * @brief Returns the legacy JSON path for a note, or empty for an invalid ID.
     */
    QString noteFilePath(const QString &noteId) const;

    /**
     * @brief Loads all valid notes from SQLite, importing legacy JSON once.
     * @param error Optional output for the last load error.
     */
    QList<Note> loadAll(QString *error = nullptr) const;

    /**
     * @brief Atomically writes one note to SQLite.
     * @param note Note to save.
     * @param error Optional output for the failure reason.
     * @return true on success.
     */
    bool save(const Note &note, QString *error = nullptr) const;

    /**
     * @brief Deletes a note file and its managed attachment directory.
     * @param note Note to remove.
     * @param error Optional output for the failure reason.
     * @return true on success.
     */
    bool remove(const Note &note, QString *error = nullptr) const;

    /**
     * @brief Copies a file into the note attachment directory.
     * @param noteId Target note UUID.
     * @param sourcePath Existing file to copy.
     * @param error Optional output for the failure reason.
     * @return Absolute path of the copied attachment, or empty on failure.
     */
    QString addAttachment(const QString &noteId, const QString &sourcePath, QString *error = nullptr) const;

    /**
     * @brief Saves a pasted image as a PNG attachment.
     * @param noteId Target note UUID.
     * @param image Image to write.
     * @param error Optional output for the failure reason.
     * @return Absolute path of the written image, or empty on failure.
     */
    QString addImageAttachment(const QString &noteId, const QImage &image, QString *error = nullptr) const;

    /**
     * @brief Deletes one attachment that belongs to a note.
     *
     * The path must resolve inside the note's own attachment directory, so a
     * crafted document cannot make the application delete unrelated files.
     *
     * @param noteId Owner note UUID.
     * @param path Absolute path of the attachment.
     * @param error Optional output for the failure reason.
     * @return true when the file is gone after the call.
     */
    bool removeAttachment(const QString &noteId, const QString &path, QString *error = nullptr) const;

    /**
     * @brief Returns the local files an HTML document still references.
     *
     * Only `img src` attributes pointing at local files are reported; remote
     * and relative sources are ignored. The result is the source of truth for
     * attachment cleanup, so a path that is missing here is safe to delete.
     *
     * @param html Serialized note document.
     */
    static QStringList referencedImages(const QString &html);

    /**
     * @brief Returns the local attachment paths a note document references.
     *
     * Resolves legacy `img src="file://..."` paths and
     * `dnote://media/<noteId>/<filename>` URLs from both the HTML mirror and
     * the TipTap JSON document under this store's attachments root. Media URLs
     * with invalid paths or traversal segments are ignored.
     *
     * @param html Serialized note document.
     * @param contentJson Optional TipTap JSON document.
     */
    QStringList referencedAttachmentPaths(const QString &html,
                                          const QString &contentJson = QString()) const;

private:
    /**
     * @brief Ensures the data root and attachments/ exist.
     */
    void ensureLayout() const;

    QString m_rootPath;
};
