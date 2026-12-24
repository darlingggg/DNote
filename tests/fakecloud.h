#pragma once

#include "mockhttpserver.h"
#include "sync/CloudSnapshotCodec.h"

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QString>
#include <QUuid>

namespace fakecloud {

QByteArray errorJson(const QString &code, const QString &message, qint64 currentRevision = -1)
{
    QJsonObject errorObject;
    errorObject.insert(QStringLiteral("code"), code);
    errorObject.insert(QStringLiteral("message"), message);
    if (currentRevision >= 0) {
        QJsonObject details;
        details.insert(QStringLiteral("currentRevision"), static_cast<double>(currentRevision));
        errorObject.insert(QStringLiteral("details"), details);
    }
    QJsonObject root;
    root.insert(QStringLiteral("error"), errorObject);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

MockResponse jsonResponse(int status, const QJsonObject &object)
{
    MockResponse response;
    response.status = status;
    response.body = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return response;
}

MockResponse errorResponse(int status, const QString &code, const QString &message,
                           qint64 currentRevision = -1)
{
    MockResponse response;
    response.status = status;
    response.body = errorJson(code, message, currentRevision);
    return response;
}

QJsonObject userJson(const QString &id, const QString &username, const QString &createdAt)
{
    QJsonObject user;
    user.insert(QStringLiteral("id"), id);
    user.insert(QStringLiteral("username"), username);
    user.insert(QStringLiteral("createdAt"), createdAt);
    return user;
}

QMap<QString, QString> parseHeaders(const QByteArray &rawHeaders)
{
    QMap<QString, QString> headers;
    const QList<QByteArray> lines = rawHeaders.split('\n');
    for (const QByteArray &rawLine : lines) {
        const QByteArray line = rawLine.trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        headers.insert(QString::fromUtf8(line.left(colon)).trimmed().toLower(),
                       QString::fromUtf8(line.mid(colon + 1)).trimmed());
    }
    return headers;
}

QJsonObject parseJsonBody(const QByteArray &body)
{
    return QJsonDocument::fromJson(body).object();
}

QJsonObject countsJson(const QByteArray &manifest)
{
    const QJsonObject manifestObject = parseJsonBody(manifest);
    QJsonObject counts;
    counts.insert(QStringLiteral("notes"), manifestObject.value(QStringLiteral("notes")).toArray().size());
    counts.insert(QStringLiteral("noteProcessing"),
                  manifestObject.value(QStringLiteral("noteProcessing")).toArray().size());
    counts.insert(QStringLiteral("memories"),
                  manifestObject.value(QStringLiteral("memories")).toArray().size());
    counts.insert(QStringLiteral("attachments"),
                  manifestObject.value(QStringLiteral("attachments")).toArray().size());
    return counts;
}

struct FakeCloud
{
    QHash<QString, QString> passwords;
    QHash<QString, QString> userIds;
    QHash<QString, QString> createdAts;
    QHash<QString, QString> tokens; // token -> username
    QHash<QString, QHash<QString, QByteArray>> blobs;
    QHash<QString, QByteArray> snapshots;
    QHash<QString, qint64> revisions;
    QHash<QString, QString> snapshotShas;
    QHash<QString, QString> snapshotUpdated;
    int tokenCounter = 0;
    int delayedStatusMs = 0;
    int requestCount = 0;

    bool authorize(const QMap<QString, QString> &headers, QString *username)
    {
        const QString authorization = headers.value(QStringLiteral("authorization"));
        if (!authorization.startsWith(QStringLiteral("Bearer "), Qt::CaseInsensitive))
            return false;
        const QString token = authorization.mid(7);
        if (!tokens.contains(token))
            return false;
        *username = tokens.value(token);
        return true;
    }

    MockResponse handle(const MockHttpServer &server, const QByteArray &body)
    {
        ++requestCount;
        const QList<QByteArray> requestParts = server.lastRequestLine.split(' ');
        const QString method = QString::fromUtf8(requestParts.value(0));
        const QString path = QString::fromUtf8(requestParts.value(1));
        const QMap<QString, QString> headers = parseHeaders(server.lastRequestHeaders);

        if (method == QLatin1String("POST") && path == QLatin1String("/api/v1/auth/register")) {
            const QJsonObject request = parseJsonBody(body);
            const QString username = request.value(QStringLiteral("username")).toString().toLower();
            const QString password = request.value(QStringLiteral("password")).toString();
            if (username.size() < 3 || username.size() > 32)
                return errorResponse(400, QStringLiteral("invalid_username"), QStringLiteral("用户名无效"));
            if (password.toUtf8().size() < 8)
                return errorResponse(400, QStringLiteral("invalid_password"), QStringLiteral("密码长度不足"));
            if (passwords.contains(username))
                return errorResponse(409, QStringLiteral("username_taken"), QStringLiteral("用户名已存在"));
            passwords.insert(username, password);
            userIds.insert(username, QUuid::createUuid().toString(QUuid::WithoutBraces));
            createdAts.insert(username, QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
            QJsonObject root;
            root.insert(QStringLiteral("user"), userJson(userIds.value(username), username,
                                                          createdAts.value(username)));
            return jsonResponse(201, root);
        }
        if (method == QLatin1String("POST") && path == QLatin1String("/api/v1/auth/login")) {
            const QJsonObject request = parseJsonBody(body);
            const QString username = request.value(QStringLiteral("username")).toString().toLower();
            const QString password = request.value(QStringLiteral("password")).toString();
            if (username == QLatin1String("redir")) {
                MockResponse response;
                response.status = 302;
                response.location = "http://127.0.0.1/redirected";
                return response;
            }
            if (!passwords.contains(username) || passwords.value(username) != password)
                return errorResponse(401, QStringLiteral("invalid_credentials"),
                                     QStringLiteral("账号或密码错误"));
            const QString token = QStringLiteral("token-%1-%2")
                                      .arg(username)
                                      .arg(++tokenCounter);
            tokens.insert(token, username);
            QJsonObject root;
            root.insert(QStringLiteral("token"), token);
            root.insert(QStringLiteral("expiresAt"),
                        QDateTime::currentDateTimeUtc().addDays(30).toString(Qt::ISODate));
            root.insert(QStringLiteral("user"), userJson(userIds.value(username), username,
                                                          createdAts.value(username)));
            return jsonResponse(200, root);
        }
        if (method == QLatin1String("POST") && path == QLatin1String("/api/v1/auth/logout")) {
            QString username;
            if (!authorize(headers, &username))
                return errorResponse(401, QStringLiteral("unauthorized"), QStringLiteral("登录已失效"));
            const QString authorization = headers.value(QStringLiteral("authorization"));
            tokens.remove(authorization.mid(7));
            MockResponse response;
            response.status = 204;
            return response;
        }
        if (method == QLatin1String("GET") && path == QLatin1String("/api/v1/sync/status")) {
            QString username;
            if (!authorize(headers, &username))
                return errorResponse(401, QStringLiteral("unauthorized"), QStringLiteral("登录已失效"));
            qint64 blobBytes = 0;
            const QHash<QString, QByteArray> userBlobs = blobs.value(username);
            for (const QByteArray &blob : userBlobs)
                blobBytes += blob.size();
            QJsonObject counts;
            counts.insert(QStringLiteral("notes"), 0);
            counts.insert(QStringLiteral("noteProcessing"), 0);
            counts.insert(QStringLiteral("memories"), 0);
            counts.insert(QStringLiteral("attachments"), 0);
            QJsonObject root;
            const bool has = snapshots.contains(username);
            root.insert(QStringLiteral("revision"),
                        static_cast<double>(revisions.value(username, 0)));
            root.insert(QStringLiteral("hasSnapshot"), has);
            root.insert(QStringLiteral("updatedAt"), snapshotUpdated.value(username));
            root.insert(QStringLiteral("sha256"), snapshotShas.value(username));
            if (has)
                counts = countsJson(snapshots.value(username));
            root.insert(QStringLiteral("counts"), counts);
            root.insert(QStringLiteral("blobBytes"), static_cast<double>(blobBytes));
            MockResponse response = jsonResponse(200, root);
            response.delayMs = delayedStatusMs;
            return response;
        }
        if (method == QLatin1String("GET") && path == QLatin1String("/api/v1/sync/snapshot")) {
            QString username;
            if (!authorize(headers, &username))
                return errorResponse(401, QStringLiteral("unauthorized"), QStringLiteral("登录已失效"));
            if (!snapshots.contains(username))
                return errorResponse(404, QStringLiteral("no_snapshot"), QStringLiteral("暂无快照"));
            MockResponse response;
            response.status = 200;
            response.body = snapshots.value(username);
            response.headers.append({QByteArrayLiteral("X-Dnote-Revision"),
                                     QByteArray::number(revisions.value(username))});
            response.headers.append({QByteArrayLiteral("X-Dnote-Sha256"),
                                     snapshotShas.value(username).toUtf8()});
            response.headers.append({QByteArrayLiteral("X-Dnote-Updated-At"),
                                     snapshotUpdated.value(username).toUtf8()});
            return response;
        }
        if (method == QLatin1String("PUT") && path == QLatin1String("/api/v1/sync/snapshot")) {
            QString username;
            if (!authorize(headers, &username))
                return errorResponse(401, QStringLiteral("unauthorized"), QStringLiteral("登录已失效"));
            bool ok = false;
            const qint64 base = headers.value(QStringLiteral("x-dnote-base-revision"))
                                    .toLongLong(&ok);
            if (headers.value(QStringLiteral("x-dnote-base-revision")).isEmpty() || !ok) {
                return errorResponse(400, QStringLiteral("invalid_base_revision"),
                                     QStringLiteral("缺少基准版本"));
            }
            const qint64 current = revisions.value(username, 0);
            if (base != current)
                return errorResponse(409, QStringLiteral("revision_conflict"),
                                     QStringLiteral("云端快照版本已变化"), current);
            const QJsonObject manifest = parseJsonBody(body);
            QSet<QString> referenced;
            const QJsonArray attachments = manifest.value(QStringLiteral("attachments")).toArray();
            for (const QJsonValue &value : attachments)
                referenced.insert(value.toObject().value(QStringLiteral("sha256")).toString());
            QHash<QString, QByteArray> userBlobs = blobs.value(username);
            for (auto it = userBlobs.begin(); it != userBlobs.end();) {
                if (!referenced.contains(it.key()))
                    it = userBlobs.erase(it);
                else
                    ++it;
            }
            blobs.insert(username, userBlobs);
            const qint64 nextRevision = current + 1;
            const QString updated = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            revisions.insert(username, nextRevision);
            snapshots.insert(username, body);
            snapshotShas.insert(username, CloudSnapshotCodec::sha256Hex(body));
            snapshotUpdated.insert(username, updated);
            qint64 blobBytes = 0;
            for (const QByteArray &blob : userBlobs)
                blobBytes += blob.size();
            QJsonObject root;
            root.insert(QStringLiteral("revision"), static_cast<double>(nextRevision));
            root.insert(QStringLiteral("updatedAt"), updated);
            root.insert(QStringLiteral("sha256"), snapshotShas.value(username));
            root.insert(QStringLiteral("counts"), countsJson(body));
            root.insert(QStringLiteral("blobBytes"), static_cast<double>(blobBytes));
            return jsonResponse(200, root);
        }
        if (path.startsWith(QStringLiteral("/api/v1/blobs/"))) {
            QString username;
            if (!authorize(headers, &username))
                return errorResponse(401, QStringLiteral("unauthorized"), QStringLiteral("登录已失效"));
            const QString sha = path.mid(QStringLiteral("/api/v1/blobs/").size());
            QHash<QString, QByteArray> userBlobs = blobs.value(username);
            if (method == QLatin1String("HEAD")) {
                MockResponse response;
                response.status = userBlobs.contains(sha) ? 200 : 404;
                if (response.status == 200)
                    response.headers.append({QByteArrayLiteral("X-Dnote-Sha256"), sha.toUtf8()});
                return response;
            }
            if (method == QLatin1String("PUT")) {
                if (CloudSnapshotCodec::sha256Hex(body) != sha)
                    return errorResponse(400, QStringLiteral("hash_mismatch"),
                                         QStringLiteral("内容哈希不匹配"));
                const bool existed = userBlobs.contains(sha);
                if (!existed)
                    userBlobs.insert(sha, body);
                blobs.insert(username, userBlobs);
                QJsonObject root;
                root.insert(QStringLiteral("sha256"), sha);
                root.insert(QStringLiteral("size"), static_cast<double>(body.size()));
                return jsonResponse(existed ? 200 : 201, root);
            }
            if (method == QLatin1String("GET")) {
                if (!userBlobs.contains(sha))
                    return errorResponse(404, QStringLiteral("blob_not_found"),
                                         QStringLiteral("附件不存在"));
                MockResponse response;
                response.status = 200;
                response.body = userBlobs.value(sha);
                return response;
            }
        }
        return errorResponse(404, QStringLiteral("not_found"), QStringLiteral("接口不存在"));
    }
};

} // namespace fakecloud
