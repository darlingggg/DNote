#include "memory/MemoryExtractor.h"

#include "ai/AiClient.h"
#include "ai/OpenCodeConfig.h"
#include "memory/MemoryStore.h"

#include <QDateTime>
#include <QDebug>
#include <QSet>
#include <QThread>
#include <QTimer>

#include <utility>

namespace {

constexpr int kChunkEncodedBudget = 10000;
constexpr int kMaxBatchPayloadCharacters = 18000;
constexpr int kMaxBatchItems = 8;

int encodedJsonCost(QChar ch)
{
    const ushort value = ch.unicode();
    if (value < 0x20) {
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r') || ch == QLatin1Char('\t')
            || ch == QLatin1Char('\b') || ch == QLatin1Char('\f')) {
            return 2;
        }
        return 6;
    }
    if (ch == QLatin1Char('"') || ch == QLatin1Char('\\'))
        return 2;
    return 1;
}

} // namespace

/**
 * @brief Worker-thread implementation of memory extraction.
 *
 * Lives in a dedicated QThread with its own event loop. All network requests,
 * parsing, retry timers and SQLite calls happen on this thread; the public
 * MemoryExtractor facade only forwards requests and signal notifications.
 */
class MemoryExtractorCore : public QObject
{
    Q_OBJECT
public:
    explicit MemoryExtractorCore(MemoryStore *store,
                                 std::shared_ptr<std::atomic_bool> active,
                                 QObject *parent = nullptr)
        : QObject(parent)
        , m_store(store)
        , m_active(std::move(active))
    {
        m_active->store(false, std::memory_order_release);
    }

    ~MemoryExtractorCore() override
    {
        shutdown();
    }

    void initialize();
    void setOpenCodeConfigPath(const QString &path) { m_configPath = path; }
    void setSelectionStorePath(const QString &path) { m_selectionPath = path; }
    void setTimeoutMs(int timeoutMs);
    void setRetryBaseDelayMs(int delayMs);
    void extractNotes(const QList<Note> &notes);
    void forgetNote(const QString &noteId);
    void cancelAll();
    void shutdown();

signals:
    void changed();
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
        quint64 generation = 0;
        QList<Chunk> chunks;
        QHash<int, ParsedMemoryEntry> results;
        int remainingChunks = 0;
    };

    struct WorkRef
    {
        QString noteId;
        int chunkIndex = 0;
        quint64 generation = 0;
    };

    struct BatchRef
    {
        QString key;
        QString noteId;
        int chunkIndex = 0;
        quint64 generation = 0;
    };

    struct InFlightBatch
    {
        quint64 requestId = 0;
        int clientIndex = 0;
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
    int freeClientIndex() const;
    void cancelAllClients();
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
    std::shared_ptr<std::atomic_bool> m_active;
    QList<AiClient *> m_clients;
    QTimer *m_retryTimer = nullptr;
    QString m_configPath;
    QString m_selectionPath;
    bool m_passActive = false;
    bool m_pumpScheduled = false;
    bool m_retryPending = false;
    bool m_retryableError = false;
    int m_retryRound = 0;
    int m_targetConcurrency = 1;
    int m_retryBaseDelayMs = MemoryExtractor::kDefaultRetryBaseDelayMs;
    int m_timeoutMs = 30000;
    quint64 m_nextRequestId = 0;
    quint64 m_nextJobGeneration = 0;
    QList<InFlightBatch> m_inFlight;
    QHash<QString, Note> m_passNotes;
    QHash<QString, Note> m_queuedNotes;
    QStringList m_queuedOrder;
    QList<WorkRef> m_workQueue;
    QHash<QString, NoteJob> m_jobs;
    QList<MemoryExtractionInput> m_batchInputs;
};

void MemoryExtractorCore::initialize()
{
    if (!m_clients.isEmpty())
        return;
    // One client per concurrent agent gives each request its own connection
    // pool, so the full concurrency ceiling is reachable against one host.
    for (int i = 0; i < MemoryExtractor::kMaxConcurrentAgents; ++i) {
        auto *client = new AiClient(this);
        client->setTimeoutMs(m_timeoutMs);
        connect(client, &AiClient::rawFinished, this, &MemoryExtractorCore::onRawFinished);
        connect(client, &AiClient::rawFailed, this, &MemoryExtractorCore::onRawFailed);
        m_clients.append(client);
    }
    m_retryTimer = new QTimer(this);
    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer, &QTimer::timeout, this, &MemoryExtractorCore::onRetryTimeout);
}

void MemoryExtractorCore::setTimeoutMs(int timeoutMs)
{
    m_timeoutMs = qMax(1, timeoutMs);
    for (AiClient *client : m_clients)
        client->setTimeoutMs(m_timeoutMs);
}

void MemoryExtractorCore::setRetryBaseDelayMs(int delayMs)
{
    m_retryBaseDelayMs = qMax(1, delayMs);
}

bool MemoryExtractorCore::isRetryableError(AiError error)
{
    switch (error) {
    case AiError::Network:
    case AiError::Timeout:
    case AiError::RateLimit:
    case AiError::Server:
    case AiError::Protocol:
        return true;
    default:
        return false;
    }
}

void MemoryExtractorCore::extractNotes(const QList<Note> &notes)
{
    const bool wasActive = m_passActive;
    if (!wasActive)
        resetPassState();
    bool added = false;
    for (const Note &note : notes) {
        if (note.id.isEmpty())
            continue;
        if (!m_queuedNotes.contains(note.id))
            m_queuedOrder.append(note.id);
        m_queuedNotes.insert(note.id, note);
        m_passNotes.insert(note.id, note);
        added = true;
    }
    if (!added)
        return;
    m_passActive = true;
    m_active->store(true, std::memory_order_release);
    refreshTargetConcurrency();
    if (!wasActive)
        emit changed();
    schedulePump();
}

void MemoryExtractorCore::forgetNote(const QString &noteId)
{
    if (noteId.isEmpty())
        return;
    m_queuedNotes.remove(noteId);
    m_queuedOrder.removeAll(noteId);
    m_jobs.remove(noteId);
    m_passNotes.remove(noteId);
    for (int i = m_workQueue.size() - 1; i >= 0; --i) {
        if (m_workQueue.at(i).noteId == noteId)
            m_workQueue.removeAt(i);
    }
}

void MemoryExtractorCore::cancelAll()
{
    const bool wasActive = m_passActive;
    resetPassState();
    cancelAllClients();
    if (wasActive) {
        emit changed();
        emit finished();
    }
}

void MemoryExtractorCore::cancelAllClients()
{
    for (AiClient *client : m_clients)
        client->cancelAll();
}

void MemoryExtractorCore::shutdown()
{
    if (m_retryTimer)
        m_retryTimer->stop();
    for (AiClient *client : m_clients) {
        disconnect(client, nullptr, this, nullptr);
        client->cancelAll();
    }
    resetPassState();
}

void MemoryExtractorCore::resetPassState()
{
    if (m_retryTimer)
        m_retryTimer->stop();
    m_passActive = false;
    m_active->store(false, std::memory_order_release);
    m_retryPending = false;
    m_retryableError = false;
    m_retryRound = 0;
    m_targetConcurrency = 1;
    m_inFlight.clear();
    m_passNotes.clear();
    m_queuedNotes.clear();
    m_queuedOrder.clear();
    m_workQueue.clear();
    m_jobs.clear();
    m_batchInputs.clear();
}

void MemoryExtractorCore::clearWork()
{
    m_queuedNotes.clear();
    m_queuedOrder.clear();
    m_workQueue.clear();
    m_jobs.clear();
    m_batchInputs.clear();
}

void MemoryExtractorCore::schedulePump()
{
    if (m_pumpScheduled)
        return;
    m_pumpScheduled = true;
    QTimer::singleShot(0, this, &MemoryExtractorCore::pump);
}

void MemoryExtractorCore::refreshTargetConcurrency()
{
    if (!m_store) {
        m_targetConcurrency = 1;
        return;
    }
    const int pending = m_store->pendingNotes(m_passNotes.values()).size();
    m_targetConcurrency =
        pending >= MemoryExtractor::kMultiAgentThreshold
            ? MemoryExtractor::kMaxConcurrentAgents
            : 1;
}

bool MemoryExtractorCore::hasPendingPassNotes(QHash<QString, Note> *pending) const
{
    QHash<QString, Note> found;
    if (m_store) {
        for (auto it = m_passNotes.cbegin(); it != m_passNotes.cend(); ++it) {
            Note note;
            QString hash;
            QString error;
            if (m_store->loadPendingNote(it.key(), &note, &hash, &error))
                found.insert(it.key(), note);
        }
    }
    if (pending)
        *pending = found;
    return !found.isEmpty();
}

bool MemoryExtractorCore::resolveProvider(Provider *provider, QString *error) const
{
    OpenCodeProvider selected;
    QString model;
    if (!OpenCodeConfig::resolveSelectedProvider(m_configPath, m_selectionPath,
                                                 &selected, &model, error)) {
        return false;
    }
    provider->baseUrl = selected.baseUrl;
    provider->apiKey = selected.apiKey;
    provider->model = model;
    return true;
}

void MemoryExtractorCore::pump()
{
    m_pumpScheduled = false;
    if (m_retryPending)
        return;
    if (!m_passActive) {
        if (m_queuedOrder.isEmpty() && m_workQueue.isEmpty() && m_jobs.isEmpty()
            && m_inFlight.isEmpty())
            return;
        m_passActive = true;
        m_active->store(true, std::memory_order_release);
    }

    while (m_inFlight.size() < m_targetConcurrency) {
        const QList<BatchRef> refs = buildBatch();
        if (refs.isEmpty())
            break;

        Provider provider;
        QString error;
        if (!resolveProvider(&provider, &error)) {
            qWarning() << "DNote: memory extraction skipped:" << error;
            QStringList noteIds;
            for (const QString &id : m_queuedOrder) {
                Note pendingNote;
                if (m_store->loadPendingNote(id, &pendingNote))
                    noteIds.append(id);
            }
            for (auto it = m_jobs.cbegin(); it != m_jobs.cend(); ++it)
                noteIds.append(it.key());
            QString recordError;
            if (!m_store->recordFailures(noteIds, error, QDateTime::currentDateTime(),
                                         &recordError)) {
                qWarning() << "DNote: memory failure record failed:" << recordError;
            }
            // Configuration failures are deterministic and are not retried automatically.
            m_retryableError = false;
            abortActiveRequests();
            clearWork();
            requestRetryOrFinish();
            return;
        }
        sendBatch(refs, provider);
    }

    if (m_inFlight.isEmpty() && m_workQueue.isEmpty() && m_queuedOrder.isEmpty()
        && m_jobs.isEmpty()) {
        requestRetryOrFinish();
    }
}

bool MemoryExtractorCore::prepareNextNote()
{
    for (int i = 0; i < m_queuedOrder.size();) {
        const QString id = m_queuedOrder.at(i);
        if (m_jobs.contains(id)) {
            ++i;
            continue;
        }
        m_queuedOrder.removeAt(i);
        m_queuedNotes.remove(id);

        // Always reconcile with the persisted note: deleted or stale snapshots
        // must never be sent to the model or committed as memories.
        Note note;
        QString hash;
        QString loadError;
        if (!m_store->loadPendingNote(id, &note, &hash, &loadError)) {
            if (!loadError.isEmpty())
                qWarning() << "DNote: memory note load failed:" << loadError;
            continue;
        }
        if (note.plainText.trimmed().isEmpty()) {
            QString error;
            if (!m_store->replaceNoteMemories(note.id, hash, {}, QDateTime::currentDateTime(),
                                              kMemoryExtractorVersion, &error)) {
                qWarning() << "DNote: memory clear failed:" << error;
            } else {
                // Removing an empty note from the backlog is progress too.
                m_retryRound = 0;
            }
            continue;
        }

        NoteJob job;
        job.note = note;
        job.hash = hash;
        job.generation = ++m_nextJobGeneration;
        const QStringList parts = splitText(note.plainText);
        for (int index = 0; index < parts.size(); ++index) {
            Chunk chunk;
            chunk.index = index;
            chunk.count = parts.size();
            chunk.text = parts.at(index);
            chunk.key = parts.size() == 1
                ? note.id
                : QStringLiteral("%1#%2").arg(note.id).arg(index + 1);
            job.chunks.append(chunk);
        }
        job.remainingChunks = job.chunks.size();
        m_jobs.insert(note.id, job);
        for (int index = 0; index < job.chunks.size(); ++index)
            m_workQueue.append(WorkRef{note.id, index, job.generation});
        return true;
    }
    return false;
}

MemoryExtractionInput MemoryExtractorCore::inputFor(const NoteJob &job, const Chunk &chunk) const
{
    MemoryExtractionInput input;
    input.key = chunk.key;
    input.title = job.note.displayTitle().left(120);
    input.location = job.note.location;
    input.text = chunk.text;
    input.createdAt = job.note.createdAt;
    input.updatedAt = job.note.updatedAt;
    input.chunkIndex = chunk.index;
    input.chunkCount = chunk.count;
    return input;
}

QList<MemoryExtractorCore::BatchRef> MemoryExtractorCore::buildBatch()
{
    QList<BatchRef> refs;
    QList<MemoryExtractionInput> inputs;
    QHash<QString, QString> verifiedHashes;

    while (refs.size() < kMaxBatchItems) {
        bool sizeLimited = false;
        while (!m_workQueue.isEmpty() && refs.size() < kMaxBatchItems) {
            const WorkRef ref = m_workQueue.first();
            const auto jobIt = m_jobs.constFind(ref.noteId);
            if (jobIt == m_jobs.constEnd() || ref.generation != jobIt->generation
                || ref.chunkIndex < 0 || ref.chunkIndex >= jobIt->chunks.size()) {
                m_workQueue.removeFirst();
                continue;
            }
            const NoteJob &job = jobIt.value();
            if (!verifiedHashes.contains(ref.noteId)) {
                QString currentHash;
                const bool exists = m_store->currentNoteHash(ref.noteId, &currentHash);
                if (!exists || currentHash != job.hash) {
                    if (exists) {
                        QString ignored;
                        m_store->recordFailure(ref.noteId, QStringLiteral("来源便签内容已变化"),
                                               QDateTime::currentDateTime(), &ignored);
                    }
                    m_jobs.remove(ref.noteId);
                    continue;
                }
                verifiedHashes.insert(ref.noteId, currentHash);
            }
            const Chunk &chunk = job.chunks.at(ref.chunkIndex);
            MemoryExtractionInput input = inputFor(job, chunk);
            QList<MemoryExtractionInput> trialInputs = inputs;
            trialInputs.append(input);
            const QString payload = memoryExtractionUserPayload(trialInputs);
            if (payload.size() > kMaxBatchPayloadCharacters) {
                if (!refs.isEmpty()) {
                    sizeLimited = true;
                    break;
                }
                // A single chunk still exceeded the budget (for example due to
                // pathological control characters): fail this note safely.
                m_workQueue.removeFirst();
                const QString failedNote = ref.noteId;
                m_jobs.remove(failedNote);
                QString error;
                m_store->recordFailure(failedNote, QStringLiteral("便签片段内容过大，无法整理"),
                                       QDateTime::currentDateTime(), &error);
                continue;
            }
            inputs = trialInputs;
            refs.append(BatchRef{chunk.key, ref.noteId, ref.chunkIndex, ref.generation});
            m_workQueue.removeFirst();
        }
        if (sizeLimited || refs.size() >= kMaxBatchItems)
            break;
        if (m_workQueue.isEmpty() && !prepareNextNote())
            break;
    }
    m_batchInputs = inputs;
    return refs;
}

void MemoryExtractorCore::sendBatch(const QList<BatchRef> &refs, const Provider &provider)
{
    if (m_clients.isEmpty())
        initialize();
    InFlightBatch batch;
    batch.requestId = ++m_nextRequestId;
    batch.clientIndex = freeClientIndex();
    batch.refs = refs;
    batch.inputs = m_batchInputs;
    m_batchInputs.clear();
    const QString payload = memoryExtractionUserPayload(batch.inputs);
    if (batch.clientIndex < 0) {
        const QDateTime now = QDateTime::currentDateTime();
        recordBatchFailures(refs, QStringLiteral("整理并发槽位不可用"), now);
        for (const BatchRef &ref : refs)
            m_jobs.remove(ref.noteId);
        return;
    }
    m_inFlight.append(batch);
    m_clients.at(batch.clientIndex)
        ->sendRaw(batch.requestId, memoryExtractionSystemPrompt(), payload,
                  provider.baseUrl, provider.apiKey, provider.model);
}

int MemoryExtractorCore::inFlightIndex(quint64 requestId) const
{
    for (int i = 0; i < m_inFlight.size(); ++i) {
        if (m_inFlight.at(i).requestId == requestId)
            return i;
    }
    return -1;
}

int MemoryExtractorCore::freeClientIndex() const
{
    QSet<int> used;
    for (const InFlightBatch &batch : m_inFlight)
        used.insert(batch.clientIndex);
    for (int i = 0; i < m_clients.size(); ++i) {
        if (!used.contains(i))
            return i;
    }
    return -1;
}

void MemoryExtractorCore::abortActiveRequests()
{
    m_inFlight.clear();
    cancelAllClients();
}

void MemoryExtractorCore::requestRetryOrFinish()
{
    if (!m_inFlight.isEmpty())
        return;
    if (m_retryableError && m_retryRound < MemoryExtractor::kMaxAutoRetryRounds
        && scheduleAutoRetry())
        return;
    finishPass();
}

bool MemoryExtractorCore::scheduleAutoRetry()
{
    QHash<QString, Note> pending;
    if (!hasPendingPassNotes(&pending))
        return false;

    ++m_retryRound;
    m_retryPending = true;
    m_passNotes = pending;
    clearWork();
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        m_queuedOrder.append(it.key());
        m_queuedNotes.insert(it.key(), it.value());
    }
    refreshTargetConcurrency();

    // Base delay for the first automatic retry, doubled for each further round.
    qint64 delay = qMax(1, m_retryBaseDelayMs);
    for (int round = 1; round < m_retryRound; ++round)
        delay = qMin<qint64>(delay * 2, 60000);
    if (m_retryTimer) {
        m_retryTimer->start(static_cast<int>(delay));
    } else {
        m_retryPending = false;
        schedulePump();
    }
    return true;
}

void MemoryExtractorCore::onRetryTimeout()
{
    if (!m_retryPending)
        return;
    m_retryPending = false;
    if (!m_passActive)
        return;
    m_retryableError = false;
    if (m_queuedOrder.isEmpty() && m_workQueue.isEmpty() && m_jobs.isEmpty()
        && m_inFlight.isEmpty()) {
        requestRetryOrFinish();
        return;
    }
    refreshTargetConcurrency();
    schedulePump();
}

void MemoryExtractorCore::recordBatchFailures(const QList<BatchRef> &refs, const QString &message,
                                              const QDateTime &attemptedAt)
{
    QStringList noteIds;
    for (const BatchRef &ref : refs) {
        if (!noteIds.contains(ref.noteId))
            noteIds.append(ref.noteId);
    }
    QString error;
    if (!m_store->recordFailures(noteIds, message, attemptedAt, &error))
        qWarning() << "DNote: memory failure record failed:" << error;
}

void MemoryExtractorCore::onRawFailed(quint64 requestId, AiError error, const QString &message)
{
    const int index = inFlightIndex(requestId);
    if (index < 0)
        return;
    const InFlightBatch batch = m_inFlight.takeAt(index);
    const QList<BatchRef> refs = batch.refs;

    if (error == AiError::Cancelled) {
        if (!m_passActive)
            return;
        m_retryableError = false;
        abortActiveRequests();
        clearWork();
        requestRetryOrFinish();
        return;
    }

    // Ignore refs whose NoteJob was replaced by a newer generation.
    QList<BatchRef> activeRefs;
    for (const BatchRef &ref : batch.refs) {
        const auto jobIt = m_jobs.constFind(ref.noteId);
        if (jobIt != m_jobs.constEnd() && jobIt->generation == ref.generation)
            activeRefs.append(ref);
    }
    if (activeRefs.isEmpty()) {
        schedulePump();
        return;
    }

    qWarning() << "DNote: memory extraction batch failed:" << message;
    recordBatchFailures(activeRefs, message, QDateTime::currentDateTime());
    if (!isRetryableError(error)) {
        // Configuration/auth failures cannot recover by retrying this pass.
        m_retryableError = false;
        abortActiveRequests();
        clearWork();
        emit changed();
        requestRetryOrFinish();
        return;
    }

    // Retryable failure: isolate it to this batch and keep the other agents
    // and the remaining queue running. The failed notes stay in m_passNotes and
    // are retried after the current work drains.
    m_retryableError = true;
    QStringList failedNotes;
    QHash<QString, quint64> failedGenerations;
    for (const BatchRef &ref : activeRefs) {
        if (!failedNotes.contains(ref.noteId))
            failedNotes.append(ref.noteId);
        failedGenerations.insert(ref.noteId, ref.generation);
    }
    for (const QString &noteId : failedNotes)
        m_jobs.remove(noteId);
    for (int i = m_workQueue.size() - 1; i >= 0; --i) {
        const WorkRef &work = m_workQueue.at(i);
        if (failedGenerations.contains(work.noteId)
            && failedGenerations.value(work.noteId) == work.generation) {
            m_workQueue.removeAt(i);
        }
    }
    emit changed();
    schedulePump();
}

void MemoryExtractorCore::onRawFinished(quint64 requestId, const QString &content)
{
    const int index = inFlightIndex(requestId);
    if (index < 0)
        return;
    const InFlightBatch batch = m_inFlight.takeAt(index);
    const QDateTime now = QDateTime::currentDateTime();

    // Only process refs that still belong to the current NoteJob generation;
    // stale in-flight chunks from a replaced/failed job must be ignored.
    QList<BatchRef> activeRefs;
    for (const BatchRef &ref : batch.refs) {
        const auto jobIt = m_jobs.constFind(ref.noteId);
        if (jobIt != m_jobs.constEnd() && jobIt->generation == ref.generation)
            activeRefs.append(ref);
    }
    if (activeRefs.isEmpty()) {
        schedulePump();
        return;
    }

    QStringList expectedKeys;
    expectedKeys.reserve(activeRefs.size());
    QStringList noteIds;
    for (const BatchRef &ref : activeRefs) {
        expectedKeys.append(ref.key);
        if (!noteIds.contains(ref.noteId))
            noteIds.append(ref.noteId);
    }
    const MemoryParseResult parsed = parseMemoryExtractionResponse(content, expectedKeys);
    if (!parsed.ok) {
        const QString message = parsed.error.isEmpty() ? QStringLiteral("模型响应解析失败")
                                                       : parsed.error;
        qWarning() << "DNote: memory response parse failed:" << message;
        m_retryableError = true;
        recordBatchFailures(activeRefs, message, now);
        for (const QString &noteId : noteIds)
            m_jobs.remove(noteId);
        emit changed();
        schedulePump();
        return;
    }

    bool progressed = false;
    for (const QString &noteId : noteIds) {
        auto jobIt = m_jobs.find(noteId);
        if (jobIt == m_jobs.end())
            continue;
        NoteJob &job = jobIt.value();
        bool failed = false;
        QString failure;
        for (const BatchRef &ref : activeRefs) {
            if (ref.noteId != noteId)
                continue;
            const auto parsedIt = parsed.entries.constFind(ref.key);
            if (parsedIt == parsed.entries.constEnd()) {
                failed = true;
                failure = QStringLiteral("模型未返回该便签的有效记忆");
                break;
            }
            job.results.insert(ref.chunkIndex, parsedIt.value());
            --job.remainingChunks;
        }
        if (failed) {
            m_retryableError = true;
            QString error;
            if (!m_store->recordFailure(noteId, failure, now, &error))
                qWarning() << "DNote: memory failure record failed:" << error;
            m_jobs.erase(jobIt);
            continue;
        }
        if (job.remainingChunks > 0)
            continue;

        const QList<MemoryItem> items = buildItems(job);
        QString error;
        if (!m_store->replaceNoteMemories(job.note.id, job.hash, items, now,
                                          kMemoryExtractorVersion, &error)) {
            qWarning() << "DNote: memory commit failed:" << error;
            m_retryableError = true;
            QString ignored;
            m_store->recordFailure(noteId, error, now, &ignored);
        } else {
            progressed = true;
        }
        m_jobs.erase(jobIt);
    }
    if (progressed) {
        // Reset the consecutive no-progress retry budget once any note is
        // committed; remaining failures keep retrying while backlog shrinks.
        m_retryRound = 0;
    }
    emit changed();
    schedulePump();
}

QStringList MemoryExtractorCore::splitText(const QString &text)
{
    if (text.isEmpty())
        return {text};
    QStringList chunks;
    int start = 0;
    const int length = text.size();
    while (start < length) {
        int end = start;
        int cost = 0;
        while (end < length) {
            const int step = (text.at(end).isHighSurrogate() && end + 1 < length
                              && text.at(end + 1).isLowSurrogate())
                ? 2
                : 1;
            int added = 0;
            for (int offset = 0; offset < step; ++offset) {
                const QChar ch = text.at(end + offset);
                if (step == 1 && (ch.isHighSurrogate() || ch.isLowSurrogate()))
                    added += 6; // lone surrogate serializes as an escape
                else
                    added += encodedJsonCost(ch);
            }
            if (end > start && cost + added > kChunkEncodedBudget)
                break;
            cost += added;
            end += step;
        }
        if (end == start)
            end = qMin(length, start + 1);
        chunks.append(text.mid(start, end - start));
        start = end;
    }
    return chunks;
}

QList<MemoryItem> MemoryExtractorCore::buildItems(const NoteJob &job)
{
    QList<MemoryItem> items;
    const QString noteTitle = job.note.displayTitle().left(100);
    const QString baseTitle = noteTitle.isEmpty() ? QStringLiteral("便签摘要") : noteTitle;
    for (int index = 0; index < job.chunks.size(); ++index) {
        const auto it = job.results.constFind(index);
        if (it == job.results.constEnd())
            continue;
        const ParsedMemoryEntry &entry = it.value();
        MemoryItem episode;
        episode.noteId = job.note.id;
        episode.kind = MemoryKind::Episode;
        episode.title = job.chunks.size() > 1
            ? QStringLiteral("%1（%2/%3）").arg(baseTitle).arg(index + 1).arg(job.chunks.size())
            : baseTitle;
        episode.content = entry.summary;
        episode.eventTime = entry.eventTime;
        episode.keywords = entry.keywords;
        episode.sourceHash = job.hash;
        items.append(episode);
        for (MemoryItem memory : entry.memories) {
            memory.noteId = job.note.id;
            memory.sourceHash = job.hash;
            if (memory.eventTime.isEmpty())
                memory.eventTime = entry.eventTime;
            items.append(memory);
        }
    }
    return items;
}

void MemoryExtractorCore::finishPass()
{
    if (!m_passActive)
        return;
    resetPassState();
    emit changed();
    emit finished();
}

MemoryExtractor::MemoryExtractor(MemoryStore *store, QObject *parent)
    : QObject(parent)
    , m_active(std::make_shared<std::atomic_bool>(false))
    , m_thread(new QThread(this))
    , m_core(new MemoryExtractorCore(store, m_active))
{
    m_core->moveToThread(m_thread);
    connect(m_thread, &QThread::started, m_core,
            [core = m_core] { core->initialize(); });
    connect(m_core, &MemoryExtractorCore::changed, this, &MemoryExtractor::changed);
    connect(m_core, &MemoryExtractorCore::finished, this, &MemoryExtractor::finished);
    connect(m_thread, &QThread::finished, m_core, &QObject::deleteLater);
    m_thread->start();
}

MemoryExtractor::~MemoryExtractor()
{
    if (!m_thread)
        return;
    if (m_core)
        disconnect(m_core, nullptr, this, nullptr);
    if (m_core && m_thread->isRunning()) {
        QMetaObject::invokeMethod(m_core, [core = m_core] { core->shutdown(); },
                                  Qt::BlockingQueuedConnection);
    }
    if (m_thread->isRunning()) {
        m_thread->quit();
        m_thread->wait();
    }
    m_core = nullptr;
}

void MemoryExtractor::setOpenCodeConfigPath(const QString &path)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, [core = m_core, path] {
        core->setOpenCodeConfigPath(path);
    }, Qt::QueuedConnection);
}

void MemoryExtractor::setSelectionStorePath(const QString &path)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, [core = m_core, path] {
        core->setSelectionStorePath(path);
    }, Qt::QueuedConnection);
}

void MemoryExtractor::setTimeoutMs(int timeoutMs)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, [core = m_core, timeoutMs] {
        core->setTimeoutMs(timeoutMs);
    }, Qt::QueuedConnection);
}

void MemoryExtractor::setRetryBaseDelayMs(int delayMs)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, [core = m_core, delayMs] {
        core->setRetryBaseDelayMs(delayMs);
    }, Qt::QueuedConnection);
}

void MemoryExtractor::extractNotes(const QList<Note> &notes)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, [core = m_core, notes] {
        core->extractNotes(notes);
    }, Qt::QueuedConnection);
}

void MemoryExtractor::forgetNote(const QString &noteId)
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, [core = m_core, noteId] {
        core->forgetNote(noteId);
    }, Qt::QueuedConnection);
}

void MemoryExtractor::cancelAll()
{
    if (!m_core)
        return;
    QMetaObject::invokeMethod(m_core, [core = m_core] { core->cancelAll(); },
                              Qt::QueuedConnection);
}

bool MemoryExtractor::isActive() const
{
    return m_active && m_active->load(std::memory_order_acquire);
}

#include "MemoryExtractor.moc"
