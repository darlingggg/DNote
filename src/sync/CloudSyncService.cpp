#include "sync/CloudSyncService.h"

#include "DNoteVersion.h"
#include "sync/CloudSnapshotCodec.h"
#include "sync/CloudSnapshotStore.h"

#include <QDateTime>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMap>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <atomic>
#include <memory>

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

enum class HttpMethod {
    Get,
    Head,
    Put,
    Post,
};

struct HttpResponse {
    bool ok = false;
    int status = 0;
    QByteArray body;
    QMap<QByteArray, QByteArray> headers;
    CloudError error;
};

QString headerValue(const HttpResponse &response, const QByteArray &lowerName)
{
    return QString::fromUtf8(response.headers.value(lowerName.toLower()));
}

bool isLoopbackHost(const QString &host)
{
    const QString lower = host.toLower();
    return lower == QLatin1String("localhost") || lower == QLatin1String("127.0.0.1")
        || lower == QLatin1String("::1");
}

CloudError cancelledError()
{
    CloudError error;
    error.code = QStringLiteral("cancelled");
    error.message = QStringLiteral("操作已取消");
    return error;
}

CloudError networkErrorToCloudError(int status, QNetworkReply::NetworkError networkError,
                                    const QString &text)
{
    CloudError error;
    error.httpStatus = status;
    if (networkError == QNetworkReply::SslHandshakeFailedError) {
        error.code = QStringLiteral("tls");
        error.message = QStringLiteral("HTTPS 证书校验失败：%1").arg(text);
    } else if (networkError == QNetworkReply::TimeoutError) {
        error.code = QStringLiteral("timeout");
        error.message = QStringLiteral("云端请求超时");
    } else if (networkError == QNetworkReply::OperationCanceledError) {
        error = cancelledError();
    } else {
        error.code = QStringLiteral("network");
        error.message = QStringLiteral("无法连接云端：%1").arg(text);
    }
    return error;
}

CloudError errorFromHttp(const HttpResponse &response)
{
    if (response.error.code.isEmpty()) {
        CloudError fallback;
        fallback.code = QStringLiteral("protocol");
        fallback.message = QStringLiteral("云端返回了无法解析的响应");
        fallback.httpStatus = response.status;
        return fallback;
    }
    return response.error;
}

void appendHeader(QMap<QByteArray, QByteArray> *headers, const QByteArray &name,
                  const QByteArray &value)
{
    headers->insert(name, value);
}

QMap<QByteArray, QByteArray> authHeaders(const QString &token)
{
    QMap<QByteArray, QByteArray> headers;
    appendHeader(&headers, QByteArrayLiteral("Authorization"),
                 "Bearer " + token.toUtf8());
    appendHeader(&headers, QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json"));
    return headers;
}

QByteArray compactJson(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

bool parseJsonObject(const QByteArray &body, QJsonObject *object, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, QStringLiteral("JSON 解析失败：%1").arg(parseError.errorString()));
        return false;
    }
    *object = document.object();
    return true;
}

bool parseStatusJson(const QByteArray &body, CloudSnapshotStatus *status, CloudError *error)
{
    QJsonObject object;
    QString parseError;
    if (!parseJsonObject(body, &object, &parseError)) {
        error->code = QStringLiteral("protocol");
        error->message = parseError;
        return false;
    }
    if (!object.value(QStringLiteral("revision")).isDouble()
        || !object.value(QStringLiteral("hasSnapshot")).isBool()) {
        error->code = QStringLiteral("protocol");
        error->message = QStringLiteral("云端状态响应格式错误");
        return false;
    }
    CloudSnapshotStatus result;
    result.revision = static_cast<qint64>(object.value(QStringLiteral("revision")).toDouble());
    result.hasSnapshot = object.value(QStringLiteral("hasSnapshot")).toBool();
    result.updatedAt = object.value(QStringLiteral("updatedAt")).toString();
    result.sha256 = object.value(QStringLiteral("sha256")).toString();
    const QJsonObject counts = object.value(QStringLiteral("counts")).toObject();
    result.notes = counts.value(QStringLiteral("notes")).toInt();
    result.noteProcessing = counts.value(QStringLiteral("noteProcessing")).toInt();
    result.memories = counts.value(QStringLiteral("memories")).toInt();
    result.attachments = counts.value(QStringLiteral("attachments")).toInt();
    if (object.value(QStringLiteral("blobBytes")).isDouble())
        result.blobBytes = static_cast<qint64>(object.value(QStringLiteral("blobBytes")).toDouble());
    *status = result;
    return true;
}

QDateTime parseIsoDateTime(const QString &value)
{
    if (value.isEmpty())
        return QDateTime();
    QDateTime result = QDateTime::fromString(value, Qt::ISODateWithMs);
    if (!result.isValid())
        result = QDateTime::fromString(value, Qt::ISODate);
    return result;
}

HttpResponse performHttp(QNetworkAccessManager &manager, HttpMethod method, const QUrl &url,
                         const QMap<QByteArray, QByteArray> &headers, const QByteArray &body,
                         int timeoutMs, qint64 maxResponseBytes,
                         const std::shared_ptr<std::atomic_bool> &cancel)
{
    HttpResponse result;
    if (cancel && cancel->load()) {
        result.error = cancelledError();
        return result;
    }
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("User-Agent", "DNote-CloudSync/1");
    request.setRawHeader("Accept-Encoding", "identity");
    for (auto it = headers.cbegin(); it != headers.cend(); ++it)
        request.setRawHeader(it.key(), it.value());

    QNetworkReply *reply = nullptr;
    switch (method) {
    case HttpMethod::Get:
        reply = manager.get(request);
        break;
    case HttpMethod::Head:
        reply = manager.head(request);
        break;
    case HttpMethod::Put:
        reply = manager.put(request, body);
        break;
    case HttpMethod::Post:
        reply = manager.post(request, body);
        break;
    }
    if (!reply) {
        result.error.code = QStringLiteral("network");
        result.error.message = QStringLiteral("无法创建网络请求");
        return result;
    }

    bool timedOut = false;
    bool cancelled = false;
    bool tooLarge = false;
    bool finished = false;
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, [&]() {
        finished = true;
        loop.quit();
    });
    QObject::connect(reply, &QNetworkReply::downloadProgress, &loop,
                     [&](qint64 received, qint64) {
                         if (received > maxResponseBytes && !tooLarge) {
                             tooLarge = true;
                             reply->abort();
                             loop.quit();
                         }
                     });
    if (timeoutMs > 0) {
        QTimer::singleShot(timeoutMs, &loop, [&]() {
            if (!finished) {
                timedOut = true;
                reply->abort();
                loop.quit();
            }
        });
    }
    QTimer cancelTimer;
    if (cancel) {
        cancelTimer.setInterval(100);
        QObject::connect(&cancelTimer, &QTimer::timeout, &loop, [&]() {
            if (cancel->load() && !finished) {
                cancelled = true;
                reply->abort();
                loop.quit();
            }
        });
        cancelTimer.start();
    }
    if (!reply->isFinished())
        loop.exec();
    cancelTimer.stop();

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    result.status = status;
    if (cancelled) {
        result.error = cancelledError();
        reply->deleteLater();
        return result;
    }
    if (tooLarge) {
        result.error.code = QStringLiteral("response_too_large");
        result.error.message = QStringLiteral("云端响应超出大小限制");
        result.error.httpStatus = status;
        reply->deleteLater();
        return result;
    }
    if (timedOut) {
        result.error.code = QStringLiteral("timeout");
        result.error.message = QStringLiteral("云端请求超时");
        result.error.httpStatus = status;
        reply->deleteLater();
        return result;
    }

    const QList<QNetworkReply::RawHeaderPair> rawHeaders = reply->rawHeaderPairs();
    for (const QNetworkReply::RawHeaderPair &pair : rawHeaders)
        result.headers.insert(pair.first.toLower(), pair.second);
    result.body = reply->readAll();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkErrorString = reply->errorString();
    reply->deleteLater();

    if (result.body.size() > maxResponseBytes) {
        result.error.code = QStringLiteral("response_too_large");
        result.error.message = QStringLiteral("云端响应超出大小限制");
        result.error.httpStatus = status;
        return result;
    }
    if (status >= 300 && status < 400) {
        result.error.code = QStringLiteral("redirect");
        result.error.message = QStringLiteral("云端地址发生重定向，已拒绝跟随");
        result.error.httpStatus = status;
        return result;
    }
    if (status == 0) {
        result.error = networkErrorToCloudError(0, networkError, networkErrorString);
        return result;
    }
    if (status >= 200 && status < 300) {
        if (networkError != QNetworkReply::NoError) {
            result.error = networkErrorToCloudError(status, networkError,
                                                    networkErrorString);
            return result;
        }
        result.ok = true;
        result.error.clear();
        return result;
    }

    CloudError error;
    error.httpStatus = status;
    QJsonObject errorBody;
    QString parseError;
    if (!result.body.isEmpty() && parseJsonObject(result.body, &errorBody, &parseError)) {
        const QJsonObject errorObject = errorBody.value(QStringLiteral("error")).toObject();
        error.code = errorObject.value(QStringLiteral("code")).toString();
        error.message = errorObject.value(QStringLiteral("message")).toString();
        const QJsonObject details = errorObject.value(QStringLiteral("details")).toObject();
        if (details.value(QStringLiteral("currentRevision")).isDouble()) {
            error.currentRevision = static_cast<qint64>(
                details.value(QStringLiteral("currentRevision")).toDouble());
        }
    }
    if (error.code.isEmpty()) {
        if (status == 401) {
            error.code = QStringLiteral("unauthorized");
            error.message = QStringLiteral("登录已失效，请重新登录");
        } else if (status == 403) {
            error.code = QStringLiteral("forbidden");
            error.message = QStringLiteral("没有权限执行此操作");
        } else if (status == 404) {
            error.code = QStringLiteral("not_found");
            error.message = QStringLiteral("云端资源不存在");
        } else if (status == 409) {
            error.code = QStringLiteral("conflict");
            error.message = QStringLiteral("云端资源版本冲突");
        } else if (status == 413) {
            error.code = QStringLiteral("payload_too_large");
            error.message = QStringLiteral("请求数据超过大小限制");
        } else if (status == 429) {
            error.code = QStringLiteral("rate_limited");
            error.message = QStringLiteral("请求过于频繁，请稍后再试");
        } else {
            error.code = QStringLiteral("http_error");
            error.message = QStringLiteral("云端请求失败（HTTP %1）").arg(status);
        }
    }
    result.error = error;
    return result;
}

} // namespace

class CloudWorker : public QObject
{
    Q_OBJECT
public:
    explicit CloudWorker(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    void doLogin(const QString &serverUrl, const QString &username, const QString &password,
                 std::shared_ptr<std::atomic_bool> cancel);
    void doRegister(const QString &serverUrl, const QString &username, const QString &password,
                    std::shared_ptr<std::atomic_bool> cancel);
    void doLogout(const QString &serverUrl, const QString &token,
                  std::shared_ptr<std::atomic_bool> cancel);
    void doUpload(const QString &serverUrl, const QString &token, const QString &storeRoot,
                  qint64 baseRevision, bool overwrite,
                  std::shared_ptr<std::atomic_bool> cancel);
    void doRestore(const QString &serverUrl, const QString &token, const QString &storeRoot,
                   std::shared_ptr<std::atomic_bool> cancel);

signals:
    void authFinished(const QString &action, bool ok, const CloudAuthSession &session,
                      const CloudError &error);
    void logoutFinished(bool ok, const CloudError &error);
    void uploadFinished(bool ok, const CloudUploadResult &result, const CloudError &error);
    void restoreFinished(bool ok, const CloudRestoreResult &result, const CloudError &error);
    void progressChanged(const QString &message);
    void cancelEnabledChanged(bool enabled);

private:
    bool performLogin(QNetworkAccessManager &manager, const QString &normalized,
                      const QString &username, const QString &password,
                      const std::shared_ptr<std::atomic_bool> &cancel,
                      CloudAuthSession *session, CloudError *error);
};

bool CloudWorker::performLogin(QNetworkAccessManager &manager, const QString &normalized,
                               const QString &username, const QString &password,
                               const std::shared_ptr<std::atomic_bool> &cancel,
                               CloudAuthSession *session, CloudError *error)
{
    if (cancel && cancel->load()) {
        *error = cancelledError();
        return false;
    }
    QJsonObject request;
    request.insert(QStringLiteral("username"), username.trimmed().toLower());
    request.insert(QStringLiteral("password"), password);
    QMap<QByteArray, QByteArray> headers;
    appendHeader(&headers, QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json"));
    appendHeader(&headers, QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json"));
    const HttpResponse response = performHttp(
        manager, HttpMethod::Post, QUrl(normalized + QStringLiteral("/api/v1/auth/login")),
        headers, compactJson(request), 15000, 64 * 1024, cancel);
    if (!response.ok) {
        *error = errorFromHttp(response);
        return false;
    }
    QJsonObject object;
    QString parseError;
    if (!parseJsonObject(response.body, &object, &parseError)) {
        error->code = QStringLiteral("protocol");
        error->message = parseError;
        return false;
    }
    const QString token = object.value(QStringLiteral("token")).toString();
    const QString expiresText = object.value(QStringLiteral("expiresAt")).toString();
    const QJsonObject user = object.value(QStringLiteral("user")).toObject();
    const QDateTime expiresAt = parseIsoDateTime(expiresText);
    if (token.isEmpty() || user.value(QStringLiteral("username")).toString().isEmpty()
        || (!expiresText.isEmpty() && !expiresAt.isValid())) {
        error->code = QStringLiteral("protocol");
        error->message = QStringLiteral("登录响应格式错误");
        return false;
    }
    CloudAuthSession result;
    result.serverUrl = normalized;
    result.username = user.value(QStringLiteral("username")).toString();
    result.token = token;
    result.expiresAt = expiresAt;
    result.userId = user.value(QStringLiteral("id")).toString();
    *session = result;
    error->clear();
    return true;
}

void CloudWorker::doLogin(const QString &serverUrl, const QString &username,
                          const QString &password,
                          std::shared_ptr<std::atomic_bool> cancel)
{
    QString normalized;
    QString urlError;
    if (!CloudSyncService::normalizeServerUrl(serverUrl, &normalized, &urlError)) {
        CloudError error;
        error.code = QStringLiteral("invalid_url");
        error.message = urlError;
        emit authFinished(QStringLiteral("login"), false, CloudAuthSession(), error);
        return;
    }
    QNetworkAccessManager manager;
    // NoteServer is reached directly at its own address; using a desktop
    // proxy for this IP can fail (for example with a local Clash instance).
    manager.setProxy(QNetworkProxy::NoProxy);
    CloudAuthSession session;
    CloudError error;
    if (!performLogin(manager, normalized, username, password, cancel, &session, &error)) {
        emit authFinished(QStringLiteral("login"), false, CloudAuthSession(), error);
        return;
    }
    emit authFinished(QStringLiteral("login"), true, session, CloudError());
}

void CloudWorker::doRegister(const QString &serverUrl, const QString &username,
                             const QString &password,
                             std::shared_ptr<std::atomic_bool> cancel)
{
    QString normalized;
    QString urlError;
    if (!CloudSyncService::normalizeServerUrl(serverUrl, &normalized, &urlError)) {
        CloudError error;
        error.code = QStringLiteral("invalid_url");
        error.message = urlError;
        emit authFinished(QStringLiteral("register"), false, CloudAuthSession(), error);
        return;
    }
    if (cancel && cancel->load()) {
        emit authFinished(QStringLiteral("register"), false, CloudAuthSession(),
                          cancelledError());
        return;
    }
    QNetworkAccessManager manager;
    // NoteServer is reached directly at its own address; using a desktop
    // proxy for this IP can fail (for example with a local Clash instance).
    manager.setProxy(QNetworkProxy::NoProxy);
    QJsonObject request;
    request.insert(QStringLiteral("username"), username.trimmed().toLower());
    request.insert(QStringLiteral("password"), password);
    QMap<QByteArray, QByteArray> headers;
    appendHeader(&headers, QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json"));
    appendHeader(&headers, QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json"));
    const HttpResponse response = performHttp(
        manager, HttpMethod::Post, QUrl(normalized + QStringLiteral("/api/v1/auth/register")),
        headers, compactJson(request), 15000, 64 * 1024, cancel);
    if (!response.ok) {
        emit authFinished(QStringLiteral("register"), false, CloudAuthSession(),
                          errorFromHttp(response));
        return;
    }
    CloudAuthSession session;
    CloudError error;
    if (!performLogin(manager, normalized, username, password, cancel, &session, &error)) {
        emit authFinished(QStringLiteral("register"), false, CloudAuthSession(), error);
        return;
    }
    emit authFinished(QStringLiteral("register"), true, session, CloudError());
}

void CloudWorker::doLogout(const QString &serverUrl, const QString &token,
                           std::shared_ptr<std::atomic_bool> cancel)
{
    QString normalized;
    QString urlError;
    if (!CloudSyncService::normalizeServerUrl(serverUrl, &normalized, &urlError)) {
        CloudError error;
        error.code = QStringLiteral("invalid_url");
        error.message = urlError;
        emit logoutFinished(false, error);
        return;
    }
    QNetworkAccessManager manager;
    // NoteServer is reached directly at its own address; using a desktop
    // proxy for this IP can fail (for example with a local Clash instance).
    manager.setProxy(QNetworkProxy::NoProxy);
    const HttpResponse response = performHttp(
        manager, HttpMethod::Post, QUrl(normalized + QStringLiteral("/api/v1/auth/logout")),
        authHeaders(token), {}, 15000, 64 * 1024, cancel);
    if (!response.ok) {
        emit logoutFinished(false, errorFromHttp(response));
        return;
    }
    emit logoutFinished(true, CloudError());
}

void CloudWorker::doUpload(const QString &serverUrl, const QString &token,
                           const QString &storeRoot, qint64 baseRevision, bool overwrite,
                           std::shared_ptr<std::atomic_bool> cancel)
{
    QString normalized;
    QString urlError;
    if (!CloudSyncService::normalizeServerUrl(serverUrl, &normalized, &urlError)) {
        CloudError error;
        error.code = QStringLiteral("invalid_url");
        error.message = urlError;
        emit uploadFinished(false, CloudUploadResult(), error);
        return;
    }
    QNetworkAccessManager manager;
    // NoteServer is reached directly at its own address; using a desktop
    // proxy for this IP can fail (for example with a local Clash instance).
    manager.setProxy(QNetworkProxy::NoProxy);
    auto fail = [this](const CloudError &error) {
        emit uploadFinished(false, CloudUploadResult(), error);
    };
    if (cancel && cancel->load()) {
        fail(cancelledError());
        return;
    }

    const HttpResponse statusResponse = performHttp(
        manager, HttpMethod::Get, QUrl(normalized + QStringLiteral("/api/v1/sync/status")),
        authHeaders(token), {}, 15000, 64 * 1024, cancel);
    if (!statusResponse.ok) {
        fail(errorFromHttp(statusResponse));
        return;
    }
    CloudSnapshotStatus status;
    CloudError parseError;
    if (!parseStatusJson(statusResponse.body, &status, &parseError)) {
        fail(parseError);
        return;
    }
    if (!overwrite && baseRevision != status.revision) {
        CloudError conflict;
        conflict.code = QStringLiteral("revision_conflict");
        conflict.message = QStringLiteral("云端快照版本已变化");
        conflict.httpStatus = 409;
        conflict.currentRevision = status.revision;
        fail(conflict);
        return;
    }
    const qint64 base = overwrite ? status.revision : baseRevision;

    emit cancelEnabledChanged(true);
    emit progressChanged(QStringLiteral("正在生成本地快照…"));
    CloudExportData data;
    QString exportError;
    if (!CloudSnapshotStore::exportSnapshot(storeRoot, QStringLiteral(DNOTE_VERSION), &data,
                                            &exportError, cancel)) {
        if (cancel && cancel->load()) {
            fail(cancelledError());
            return;
        }
        CloudError error;
        error.code = QStringLiteral("local_export");
        error.message = exportError;
        fail(error);
        return;
    }
    if (cancel && cancel->load()) {
        fail(cancelledError());
        return;
    }

    const int totalBlobs = data.blobs.size();
    for (int i = 0; i < totalBlobs; ++i) {
        if (cancel && cancel->load()) {
            fail(cancelledError());
            return;
        }
        const CloudBlobSource &blob = data.blobs.at(i);
        emit progressChanged(QStringLiteral("正在上传附件 %1/%2").arg(i + 1).arg(totalBlobs));
        const QUrl blobUrl(normalized + QStringLiteral("/api/v1/blobs/") + blob.sha256);
        const HttpResponse head = performHttp(manager, HttpMethod::Head, blobUrl,
                                              authHeaders(token), {}, 15000, 1024, cancel);
        if (cancel && cancel->load()) {
            fail(cancelledError());
            return;
        }
        if (head.ok)
            continue;
        if (head.status != 404) {
            fail(errorFromHttp(head));
            return;
        }
        QFile file(blob.filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            CloudError error;
            error.code = QStringLiteral("local_export");
            error.message = QStringLiteral("无法读取附件 %1：%2")
                                .arg(blob.filePath, file.errorString());
            fail(error);
            return;
        }
        const QByteArray bytes = file.readAll();
        if (bytes.size() != blob.size
            || CloudSnapshotCodec::sha256Hex(bytes) != blob.sha256) {
            CloudError error;
            error.code = QStringLiteral("local_export");
            error.message = QStringLiteral("本地附件在导出后发生变化：%1").arg(blob.filePath);
            fail(error);
            return;
        }
        QMap<QByteArray, QByteArray> headers = authHeaders(token);
        appendHeader(&headers, QByteArrayLiteral("Content-Type"),
                     QByteArrayLiteral("application/octet-stream"));
        const HttpResponse put = performHttp(manager, HttpMethod::Put, blobUrl, headers, bytes,
                                             600000, 64 * 1024, cancel);
        if (cancel && cancel->load()) {
            fail(cancelledError());
            return;
        }
        if (!put.ok) {
            fail(errorFromHttp(put));
            return;
        }
    }

    emit progressChanged(QStringLiteral("正在上传快照…"));
    QMap<QByteArray, QByteArray> snapshotHeaders = authHeaders(token);
    appendHeader(&snapshotHeaders, QByteArrayLiteral("Content-Type"),
                 QByteArrayLiteral("application/json"));
    appendHeader(&snapshotHeaders, QByteArrayLiteral("X-Dnote-Base-Revision"),
                 QByteArray::number(base));
    const HttpResponse put = performHttp(
        manager, HttpMethod::Put, QUrl(normalized + QStringLiteral("/api/v1/sync/snapshot")),
        snapshotHeaders, data.manifestJson, 1800000, 64 * 1024, cancel);
    if (cancel && cancel->load()) {
        fail(cancelledError());
        return;
    }
    if (!put.ok) {
        fail(errorFromHttp(put));
        return;
    }
    QJsonObject object;
    QString jsonError;
    if (!parseJsonObject(put.body, &object, &jsonError)) {
        CloudError error;
        error.code = QStringLiteral("protocol");
        error.message = jsonError;
        fail(error);
        return;
    }
    CloudUploadResult result;
    result.revision = static_cast<qint64>(object.value(QStringLiteral("revision")).toDouble());
    result.updatedAt = object.value(QStringLiteral("updatedAt")).toString();
    result.sha256 = object.value(QStringLiteral("sha256")).toString();
    const QJsonObject counts = object.value(QStringLiteral("counts")).toObject();
    result.notes = counts.value(QStringLiteral("notes")).toInt();
    result.noteProcessing = counts.value(QStringLiteral("noteProcessing")).toInt();
    result.memories = counts.value(QStringLiteral("memories")).toInt();
    result.attachments = counts.value(QStringLiteral("attachments")).toInt();
    if (object.value(QStringLiteral("blobBytes")).isDouble())
        result.blobBytes = static_cast<qint64>(object.value(QStringLiteral("blobBytes")).toDouble());
    if (result.revision != base + 1 || result.sha256 != data.manifestSha256) {
        CloudError error;
        error.code = QStringLiteral("protocol");
        error.message = QStringLiteral("上传响应与本地快照校验不一致");
        fail(error);
        return;
    }
    emit uploadFinished(true, result, CloudError());
}

void CloudWorker::doRestore(const QString &serverUrl, const QString &token,
                            const QString &storeRoot,
                            std::shared_ptr<std::atomic_bool> cancel)
{
    QString normalized;
    QString urlError;
    if (!CloudSyncService::normalizeServerUrl(serverUrl, &normalized, &urlError)) {
        CloudError error;
        error.code = QStringLiteral("invalid_url");
        error.message = urlError;
        emit restoreFinished(false, CloudRestoreResult(), error);
        return;
    }
    QNetworkAccessManager manager;
    // NoteServer is reached directly at its own address; using a desktop
    // proxy for this IP can fail (for example with a local Clash instance).
    manager.setProxy(QNetworkProxy::NoProxy);
    auto fail = [this](const CloudError &error) {
        emit restoreFinished(false, CloudRestoreResult(), error);
    };
    if (cancel && cancel->load()) {
        fail(cancelledError());
        return;
    }

    const HttpResponse statusResponse = performHttp(
        manager, HttpMethod::Get, QUrl(normalized + QStringLiteral("/api/v1/sync/status")),
        authHeaders(token), {}, 15000, 64 * 1024, cancel);
    if (!statusResponse.ok) {
        fail(errorFromHttp(statusResponse));
        return;
    }
    CloudSnapshotStatus status;
    CloudError parseError;
    if (!parseStatusJson(statusResponse.body, &status, &parseError)) {
        fail(parseError);
        return;
    }
    if (!status.hasSnapshot) {
        CloudError error;
        error.code = QStringLiteral("no_snapshot");
        error.message = QStringLiteral("云端还没有可恢复的快照");
        fail(error);
        return;
    }

    emit progressChanged(QStringLiteral("正在下载快照…"));
    QMap<QByteArray, QByteArray> snapshotHeaders = authHeaders(token);
    appendHeader(&snapshotHeaders, QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json"));
    const HttpResponse snapshotResponse = performHttp(
        manager, HttpMethod::Get, QUrl(normalized + QStringLiteral("/api/v1/sync/snapshot")),
        snapshotHeaders, {}, 1800000, CloudMaxSnapshotBytes, cancel);
    if (cancel && cancel->load()) {
        fail(cancelledError());
        return;
    }
    if (!snapshotResponse.ok) {
        fail(errorFromHttp(snapshotResponse));
        return;
    }
    const QString headerSha = headerValue(snapshotResponse, QByteArrayLiteral("x-dnote-sha256"));
    const QString actualSha = CloudSnapshotCodec::sha256Hex(snapshotResponse.body);
    if (headerSha.isEmpty() || headerSha.toLower() != actualSha) {
        CloudError error;
        error.code = QStringLiteral("protocol");
        error.message = QStringLiteral("下载的快照校验和不一致");
        fail(error);
        return;
    }
    bool revisionOk = false;
    const qint64 revision = headerValue(snapshotResponse, QByteArrayLiteral("x-dnote-revision"))
                                .toLongLong(&revisionOk);
    if (!revisionOk || revision <= 0) {
        CloudError error;
        error.code = QStringLiteral("protocol");
        error.message = QStringLiteral("云端快照版本号无效");
        fail(error);
        return;
    }
    const QString updatedAt = headerValue(snapshotResponse, QByteArrayLiteral("x-dnote-updated-at"));
    CloudSnapshot snapshot;
    QString manifestError;
    if (!CloudSnapshotCodec::parseManifest(snapshotResponse.body, &snapshot, &manifestError)) {
        CloudError error;
        error.code = QStringLiteral("protocol");
        error.message = manifestError;
        fail(error);
        return;
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        CloudError error;
        error.code = QStringLiteral("local_restore");
        error.message = QStringLiteral("无法创建临时附件目录");
        fail(error);
        return;
    }
    QHash<QString, qint64> shaSizes;
    for (const CloudAttachment &attachment : snapshot.attachments) {
        if (!shaSizes.contains(attachment.sha256))
            shaSizes.insert(attachment.sha256, attachment.size);
    }
    QHash<QString, QString> blobFiles;
    const int totalBlobs = shaSizes.size();
    int index = 0;
    for (auto it = shaSizes.cbegin(); it != shaSizes.cend(); ++it, ++index) {
        if (cancel && cancel->load()) {
            fail(cancelledError());
            return;
        }
        const QString sha = it.key();
        const qint64 expectedSize = it.value();
        emit progressChanged(QStringLiteral("正在下载附件 %1/%2").arg(index + 1).arg(totalBlobs));
        QMap<QByteArray, QByteArray> blobHeaders = authHeaders(token);
        appendHeader(&blobHeaders, QByteArrayLiteral("Accept"),
                     QByteArrayLiteral("application/octet-stream"));
        const HttpResponse blobResponse = performHttp(
            manager, HttpMethod::Get, QUrl(normalized + QStringLiteral("/api/v1/blobs/") + sha),
            blobHeaders, {}, 600000, CloudMaxAttachmentBytes, cancel);
        if (cancel && cancel->load()) {
            fail(cancelledError());
            return;
        }
        if (!blobResponse.ok) {
            fail(errorFromHttp(blobResponse));
            return;
        }
        if (blobResponse.body.size() != expectedSize
            || CloudSnapshotCodec::sha256Hex(blobResponse.body) != sha) {
            CloudError error;
            error.code = QStringLiteral("protocol");
            error.message = QStringLiteral("下载的附件 %1 校验失败").arg(sha);
            fail(error);
            return;
        }
        const QString path = tempDir.path() + QLatin1Char('/') + sha;
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || file.write(blobResponse.body) != blobResponse.body.size() || !file.flush()) {
            CloudError error;
            error.code = QStringLiteral("local_restore");
            error.message = QStringLiteral("无法写入临时附件：%1").arg(file.errorString());
            fail(error);
            return;
        }
        file.close();
#ifndef Q_OS_WIN
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
        blobFiles.insert(sha, path);
    }

    if (cancel && cancel->load()) {
        fail(cancelledError());
        return;
    }
    emit cancelEnabledChanged(false);
    emit progressChanged(QStringLiteral("正在恢复本地数据（此阶段不可取消）…"));
    QString backupPath;
    QString restoreError;
    const bool restored = CloudSnapshotStore::restoreSnapshot(
        storeRoot, snapshot, blobFiles, &backupPath, &restoreError, cancel);
    emit cancelEnabledChanged(true);
    if (!restored) {
        if (cancel && cancel->load()) {
            fail(cancelledError());
            return;
        }
        CloudError error;
        error.code = QStringLiteral("local_restore");
        error.message = restoreError;
        fail(error);
        return;
    }
    CloudRestoreResult result;
    result.revision = revision;
    result.updatedAt = updatedAt;
    result.backupPath = backupPath;
    result.notes = snapshot.notes.size();
    result.noteProcessing = snapshot.processing.size();
    result.memories = snapshot.memories.size();
    result.attachments = snapshot.attachments.size();
    emit restoreFinished(true, result, CloudError());
}

CloudSyncService::CloudSyncService(QObject *parent)
    : QObject(parent)
    , m_cancel(std::make_shared<std::atomic_bool>(false))
{
    qRegisterMetaType<CloudError>("CloudError");
    qRegisterMetaType<CloudAuthSession>("CloudAuthSession");
    qRegisterMetaType<CloudUploadResult>("CloudUploadResult");
    qRegisterMetaType<CloudRestoreResult>("CloudRestoreResult");

    m_thread = new QThread(this);
    m_worker = new CloudWorker;
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &CloudWorker::authFinished, this, &CloudSyncService::authFinished);
    connect(m_worker, &CloudWorker::logoutFinished, this, &CloudSyncService::logoutFinished);
    connect(m_worker, &CloudWorker::uploadFinished, this, &CloudSyncService::uploadFinished);
    connect(m_worker, &CloudWorker::restoreFinished, this, &CloudSyncService::restoreFinished);
    connect(m_worker, &CloudWorker::progressChanged, this, &CloudSyncService::progressChanged);
    connect(m_worker, &CloudWorker::cancelEnabledChanged, this,
            &CloudSyncService::cancelEnabledChanged);
    m_thread->start();
}

CloudSyncService::~CloudSyncService()
{
    if (m_cancel)
        m_cancel->store(true);
    if (m_thread) {
        m_thread->quit();
        if (!m_thread->wait(5000)) {
            qWarning() << "DNote: cloud worker is still stopping after cancel";
            m_thread->wait();
        }
    }
}

bool CloudSyncService::normalizeServerUrl(const QString &input, QString *normalized,
                                          QString *error)
{
    setError(error, QString());
    QString trimmed = input.trimmed();
    while (trimmed.endsWith(QLatin1Char('/')))
        trimmed.chop(1);
    if (trimmed.isEmpty()) {
        setError(error, QStringLiteral("请填写云端服务器地址"));
        return false;
    }
    const QUrl url(trimmed, QUrl::StrictMode);
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        setError(error, QStringLiteral("云端服务器地址无效"));
        return false;
    }
    if (!url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()) {
        setError(error, QStringLiteral("云端服务器地址不能包含认证信息、查询参数或片段"));
        return false;
    }
    const QString path = url.path();
    if (!path.isEmpty() && path != QLatin1String("/")) {
        setError(error, QStringLiteral("云端服务器地址只支持根地址"));
        return false;
    }
    const QString scheme = url.scheme().toLower();
    const QString host = url.host().toLower();
    if (scheme != QLatin1String("https")
        && !(scheme == QLatin1String("http") && isLoopbackHost(host))) {
        setError(error, QStringLiteral("云端服务器地址必须使用 HTTPS（本机回环地址除外）"));
        return false;
    }
    QString result = scheme + QStringLiteral("://");
    if (host.contains(QLatin1Char(':')))
        result += QLatin1Char('[') + host + QLatin1Char(']');
    else
        result += host;
    if (url.port() != -1)
        result += QLatin1Char(':') + QString::number(url.port());
    if (normalized)
        *normalized = result;
    return true;
}

void CloudSyncService::login(const QString &serverUrl, const QString &username,
                             const QString &password)
{
    m_cancel->store(false);
    auto cancel = m_cancel;
    CloudWorker *worker = m_worker;
    QMetaObject::invokeMethod(
        worker,
        [worker, serverUrl, username, password, cancel]() {
            worker->doLogin(serverUrl, username, password, cancel);
        },
        Qt::QueuedConnection);
}

void CloudSyncService::registerAccount(const QString &serverUrl, const QString &username,
                                       const QString &password)
{
    m_cancel->store(false);
    auto cancel = m_cancel;
    CloudWorker *worker = m_worker;
    QMetaObject::invokeMethod(
        worker,
        [worker, serverUrl, username, password, cancel]() {
            worker->doRegister(serverUrl, username, password, cancel);
        },
        Qt::QueuedConnection);
}

void CloudSyncService::logout(const QString &serverUrl, const QString &token)
{
    m_cancel->store(false);
    auto cancel = m_cancel;
    CloudWorker *worker = m_worker;
    QMetaObject::invokeMethod(
        worker,
        [worker, serverUrl, token, cancel]() {
            worker->doLogout(serverUrl, token, cancel);
        },
        Qt::QueuedConnection);
}

void CloudSyncService::uploadSnapshot(const QString &serverUrl, const QString &token,
                                      const QString &storeRoot, qint64 baseRevision,
                                      bool overwrite)
{
    m_cancel->store(false);
    auto cancel = m_cancel;
    CloudWorker *worker = m_worker;
    QMetaObject::invokeMethod(
        worker,
        [worker, serverUrl, token, storeRoot, baseRevision, overwrite, cancel]() {
            worker->doUpload(serverUrl, token, storeRoot, baseRevision, overwrite, cancel);
        },
        Qt::QueuedConnection);
}

void CloudSyncService::restoreSnapshot(const QString &serverUrl, const QString &token,
                                       const QString &storeRoot)
{
    m_cancel->store(false);
    auto cancel = m_cancel;
    CloudWorker *worker = m_worker;
    QMetaObject::invokeMethod(
        worker,
        [worker, serverUrl, token, storeRoot, cancel]() {
            worker->doRestore(serverUrl, token, storeRoot, cancel);
        },
        Qt::QueuedConnection);
}

void CloudSyncService::cancel()
{
    m_cancel->store(true);
}

#include "CloudSyncService.moc"
