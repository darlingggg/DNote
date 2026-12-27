#pragma once

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QSharedPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <functional>

struct MockResponse
{
    int status = 200;
    QByteArray body;
    QByteArray location;
    int delayMs = 0;
    QList<QPair<QByteArray, QByteArray>> headers;
    int chunkSize = 0;
    int chunkDelayMs = 0;
};

class MockHttpServer : public QObject
{
public:
    explicit MockHttpServer(QObject *parent = nullptr)
        : QObject(parent)
        , m_server(new QTcpServer(this))
    {
        connect(m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server->nextPendingConnection()) {
                auto buffer = QSharedPointer<QByteArray>::create();
                auto replied = QSharedPointer<bool>::create(false);
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, this,
                        [this, socket, buffer, replied] {
                            if (*replied)
                                return;
                            *buffer += socket->readAll();
                            const int headerEnd = buffer->indexOf("\r\n\r\n");
                            if (headerEnd < 0)
                                return;
                            const QByteArray headerBlock = buffer->left(headerEnd);
                            int contentLength = 0;
                            const QList<QByteArray> lines = headerBlock.split('\n');
                            for (const QByteArray &rawLine : lines) {
                                const QByteArray line = rawLine.trimmed();
                                if (line.toLower().startsWith("content-length:")) {
                                    contentLength = line.mid(15).trimmed().toInt();
                                    break;
                                }
                            }
                            const int total = headerEnd + 4 + contentLength;
                            if (buffer->size() < total)
                                return;
                            *replied = true;
                            requests.append(buffer->left(total));
                            lastRequestLine = lines.isEmpty() ? QByteArray() : lines.first().trimmed();
                            lastRequestHeaders = headerBlock;
                            lastRequestBody = buffer->mid(headerEnd + 4, contentLength);
                            const bool isHead = lastRequestLine.startsWith("HEAD ");
                            const MockResponse spec =
                                responder ? responder(lastRequestBody) : response;
                            sendResponse(socket, spec, isHead);
                        });
            }
        });
    }

    bool listen() { return m_server->listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return m_server->serverPort(); }

    QList<QByteArray> requests;
    QByteArray lastRequestLine;
    QByteArray lastRequestHeaders;
    QByteArray lastRequestBody;
    MockResponse response;
    std::function<MockResponse(const QByteArray &)> responder;

private:
    void sendResponse(QTcpSocket *socket, const MockResponse &spec, bool isHead)
    {
        QPointer<QTcpSocket> target(socket);
        const auto write = [this, target, spec, isHead] {
            if (!target || target->state() != QAbstractSocket::ConnectedState)
                return;
            QByteArray reason;
            switch (spec.status) {
            case 200: reason = "OK"; break;
            case 201: reason = "Created"; break;
            case 204: reason = "No Content"; break;
            case 302: reason = "Found"; break;
            case 400: reason = "Bad Request"; break;
            case 401: reason = "Unauthorized"; break;
            case 403: reason = "Forbidden"; break;
            case 404: reason = "Not Found"; break;
            case 409: reason = "Conflict"; break;
            case 413: reason = "Payload Too Large"; break;
            case 429: reason = "Too Many Requests"; break;
            case 500: reason = "Internal Server Error"; break;
            default: reason = "Status"; break;
            }
            QByteArray response;
            response += "HTTP/1.1 " + QByteArray::number(spec.status) + " " + reason + "\r\n";
            response += "Content-Type: application/json\r\n";
            if (!spec.location.isEmpty())
                response += "Location: " + spec.location + "\r\n";
            for (const QPair<QByteArray, QByteArray> &header : spec.headers)
                response += header.first + ": " + header.second + "\r\n";
            response += "Content-Length: " + QByteArray::number(spec.body.size()) + "\r\n";
            response += "Connection: close\r\n\r\n";
            target->write(response);
            const bool chunked = !isHead && spec.chunkSize > 0 && spec.chunkDelayMs > 0
                && !spec.body.isEmpty();
            if (!chunked) {
                if (!isHead)
                    target->write(spec.body);
                target->flush();
                target->disconnectFromHost();
                return;
            }
            // Trickle the body so tests can exercise download idle timeouts
            // and timeout resets on progress.
            struct ChunkState {
                int offset = 0;
            };
            auto state = QSharedPointer<ChunkState>::create();
            QTimer *timer = new QTimer(target.data());
            timer->setInterval(spec.chunkDelayMs);
            connect(timer, &QTimer::timeout, this, [target, spec, state, timer] {
                if (!target || target->state() != QAbstractSocket::ConnectedState) {
                    timer->stop();
                    return;
                }
                if (state->offset >= spec.body.size()) {
                    timer->stop();
                    target->flush();
                    target->disconnectFromHost();
                    return;
                }
                const QByteArray chunk = spec.body.mid(state->offset, spec.chunkSize);
                target->write(chunk);
                target->flush();
                state->offset += chunk.size();
            });
            timer->start();
            target->flush();
        };
        if (spec.delayMs > 0)
            QTimer::singleShot(spec.delayMs, this, write);
        else
            write();
    }

    QTcpServer *m_server = nullptr;
};

inline QString apiSuccessBody(const QString &content)
{
    QJsonObject message;
    message.insert(QStringLiteral("role"), QStringLiteral("assistant"));
    message.insert(QStringLiteral("content"), content);
    QJsonObject choice;
    choice.insert(QStringLiteral("message"), message);
    QJsonArray choices;
    choices.append(choice);
    QJsonObject root;
    root.insert(QStringLiteral("choices"), choices);
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

inline QJsonObject requestJson(const MockHttpServer &server)
{
    return QJsonDocument::fromJson(server.lastRequestBody).object();
}
