#include "WebBridge.h"

#include <QJsonDocument>
#include <QJsonParseError>

BridgeResult BridgeResult::success(const QJsonValue &value)
{
    BridgeResult result;
    result.ok = true;
    result.result = value;
    return result;
}

BridgeResult BridgeResult::failure(const QString &message)
{
    BridgeResult result;
    result.ok = false;
    result.error = message;
    return result;
}

WebBridge::WebBridge(QObject *parent)
    : QObject(parent)
{
}

void WebBridge::request(const QString &id, const QString &method, const QString &paramsJson)
{
    QJsonObject params;
    if (!paramsJson.trimmed().isEmpty()) {
        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(paramsJson.toUtf8(), &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) {
            emit reply(id, false, QStringLiteral("{\"error\":\"参数格式错误\"}"));
            return;
        }
        params = document.object();
    }

    const BridgeResult result = handle(method, params);
    QJsonObject envelope;
    if (result.ok)
        envelope.insert(QStringLiteral("result"), result.result);
    else
        envelope.insert(QStringLiteral("error"), result.error.isEmpty() ? QStringLiteral("操作失败") : result.error);
    emit reply(id, result.ok, QString::fromUtf8(QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
}

void WebBridge::sendEvent(const QString &event, const QJsonObject &payload)
{
    emit notify(event, QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)));
}
