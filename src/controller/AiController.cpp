#include "AiController.h"

#include "ai/AiClient.h"

#include <QTimer>

AiController::AiController(QObject *parent)
    : QObject(parent)
    , m_client(new AiClient(this))
{
    connect(m_client, &AiClient::finished, this, &AiController::finished);
    connect(m_client, &AiClient::failed, this, &AiController::failed);
}

void AiController::setOpenCodeConfigPath(const QString &path)
{
    m_configPath = path;
}

void AiController::setSelectionStorePath(const QString &path)
{
    m_selectionPath = path;
}

QList<OpenCodeProvider> AiController::availableProviders(QString *error) const
{
    const QString path = m_configPath.isEmpty() ? OpenCodeConfig::defaultPath() : m_configPath;
    return OpenCodeConfig::load(path, error);
}

bool AiController::selection(AiSelection *selection, QString *error) const
{
    return AiSelectionStore(m_selectionPath).load(selection, error);
}

bool AiController::saveSelection(const QString &provider, const QString &model,
                                 QString *error)
{
    AiSelection selection;
    selection.provider = provider.trimmed();
    selection.model = model.trimmed();
    return AiSelectionStore(m_selectionPath).save(selection, error);
}

void AiController::deferFailure(quint64 requestId, AiAction action, AiError error,
                                const QString &message)
{
    QTimer::singleShot(0, this, [this, requestId, action, error, message] {
        emit failed(requestId, action, error, message);
    });
}

quint64 AiController::request(AiAction action, const QString &text)
{
    const quint64 requestId = ++m_nextRequestId;

    QString error;
    OpenCodeProvider provider;
    QString model;
    if (!OpenCodeConfig::resolveSelectedProvider(m_configPath, m_selectionPath,
                                                 &provider, &model, &error)) {
        deferFailure(requestId, action, AiError::Configuration, error);
        return requestId;
    }
    m_client->send(requestId, action, text, provider.baseUrl, provider.apiKey, model);
    return requestId;
}

void AiController::cancel(quint64 requestId)
{
    m_client->cancel(requestId);
}

void AiController::cancelAll()
{
    m_client->cancelAll();
}
