#pragma once

#include "ai/AiTypes.h"

#include <QHash>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

/**
 * @brief Asynchronous OpenAI Chat Completions client for one request at a time.
 */
class AiClient : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates the network manager.
     */
    explicit AiClient(QObject *parent = nullptr);

    /**
     * @brief Sets the per-request timeout in milliseconds.
     */
    void setTimeoutMs(int timeoutMs);

    /**
     * @brief Starts one chat completion request.
     * @param requestId Caller-chosen identifier echoed by the signals.
     * @param action Prompt action to perform.
     * @param text Selected plain text sent to the model.
     * @param baseUrl OpenAI-compatible base URL from OpenCode configuration.
     * @param apiKey API key read from OpenCode configuration.
     * @param model Model identifier.
     */
    void send(quint64 requestId, AiAction action, const QString &text,
              const QString &baseUrl, const QString &apiKey, const QString &model);

    /**
     * @brief Starts one chat completion with a caller-provided system prompt.
     *
     * Uses the same validation, timeout, cancellation and response limits as
     * send(), but reports through rawFinished/rawFailed so background tasks do
     * not share the user-facing action signal contract.
     */
    void sendRaw(quint64 requestId, const QString &systemPrompt, const QString &text,
                 const QString &baseUrl, const QString &apiKey, const QString &model);

    /**
     * @brief Cancels one in-flight request.
     */
    void cancel(quint64 requestId);

    /**
     * @brief Cancels every in-flight request.
     */
    void cancelAll();

signals:
    /**
     * @brief Emitted when a request returned Markdown/plain content.
     */
    void finished(quint64 requestId, AiAction action, const QString &markdown);

    /**
     * @brief Emitted when a request failed or was cancelled.
     */
    void failed(quint64 requestId, AiAction action, AiError error, const QString &message);

    /**
     * @brief Emitted when a sendRaw() request returned content.
     */
    void rawFinished(quint64 requestId, const QString &markdown);

    /**
     * @brief Emitted when a sendRaw() request failed or was cancelled.
     */
    void rawFailed(quint64 requestId, AiError error, const QString &message);

private:
    struct Pending
    {
        AiAction action = AiAction::TranslateExplain;
        bool raw = false;
        bool cancelled = false;
        bool timedOut = false;
        bool tooLarge = false;
    };

    void sendInternal(quint64 requestId, AiAction action, bool raw,
                      const QString &systemPrompt, const QString &text,
                      const QString &baseUrl, const QString &apiKey, const QString &model);
    void onReplyFinished(QNetworkReply *reply);

    QNetworkAccessManager *m_manager = nullptr;
    QHash<quint64, Pending> m_pending;
    QHash<QNetworkReply *, quint64> m_replies;
    int m_timeoutMs = 30000;
};
