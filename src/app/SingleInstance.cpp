#include "SingleInstance.h"

#include <QDebug>
#include <QLocalServer>
#include <QLocalSocket>

namespace {

// One command line is tiny; never buffer more than this from a single peer.
constexpr int MaxCommandBytes = 4096;
constexpr int MaxCommandsPerConnection = 16;

} // namespace

SingleInstance::SingleInstance(const QString &key, QObject *parent)
    : QObject(parent)
    , m_key(key)
{
}

bool SingleInstance::acquire()
{
    const auto instanceAnswers = [this] {
        QLocalSocket probe;
        probe.connectToServer(m_key);
        return probe.waitForConnected(250);
    };

    if (instanceAnswers())
        return false;

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (m_server->listen(m_key)) {
        connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::handleConnection);
        return true;
    }

    // Nothing answered the probe, so the socket file is most likely left over
    // from a crashed instance. A live instance may have started in the
    // meantime, so probe again before deleting anything: removing its socket
    // would let two primary instances run and overwrite each other's notes.
    if (instanceAnswers())
        return false;
    qWarning() << "DNote: removing stale single-instance socket" << m_key;
    QLocalServer::removeServer(m_key);
    if (!m_server->listen(m_key)) {
        qWarning() << "DNote: cannot listen on single-instance socket" << m_key
                   << m_server->errorString();
        return false;
    }
    connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::handleConnection);
    return true;
}

bool SingleInstance::notifyExisting(const QString &command)
{
    QLocalSocket socket;
    socket.connectToServer(m_key);
    if (!socket.waitForConnected(500))
        return false;
    const QByteArray payload = command.toUtf8() + '\n';
    if (socket.write(payload) != payload.size())
        return false;
    socket.flush();
    socket.waitForBytesWritten(500);
    socket.disconnectFromServer();
    return true;
}

void SingleInstance::handleConnection()
{
    while (m_server->hasPendingConnections()) {
        QLocalSocket *socket = m_server->nextPendingConnection();
        connect(socket, &QLocalSocket::disconnected, socket, &QLocalSocket::deleteLater);
        // Read asynchronously: a blocking wait would freeze the GUI thread and
        // silently drop commands from a slow peer.
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            const QByteArray buffer = socket->read(MaxCommandBytes);
            const int lastNewline = buffer.lastIndexOf('\n');
            if (lastNewline < 0)
                return; // wait for the rest of the line
            const QList<QByteArray> lines = buffer.left(lastNewline + 1).split('\n');
            for (int i = 0; i < lines.size() && i < MaxCommandsPerConnection; ++i) {
                const QString command = QString::fromUtf8(lines.at(i)).trimmed();
                if (!command.isEmpty())
                    emit commandReceived(command);
            }
            socket->disconnectFromServer();
        });
    }
}
