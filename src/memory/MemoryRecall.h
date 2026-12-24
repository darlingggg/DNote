#pragma once

#include "ai/AiTypes.h"
#include "memory/MemoryQuery.h"

#include <QList>
#include <QObject>
#include <QString>

class AiClient;
class MemoryStore;
struct MemorySearchHit;

/**
 * @brief One source note displayed under a recall answer.
 */
struct RecallSource
{
    int index = 0;       ///< Original 1-based source number used in the answer.
    QString noteId;      ///< Source note UUID.
    QString title;       ///< Note title derived from its plain text.
    QString date;        ///< Event date or note creation date, YYYY-MM-DD.
    QString location;    ///< Source note library folder/category, when available.
    QString snippet;     ///< Short memory snippet shown on the card.
};

/**
 * @brief Searches local memories and asks the configured model to answer.
 *
 * Local parsing and FTS retrieval run first. Only when local retrieval finds
 * nothing is one query-planning request sent; the answer request is only sent
 * when candidate memories exist.
 */
class MemoryRecall : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates a recall controller backed by store.
     */
    explicit MemoryRecall(MemoryStore *store, QObject *parent = nullptr);

    /**
     * @brief Cancels any in-flight request on destruction.
     */
    ~MemoryRecall() override;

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
     * @brief Starts one recall question, replacing any in-flight request.
     */
    void ask(const QString &question);

    /**
     * @brief Cancels the current request without emitting a result.
     */
    void cancel();

    /**
     * @brief Returns the sources associated with the latest completed answer.
     */
    QList<RecallSource> sources() const { return m_sources; }

signals:
    /**
     * @brief Emitted when an answer (or local not-found message) is ready.
     */
    void finished(quint64 requestId, const QString &answerMarkdown);

    /**
     * @brief Emitted when configuration, network or response parsing fails.
     */
    void failed(quint64 requestId, AiError error, const QString &message);

private:
    enum class Stage {
        Idle,
        Planning,
        Answering,
    };

    struct Provider
    {
        QString baseUrl;
        QString apiKey;
        QString model;
    };

    bool resolveProvider(Provider *provider, QString *error) const;
    void beginAnswer(const MemoryQuery &query, const QList<MemorySearchHit> &hits);
    void beginPlanning(const MemoryQuery &query);
    void handlePlannerResponse(const QString &content);
    void finishNotFound();
    void onRawFinished(quint64 requestId, const QString &content);
    void onRawFailed(quint64 requestId, AiError error, const QString &message);

    MemoryStore *m_store = nullptr;
    AiClient *m_client = nullptr;
    QString m_configPath;
    QString m_selectionPath;
    QString m_question;
    MemoryQuery m_localQuery;
    QList<RecallSource> m_sources;
    Stage m_stage = Stage::Idle;
    quint64 m_nextRequestId = 0;
    quint64 m_requestId = 0;
};
