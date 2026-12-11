#pragma once

#include <QObject>

class QLocalServer;

/**
 * @brief Single-instance guard and command channel.
 */
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates a guard for the given local socket key.
     * @param key Unique per-user socket name.
     */
    explicit SingleInstance(const QString &key, QObject *parent = nullptr);

    /**
     * @brief Tries to become the primary instance.
     * @return false when another instance is already listening.
     */
    bool acquire();

    /**
     * @brief Sends a command to the primary instance.
     * @return true when the command was written.
     */
    bool notifyExisting(const QString &command);

signals:
    /**
     * @brief Emitted on the primary instance for every received command.
     */
    void commandReceived(const QString &command);

private:
    /**
     * @brief Reads and dispatches pending local-socket commands.
     */
    void handleConnection();

    QString m_key;
    QLocalServer *m_server = nullptr;
};
