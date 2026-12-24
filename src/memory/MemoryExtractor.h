#pragma once

#include "ai/AiTypes.h"
#include "memory/MemoryPrompts.h"
#include "model/Note.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <memory>

class AiClient;
class MemoryExtractorCore;
class MemoryStore;
class QThread;
class QTimer;

/**
 * @brief Silently extracts distilled memories from notes in background batches.
 *
 * All extraction work (batching, chunking, network requests, JSON parsing,
 * retries and SQLite access) runs on a dedicated worker thread so a large
 * backlog or high concurrency cannot block the UI thread. Small backlogs run
 * one batch at a time; when pending notes reach kMultiAgentThreshold, up to
 * kMaxConcurrentAgents extraction agents share the queue in the worker event
 * loop. Retryable failures are isolated per batch and retried after the pass
 * drains with exponential backoff (2, 4, 8, 16, 32 seconds); successful note
 * commits reset the consecutive no-progress retry counter, and only
 * kMaxAutoRetryRounds consecutive no-progress retry rounds stop the pass.
 */
class MemoryExtractor : public QObject
{
    Q_OBJECT
public:
    static constexpr int kMultiAgentThreshold = 10;
    static constexpr int kMaxConcurrentAgents = 10;
    static constexpr int kMaxAutoRetryRounds = 5;
    static constexpr int kDefaultRetryBaseDelayMs = 2000;

    /**
     * @brief Creates a background extractor backed by store.
     */
    explicit MemoryExtractor(MemoryStore *store, QObject *parent = nullptr);

    /**
     * @brief Cancels in-flight work, stops the worker thread and waits for it.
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
     * @brief Queues note IDs for silent extraction on the worker thread.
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
    bool isActive() const;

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
    std::shared_ptr<std::atomic_bool> m_active;
    QThread *m_thread = nullptr;
    MemoryExtractorCore *m_core = nullptr;
};
