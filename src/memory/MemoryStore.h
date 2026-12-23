#pragma once

#include "memory/MemoryQuery.h"
#include "memory/MemoryTypes.h"
#include "model/Note.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>

/**
 * @brief One ranked memory search result together with its source note.
 */
struct MemorySearchHit
{
    MemoryItem memory;       ///< Matching memory record.
    QString noteTitle;       ///< Source note title derived from its plain text.
    QString noteLocation;    ///< Source note library folder when stored.
    QDateTime noteCreatedAt; ///< Source note creation time.
    QString notePlainText;   ///< Current source note plain text.
    double score = 0.0;      ///< Higher is more relevant.
};

/**
 * @brief Local SQLite store for note-processing state and distilled memories.
 *
 * Uses the same dnote.db as NoteStore. NoteStore owns schema creation and
 * migrations; MemoryStore performs CRUD with the shared connection pragmas.
 */
class MemoryStore
{
public:
    /**
     * @brief Creates a store around an existing SQLite database file.
     */
    explicit MemoryStore(QString databasePath);

    /**
     * @brief Returns the database path used by this store.
     */
    QString databasePath() const { return m_databasePath; }

    /**
     * @brief Returns the SHA-256 hash of a note's plain text.
     */
    static QString contentHash(const QString &plainText);

    /**
     * @brief Returns whether a note's current content still needs extraction.
     */
    bool isNotePending(const Note &note) const;

    /**
     * @brief Returns notes whose content is not extracted at the current version.
     */
    QList<Note> pendingNotes(const QList<Note> &notes) const;

    /**
     * @brief Loads one current note from SQLite and reports whether it is pending.
     *
     * The database row is the source of truth, so callers never send stale or
     * deleted snapshots to the model. Returns false when the note is missing or
     * already extracted at its current text hash.
     */
    bool loadPendingNote(const QString &noteId, Note *note, QString *hash = nullptr,
                         QString *error = nullptr) const;

    /**
     * @brief Returns the current text hash of an existing note.
     * @return false when the note no longer exists (or the query failed).
     */
    bool currentNoteHash(const QString &noteId, QString *hash) const;

    /**
     * @brief Loads all processing rows keyed by note ID.
     */
    QHash<QString, NoteProcessing> processingRows(QString *error = nullptr) const;

    /**
     * @brief Atomically replaces one note's derived memories and marks it current.
     * @param noteId Source note UUID.
     * @param sourceHash Hash of the plain text that was extracted.
     * @param memories New memories; previous rows for the note are removed.
     * @param extractedAt Timestamp stored as extraction/attempt time.
     * @param extractorVersion Prompt/schema version that produced the result.
     * @param error Optional output for the failure reason.
     */
    bool replaceNoteMemories(const QString &noteId, const QString &sourceHash,
                             const QList<MemoryItem> &memories,
                             const QDateTime &extractedAt, int extractorVersion,
                             QString *error = nullptr);

    /**
     * @brief Records one failed extraction attempt without marking the note current.
     */
    bool recordFailure(const QString &noteId, const QString &message,
                       const QDateTime &attemptedAt, QString *error = nullptr);

    /**
     * @brief Records the same failure for several notes in one transaction.
     */
    bool recordFailures(const QStringList &noteIds, const QString &message,
                        const QDateTime &attemptedAt, QString *error = nullptr);

    /**
     * @brief Loads memories for one note, or all memories when noteId is empty.
     */
    QList<MemoryItem> loadMemories(const QString &noteId = QString(),
                                   QString *error = nullptr) const;

    /**
     * @brief Returns the coverage and latest pending error for a note list.
     */
    MemoryStats stats(const QList<Note> &notes) const;

    /**
     * @brief Returns the total number of stored memory records.
     */
    int memoryCount() const;

    /**
     * @brief Searches memories by parsed keywords and optional date range.
     *
     * Uses the FTS5 index when available, otherwise scans memories locally.
     * Empty queries return no results.
     */
    QList<MemorySearchHit> searchMemories(const MemoryQuery &query, int limit = 24) const;

private:
    QString m_databasePath;
};
