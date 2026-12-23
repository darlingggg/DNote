#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

/**
 * @brief Kind of one distilled note memory.
 */
enum class MemoryKind {
    Episode,    ///< Note or chunk summary.
    Fact,       ///< Atomic factual statement.
    Preference, ///< User preference or rule.
    Entity,     ///< Person, project, place or other named entity.
};

/**
 * @brief One distilled memory record tied to its source note.
 */
struct MemoryItem
{
    QString id;          ///< UUID assigned by the store when empty.
    QString noteId;      ///< Source note UUID.
    MemoryKind kind = MemoryKind::Fact;
    QString title;       ///< Short display title.
    QString content;     ///< Distilled memory text.
    QString eventTime;   ///< Explicit event date/time from the note, if any.
    QStringList keywords; ///< Retrieval keywords.
    QString sourceHash;  ///< Hash of the source note text when extracted.
    QDateTime createdAt; ///< Extraction timestamp.
};

/**
 * @brief Persistent processing state for one note's memory extraction.
 */
struct NoteProcessing
{
    QString noteId;
    QString extractedHash;
    QDateTime extractedAt;
    int extractorVersion = 0;
    QString lastError;
    QDateTime lastAttemptAt;
};

/**
 * @brief Aggregated memory coverage shown in preferences.
 */
struct MemoryStats
{
    int totalNotes = 0;
    int extractedNotes = 0;
    int pendingNotes = 0;
    int memoryCount = 0;
    QString lastError;
};

/**
 * @brief Version of the extraction prompt/schema stored with each note.
 */
constexpr int kMemoryExtractorVersion = 1;

/**
 * @brief Converts a memory kind to/from its stored key.
 */
QString memoryKindToKey(MemoryKind kind);
MemoryKind memoryKindFromKey(const QString &key);
