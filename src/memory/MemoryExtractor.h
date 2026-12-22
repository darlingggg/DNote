#pragma once

#include "ai/AiTypes.h"
#include "memory/MemoryPrompts.h"
#include "model/Note.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class AiClient;
class MemoryStore;

/**
 * @brief Silently extracts distilled memories from notes in background batches.
 *
 * Notes are queued by ID; before every request the extractor re-reads the
 * current row from SQLite and skips unchanged notes using the content hash
 * stored in note_processing. Requests are batched and run one at a time so no
 * concurrency or UI coordination is needed. The extractor holds no window or
 * progress UI.
 */
class MemoryExtractor : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates an extractor backed by store and its own network client.
     */
    explicit MemoryExtractor(MemoryStore *store, QObject *parent = nullptr);

    /**
     * @brief Cancels any in-flight request without emitting completion signals.
     */
    ~MemoryExtractor() override;

    /**
     * @brief Overrides the OpenCode config path (used by tests).
     */
    void setOpenCodeConfigPath(const QString &path);

    /**
     * @brief Overrides the ai.json selection path (used by tests).
     */
    void setSelectionStorePath(const QString &path);

    /**
     * @brief Overrides the per-request network timeout in milliseconds.
     */
    void setTimeoutMs(int timeoutMs);

    /**
     * @brief Queues note IDs for silent extraction.
     *
     * A newer call only keeps the ID queued once; before sending, the extractor
     * reloads the persisted note. Notes already current at the same hash are
     * skipped without a request.
     */
    void extractNotes(const QList<Note> &notes);

    /**
     * @brief Drops a deleted note from the queue and active jobs.
     *
     * An already in-flight batch is left to finish; its result for this note is
     * ignored and the commit check also rejects missing notes.
     */
    void forgetNote(const QString &noteId);

    /**
     * @brief Cancels the current request and drops queued work.
     */
    void cancelAll();

signals:
    /**
     * @brief Emitted when notes are skipped, committed or failed.
     */
    void changed();

    /**
     * @brief Emitted when the queued pass has drained (including after failure).
     */
    void finished();

private:
    struct Chunk
    {
        QString key;
        int index = 0;
        int count = 1;
        QString text;
    };

    struct NoteJob
    {
        Note note;
        QString hash;
        QList<Chunk> chunks;
        QHash<int, ParsedMemoryEntry> results;
        int remainingChunks = 0;
    };

    struct WorkRef
    {
        QString noteId;
        int chunkIndex = 0;
    };

    struct BatchRef
    {
        QString key;
        QString noteId;
        int chunkIndex = 0;
    };

    struct Provider
    {
        QString baseUrl;
        QString apiKey;
        QString model;
    };

    bool resolveProvider(Provider *provider, QString *error) const;
    void schedulePump();
    void pump();
    bool prepareNextNote();
    QList<BatchRef> buildBatch();
    MemoryExtractionInput inputFor(const NoteJob &job, const Chunk &chunk) const;
    void sendBatch(const QList<BatchRef> &refs, const Provider &provider);
    void onRawFinished(quint64 requestId, const QString &content);
    void onRawFailed(quint64 requestId, AiError error, const QString &message);
    void recordBatchFailures(const QList<BatchRef> &refs, const QString &message,
                             const QDateTime &attemptedAt);
    void finishPass();
    void clearWork();
    static QStringList splitText(const QString &text);
    static QList<MemoryItem> buildItems(const NoteJob &job);

    MemoryStore *m_store = nullptr;
    AiClient *m_client = nullptr;
    QString m_configPath;
    QString m_selectionPath;
    bool m_inFlight = false;
    bool m_passActive = false;
    bool m_pumpScheduled = false;
    quint64 m_nextRequestId = 0;
    quint64 m_currentRequestId = 0;
    QHash<QString, Note> m_queuedNotes;
    QStringList m_queuedOrder;
    QList<WorkRef> m_workQueue;
    QHash<QString, NoteJob> m_jobs;
    QList<BatchRef> m_batchRefs;
    QList<MemoryExtractionInput> m_batchInputs;
};
