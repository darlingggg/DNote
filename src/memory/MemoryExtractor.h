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
class QTimer;

/**
 * @brief Silently extracts distilled memories from notes in background batches.
 *
 * Small backlogs run one batch at a time. When the number of pending notes
 * reaches kMultiAgentThreshold, several extraction agents share the queue and
 * process disjoint batches concurrently; the extractor coordinates scheduling,
 * reloads persisted notes before every request, merges per-note chunk results
 * and commits atomically. Retryable failures with unfinished notes trigger up
 * to kMaxAutoRetryRounds automatic retries after a backoff delay. The extractor
 * holds no window or progress UI.
 */
class MemoryExtractor : public QObject
{
    Q_OBJECT
public:
    static constexpr int kMultiAgentThreshold = 10;
    static constexpr int kMaxConcurrentAgents = 4;
    static constexpr int kMaxAutoRetryRounds = 2;

    /**
     * @brief Creates an extractor backed by store and its own network client.
     */
    explicit MemoryExtractor(MemoryStore *store, QObject *parent = nullptr);

    /**
     * @brief Cancels any in-flight request and retry timer without emitting completion signals.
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
     * @brief Overrides the base automatic retry backoff in milliseconds (used by tests).
     */
    void setRetryBaseDelayMs(int delayMs);

    /**
     * @brief Queues note IDs for silent extraction.
     *
     * A newer call only keeps the ID queued once; before sending, the extractor
     * reloads the persisted note. Notes already current at the same hash are
     * skipped without a request.
     */
    void extractNotes(const QList<Note> &notes);

    /**
     * @brief Drops a deleted note from the queue, active jobs and retry state.
     *
     * An already in-flight batch is left to finish; its result for this note is
     * ignored and the commit check also rejects missing notes.
     */
    void forgetNote(const QString &noteId);

    /**
     * @brief Cancels in-flight requests, retry timer and drops queued work.
     */
    void cancelAll();

    /**
     * @brief Returns whether a pass is active, including retry backoff or attempts.
     */
    bool isActive() const { return m_passActive; }

signals:
    /**
     * @brief Emitted when a pass starts and when notes are skipped, committed or failed.
     */
    void changed();

    /**
     * @brief Emitted when the queued pass has drained (including after failure and retries).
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

    struct InFlightBatch
    {
        quint64 requestId = 0;
        QList<BatchRef> refs;
        QList<MemoryExtractionInput> inputs;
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
    int inFlightIndex(quint64 requestId) const;
    void abortActiveRequests();
    void requestRetryOrFinish();
    void onRetryTimeout();
    bool scheduleAutoRetry();
    bool hasPendingPassNotes(QHash<QString, Note> *pending = nullptr) const;
    void refreshTargetConcurrency();
    void recordBatchFailures(const QList<BatchRef> &refs, const QString &message,
                             const QDateTime &attemptedAt);
    void finishPass();
    void resetPassState();
    void clearWork();
    static QStringList splitText(const QString &text);
    static QList<MemoryItem> buildItems(const NoteJob &job);
    static bool isRetryableError(AiError error);

    MemoryStore *m_store = nullptr;
    AiClient *m_client = nullptr;
    QTimer *m_retryTimer = nullptr;
    QString m_configPath;
    QString m_selectionPath;
    bool m_passActive = false;
    bool m_pumpScheduled = false;
    bool m_retryPending = false;
    bool m_retryableError = false;
    int m_retryRound = 0;
    int m_targetConcurrency = 1;
    int m_retryBaseDelayMs = 1000;
    quint64 m_nextRequestId = 0;
    QList<InFlightBatch> m_inFlight;
    QHash<QString, Note> m_passNotes;
    QHash<QString, Note> m_queuedNotes;
    QStringList m_queuedOrder;
    QList<WorkRef> m_workQueue;
    QHash<QString, NoteJob> m_jobs;
    QList<MemoryExtractionInput> m_batchInputs;
};
