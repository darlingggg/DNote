#include "AiClient.h"

#include "ai/AiPrompts.h"
#include "ai/OpenCodeConfig.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

namespace {

constexpr int kMaxInputCharacters = 20000;
constexpr qint64 kMaxResponseBytes = 1024 * 1024;

QString errorSummary(const QByteArray &body)
{
    const QJsonDocument document = QJsonDocument::fromJson(body);
    if (!document.isObject())
        return QString();
    const QJsonValue error = document.object().value(QStringLiteral("error"));
    QString message;
    if (error.isObject())
        message = error.toObject().value(QStringLiteral("message")).toString();
    else if (error.isString())
        message = error.toString();
    message = message.simplified();
    if (message.isEmpty())
        return QString();
    if (message.size() > 160)
        message = message.left(160) + QStringLiteral("…");
    return QStringLiteral("：") + message;
}

} // namespace

AiClient::AiClient(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{
}

void AiClient::setTimeoutMs(int timeoutMs)
{
    m_timeoutMs = qMax(1, timeoutMs);
}

void AiClient::send(quint64 requestId, AiAction action, const QString &text,
                    const QString &baseUrl, const QString &apiKey, const QString &model)
{
    sendInternal(requestId, action, false, aiSystemPrompt(action), text, baseUrl, apiKey,
                 model);
}

void AiClient::sendRaw(quint64 requestId, const QString &systemPrompt, const QString &text,
                       const QString &baseUrl, const QString &apiKey, const QString &model)
{
    sendInternal(requestId, AiAction::Translate, true, systemPrompt, text, baseUrl, apiKey,
                 model);
}

void AiClient::sendInternal(quint64 requestId, AiAction action, bool raw,
                            const QString &systemPrompt, const QString &text,
                            const QString &baseUrl, const QString &apiKey, const QString &model)
{
    auto failNow = [this, requestId, action, raw](AiError error, const QString &message) {
        QTimer::singleShot(0, this, [this, requestId, action, raw, error, message] {
            if (raw)
                emit rawFailed(requestId, error, message);
            else
                emit failed(requestId, action, error, message);
        });
    };
    if (text.trimmed().isEmpty()) {
        failNow(AiError::Input, QStringLiteral("没有可处理的内容"));
        return;
    }
    if (text.size() > kMaxInputCharacters) {
        failNow(AiError::Input, QStringLiteral("内容超过 20,000 字符上限"));
        return;
    }
    if (model.trimmed().isEmpty()) {
        failNow(AiError::Configuration, QStringLiteral("模型为空，请检查 OpenCode 配置"));
        return;
    }
    QString urlError;
    const QString endpoint = OpenCodeConfig::chatCompletionsUrl(baseUrl, &urlError);
    if (endpoint.isEmpty()) {
        failNow(AiError::Configuration, urlError);
        return;
    }

    QJsonObject systemMessage;
    systemMessage.insert(QStringLiteral("role"), QStringLiteral("system"));
    systemMessage.insert(QStringLiteral("content"), systemPrompt);
    QJsonObject userMessage;
    userMessage.insert(QStringLiteral("role"), QStringLiteral("user"));
    userMessage.insert(QStringLiteral("content"), text);
    QJsonArray messages;
    messages.append(systemMessage);
    messages.append(userMessage);
    QJsonObject body;
    body.insert(QStringLiteral("model"), model);
    body.insert(QStringLiteral("messages"), messages);

    QNetworkRequest request{QUrl(endpoint)};
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QByteArrayLiteral("application/json"));
    if (!apiKey.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());
    request.setRawHeader("User-Agent", QByteArrayLiteral("DNote"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);

    QNetworkReply *reply =
        m_manager->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    Pending pending;
    pending.action = action;
    pending.raw = raw;
    m_pending.insert(requestId, pending);
    m_replies.insert(reply, requestId);

    auto *timer = new QTimer(reply);
    timer->setSingleShot(true);
    timer->setInterval(m_timeoutMs);
    connect(timer, &QTimer::timeout, this, [this, reply] {
        const auto replyIt = m_replies.constFind(reply);
        if (replyIt == m_replies.constEnd())
            return;
        auto pendingIt = m_pending.find(replyIt.value());
        if (pendingIt == m_pending.end())
            return;
        pendingIt->timedOut = true;
        reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, reply](qint64 received, qint64) {
                if (received <= kMaxResponseBytes)
                    return;
                const auto replyIt = m_replies.constFind(reply);
                if (replyIt == m_replies.constEnd())
                    return;
                auto pendingIt = m_pending.find(replyIt.value());
                if (pendingIt == m_pending.end())
                    return;
                pendingIt->tooLarge = true;
                reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply] { onReplyFinished(reply); });
    timer->start();
}

void AiClient::cancel(quint64 requestId)
{
    if (requestId == 0)
        return;
    auto pendingIt = m_pending.find(requestId);
    if (pendingIt != m_pending.end())
        pendingIt->cancelled = true;
    QNetworkReply *target = nullptr;
    for (auto it = m_replies.constBegin(); it != m_replies.constEnd(); ++it) {
        if (it.value() == requestId && it.key()) {
            target = it.key();
            break;
        }
    }
    if (target)
        target->abort();
}

void AiClient::cancelAll()
{
    // abort() may synchronously emit finished() and erase hash entries, so
    // snapshot the replies before aborting any of them.
    const QList<quint64> pendingIds = m_pending.keys();
    for (quint64 requestId : pendingIds)
        m_pending[requestId].cancelled = true;
    const QList<QNetworkReply *> replies = m_replies.keys();
    for (QNetworkReply *reply : replies) {
        if (reply && m_replies.contains(reply))
            reply->abort();
    }
}

void AiClient::onReplyFinished(QNetworkReply *reply)
{
    if (!reply)
        return;
    const auto replyIt = m_replies.find(reply);
    if (replyIt == m_replies.end()) {
        reply->deleteLater();
        return;
    }
    const quint64 requestId = replyIt.value();
    m_replies.erase(replyIt);
    const auto pendingIt = m_pending.find(requestId);
    if (pendingIt == m_pending.end()) {
        reply->deleteLater();
        return;
    }
    const Pending pending = pendingIt.value();
    m_pending.erase(pendingIt);

    QByteArray responseBody;
    if (reply->isOpen() && reply->isReadable())
        responseBody = reply->readAll();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkErrorString = reply->errorString();
    reply->deleteLater();

    auto fail = [this, requestId, pending](AiError error, const QString &message) {
        if (pending.raw)
            emit rawFailed(requestId, error, message);
        else
            emit failed(requestId, pending.action, error, message);
    };
    if (pending.cancelled) {
        fail(AiError::Cancelled, QStringLiteral("已取消"));
        return;
    }
    if (pending.timedOut) {
        fail(AiError::Timeout, QStringLiteral("请求超时，请检查网络后重试"));
        return;
    }
    if (pending.tooLarge) {
        fail(AiError::Protocol, QStringLiteral("响应内容过大"));
        return;
    }
    if (status >= 300 && status < 400) {
        fail(AiError::Redirect, QStringLiteral("服务端返回重定向，请检查 Base URL"));
        return;
    }
    if (status == 401 || status == 403) {
        fail(AiError::Auth, QStringLiteral("认证失败，请检查 OpenCode 配置中的 API Key"));
        return;
    }
    if (status == 404) {
        fail(AiError::NotFound, QStringLiteral("接口地址或模型不存在，请检查 OpenCode 配置"));
        return;
    }
    if (status == 429) {
        fail(AiError::RateLimit, QStringLiteral("请求过于频繁或额度不足，请稍后重试"));
        return;
    }
    if (status >= 500) {
        fail(AiError::Server, QStringLiteral("服务端错误（HTTP %1）%2")
                                  .arg(status)
                                  .arg(errorSummary(responseBody)));
        return;
    }
    if (status == 0 || networkError != QNetworkReply::NoError) {
        if (networkError == QNetworkReply::OperationCanceledError && pending.cancelled) {
            fail(AiError::Cancelled, QStringLiteral("已取消"));
            return;
        }
        fail(AiError::Network, QStringLiteral("网络请求失败：%1").arg(networkErrorString));
        return;
    }
    if (status != 200) {
        fail(AiError::Server, QStringLiteral("请求失败（HTTP %1）%2")
                                  .arg(status)
                                  .arg(errorSummary(responseBody)));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(responseBody, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        fail(AiError::Protocol, QStringLiteral("响应格式异常，无法解析 JSON"));
        return;
    }
    const QJsonArray choices =
        document.object().value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty() || !choices.first().isObject()) {
        fail(AiError::Protocol, QStringLiteral("响应格式异常：缺少 choices%1")
                                    .arg(errorSummary(responseBody)));
        return;
    }
    const QJsonValue contentValue = choices.first()
                                        .toObject()
                                        .value(QStringLiteral("message"))
                                        .toObject()
                                        .value(QStringLiteral("content"));
    if (!contentValue.isString()) {
        fail(AiError::Protocol, QStringLiteral("响应格式异常：缺少消息内容"));
        return;
    }
    const QString content = contentValue.toString();
    if (content.trimmed().isEmpty()) {
        fail(AiError::Protocol, QStringLiteral("模型返回了空内容"));
        return;
    }
    if (pending.raw)
        emit rawFinished(requestId, content);
    else
        emit finished(requestId, pending.action, content);
}
