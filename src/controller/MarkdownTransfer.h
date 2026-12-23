#pragma once

#include "model/Note.h"

#include <QSet>
#include <QString>
#include <QStringList>

class NoteStore;

/**
 * @brief Converts whole notes to and from standalone Markdown files.
 *
 * Import and export preserve the note's structured rich-text content and copy
 * local image attachments so the transferred files remain portable.
 */
class MarkdownTransfer
{
public:
    /**
     * @brief Imports one Markdown file into a new note.
     * @param filePath Source Markdown file.
     * @param noteId UUID assigned to the new note.
     * @param store Store used to copy local image attachments.
     * @param note Receives the converted note on success.
     * @param error Optional output for the failure reason.
     * @param skipBrokenImages Skip missing/unreadable local images instead of
     *        failing the whole file; the remaining Markdown is still imported.
     * @return true when the file was converted successfully.
     */
    static bool importFile(const QString &filePath, const QString &noteId,
                           const NoteStore *store, Note *note,
                           QString *error = nullptr,
                           bool skipBrokenImages = false);

    /**
     * @brief Builds a unique Markdown file path for a note in a directory.
     * @param note Note being exported.
     * @param directory Target directory.
     * @param usedNames Lower-cased file names already planned in this batch.
     */
    static QString exportTargetPath(const Note &note, const QString &directory,
                                    QSet<QString> *usedNames);

    /**
     * @brief Exports one note to a Markdown file, copying images to assets/.
     * @param note Note to export.
     * @param targetPath Destination .md path.
     * @param error Optional output for the failure reason.
     * @return true when the Markdown file and its images were written.
     */
    static bool exportNote(const Note &note, const QString &targetPath,
                           QString *error = nullptr);

    /**
     * @brief Sanitizes a note title for use as a cross-platform file name.
     */
    static QString sanitizeFileBaseName(const QString &title);
};
