#include "memory/MemoryExtractor.h"

#include "ai/AiClient.h"
#include "ai/OpenCodeConfig.h"
#include "memory/MemoryStore.h"

#include <QDateTime>
#include <QDebug>
#include <QTimer>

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

MemoryExtractor::MemoryExtractor(MemoryStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_client(new AiClient(this))
    , m_retryTimer(new QTimer(this))
{
    m_retryTimer->setSingleShot(true);
    connect(m_client, &AiClient::rawFinished, this, &MemoryExtractor::onRawFinished);
    connect(m_client, &AiClient::rawFailed, this, &MemoryExtractor::onRawFailed);
    connect(m_retryTimer, &QTimer::timeout, this, &MemoryExtractor::onRetryTimeout);
}

MemoryExtractor::~MemoryExtractor()
{
    if (m_retryTimer)
        m_retryTimer->stop();
    if (m_client) {
        disconnect(m_client, nullptr, this, nullptr);
        m_client->cancelAll();
    }
}

void MemoryExtractor::setOpenCodeConfigPath(const QString &path)
{
    m_configPath = path;
}

void MemoryExtractor::setSelectionStorePath(const QString &path)
{
    m_selectionPath = path;
}

void MemoryExtractor::setTimeoutMs(int timeoutMs)
{
    m_client->setTimeoutMs(timeoutMs);
}

void MemoryExtractor::setRetryBaseDelayMs(int delayMs)
{
    m_retryBaseDelayMs = qMax(1, delayMs);
}

bool MemoryExtractor::isRetryableError(AiError error)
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

void MemoryExtractor::extractNotes(const QList<Note> &notes)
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
    refreshTargetConcurrency();
    if (!wasActive)
        emit changed();
    schedulePump();
}

void MemoryExtractor::forgetNote(const QString &noteId)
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

void MemoryExtractor::cancelAll()
{
    const bool wasActive = m_passActive;
    resetPassState();
    if (m_client)
        m_client->cancelAll();
    if (wasActive) {
        emit changed();
        emit finished();
    }
}

void MemoryExtractor::resetPassState()
{
    if (m_retryTimer)
        m_retryTimer->stop();
    m_passActive = false;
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

void MemoryExtractor::clearWork()
{
    m_queuedNotes.clear();
    m_queuedOrder.clear();
    m_workQueue.clear();
    m_jobs.clear();
    m_batchInputs.clear();
}

void MemoryExtractor::schedulePump()
{
    if (m_pumpScheduled)
        return;
    m_pumpScheduled = true;
    QTimer::singleShot(0, this, &MemoryExtractor::pump);
}

void MemoryExtractor::refreshTargetConcurrency()
{
    if (!m_store) {
        m_targetConcurrency = 1;
        return;
    }
    const int pending = m_store->pendingNotes(m_passNotes.values()).size();
    m_targetConcurrency =
        pending >= kMultiAgentThreshold ? kMaxConcurrentAgents : 1;
}

bool MemoryExtractor::hasPendingPassNotes(QHash<QString, Note> *pending) const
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

bool MemoryExtractor::resolveProvider(Provider *provider, QString *error) const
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

void MemoryExtractor::pump()
{
    m_pumpScheduled = false;
    if (m_retryPending)
        return;
    if (!m_passActive) {
        if (m_queuedOrder.isEmpty() && m_workQueue.isEmpty() && m_jobs.isEmpty()
            && m_inFlight.isEmpty())
            return;
        m_passActive = true;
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

bool MemoryExtractor::prepareNextNote()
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
            }
            continue;
        }

        NoteJob job;
        job.note = note;
        job.hash = hash;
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
            m_workQueue.append(WorkRef{note.id, index});
        return true;
    }
    return false;
}

MemoryExtractionInput MemoryExtractor::inputFor(const NoteJob &job, const Chunk &chunk) const
{
    MemoryExtractionInput input;
    input.key = chunk.key;
    input.title = job.note.displayTitle().left(120);
    input.text = chunk.text;
    input.createdAt = job.note.createdAt;
    input.updatedAt = job.note.updatedAt;
    input.chunkIndex = chunk.index;
    input.chunkCount = chunk.count;
    return input;
}

QList<MemoryExtractor::BatchRef> MemoryExtractor::buildBatch()
{
    QList<BatchRef> refs;
    QList<MemoryExtractionInput> inputs;
    QHash<QString, QString> verifiedHashes;

    while (refs.size() < kMaxBatchItems) {
        bool sizeLimited = false;
        while (!m_workQueue.isEmpty() && refs.size() < kMaxBatchItems) {
            const WorkRef ref = m_workQueue.first();
            const auto jobIt = m_jobs.constFind(ref.noteId);
            if (jobIt == m_jobs.constEnd() || ref.chunkIndex < 0
                || ref.chunkIndex >= jobIt->chunks.size()) {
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
            refs.append(BatchRef{chunk.key, ref.noteId, ref.chunkIndex});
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

void MemoryExtractor::sendBatch(const QList<BatchRef> &refs, const Provider &provider)
{
    InFlightBatch batch;
    batch.requestId = ++m_nextRequestId;
    batch.refs = refs;
    batch.inputs = m_batchInputs;
    m_batchInputs.clear();
    const QString payload = memoryExtractionUserPayload(batch.inputs);
    m_inFlight.append(batch);
    m_client->sendRaw(batch.requestId, memoryExtractionSystemPrompt(), payload,
                      provider.baseUrl, provider.apiKey, provider.model);
}

int MemoryExtractor::inFlightIndex(quint64 requestId) const
{
    for (int i = 0; i < m_inFlight.size(); ++i) {
        if (m_inFlight.at(i).requestId == requestId)
            return i;
    }
    return -1;
}

void MemoryExtractor::abortActiveRequests()
{
    m_inFlight.clear();
    if (m_client)
        m_client->cancelAll();
}

void MemoryExtractor::requestRetryOrFinish()
{
    if (!m_inFlight.isEmpty())
        return;
    if (m_retryableError && m_retryRound < kMaxAutoRetryRounds && scheduleAutoRetry())
        return;
    finishPass();
}

bool MemoryExtractor::scheduleAutoRetry()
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

void MemoryExtractor::onRetryTimeout()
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

void MemoryExtractor::recordBatchFailures(const QList<BatchRef> &refs, const QString &message,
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

void MemoryExtractor::onRawFailed(quint64 requestId, AiError error, const QString &message)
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

    qWarning() << "DNote: memory extraction batch failed:" << message;
    recordBatchFailures(refs, message, QDateTime::currentDateTime());
    m_retryableError = isRetryableError(error);
    abortActiveRequests();
    clearWork();
    emit changed();
    requestRetryOrFinish();
}

void MemoryExtractor::onRawFinished(quint64 requestId, const QString &content)
{
    const int index = inFlightIndex(requestId);
    if (index < 0)
        return;
    const InFlightBatch batch = m_inFlight.takeAt(index);
    const QList<BatchRef> refs = batch.refs;
    const QDateTime now = QDateTime::currentDateTime();

    QStringList expectedKeys;
    expectedKeys.reserve(refs.size());
    QStringList noteIds;
    for (const BatchRef &ref : refs) {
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
        recordBatchFailures(refs, message, now);
        for (const QString &noteId : noteIds)
            m_jobs.remove(noteId);
        emit changed();
        schedulePump();
        return;
    }

    for (const QString &noteId : noteIds) {
        auto jobIt = m_jobs.find(noteId);
        if (jobIt == m_jobs.end())
            continue;
        NoteJob &job = jobIt.value();
        bool failed = false;
        QString failure;
        for (const BatchRef &ref : refs) {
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
        }
        m_jobs.erase(jobIt);
    }
    emit changed();
    schedulePump();
}

QStringList MemoryExtractor::splitText(const QString &text)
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

QList<MemoryItem> MemoryExtractor::buildItems(const NoteJob &job)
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

void MemoryExtractor::finishPass()
{
    if (!m_passActive)
        return;
    resetPassState();
    emit changed();
    emit finished();
}
