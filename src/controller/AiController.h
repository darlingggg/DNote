#pragma once

#include "ai/AiSelectionStore.h"
#include "ai/AiTypes.h"
#include "ai/OpenCodeConfig.h"

#include <QObject>
#include <QString>

class AiClient;

/**
 * @brief Resolves OpenCode configuration and runs AI text actions.
 */
class AiController : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates the controller and its asynchronous client.
     */
    explicit AiController(QObject *parent = nullptr);

    /**
     * @brief Overrides the OpenCode config path (used by tests).
     */
    void setOpenCodeConfigPath(const QString &path);

    /**
     * @brief Overrides the ai.json selection path (used by tests).
     */
    void setSelectionStorePath(const QString &path);

    /**
     * @brief Loads available providers from the current OpenCode config.
     */
    QList<OpenCodeProvider> availableProviders(QString *error = nullptr) const;

    /**
     * @brief Loads the persisted provider/model selection.
     */
    bool selection(AiSelection *selection, QString *error = nullptr) const;

    /**
     * @brief Persists the non-sensitive provider/model selection.
     */
    bool saveSelection(const QString &provider, const QString &model,
                       QString *error = nullptr);

    /**
     * @brief Starts one translate or translate-explain request.
     * @return Request identifier echoed by finished/failed.
     */
    quint64 request(AiAction action, const QString &text);

    /**
     * @brief Cancels an in-flight request.
     */
    void cancel(quint64 requestId);

    /**
     * @brief Cancels all in-flight requests.
     */
    void cancelAll();

signals:
    /**
     * @brief Emitted when a request returns content.
     */
    void finished(quint64 requestId, AiAction action, const QString &markdown);

    /**
     * @brief Emitted when request configuration or transport fails.
     */
    void failed(quint64 requestId, AiAction action, AiError error, const QString &message);

private:
    void deferFailure(quint64 requestId, AiAction action, AiError error,
                      const QString &message);

    AiClient *m_client = nullptr;
    QString m_configPath;
    QString m_selectionPath;
    quint64 m_nextRequestId = 0;
};
