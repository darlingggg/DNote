#pragma once

#include "sync/CloudTypes.h"

#include <QObject>
#include <QString>

#include <atomic>
#include <memory>

class CloudWorker;
class QThread;

/**
 * @brief Asynchronous facade over DNote cloud auth and snapshot operations.
 *
 * All network, snapshot building and local restore work runs on a dedicated
 * worker thread; results and progress are delivered back to the UI thread.
 */
class CloudSyncService : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates the worker thread and registers metatypes.
     */
    explicit CloudSyncService(QObject *parent = nullptr);

    /**
     * @brief Cancels any operation and joins the worker thread.
     */
    ~CloudSyncService() override;

    /**
     * @brief Validates and normalizes a cloud server base URL.
     *
     * HTTPS is required for every non-loopback address; plain HTTP is allowed
     * only for localhost/loopback hosts (tests and local debugging).
     */
    static bool normalizeServerUrl(const QString &input, QString *normalized,
                                   QString *error = nullptr);

    /**
     * @brief Logs in with username and password.
     */
    void login(const QString &serverUrl, const QString &username, const QString &password);

    /**
     * @brief Registers a new account, then logs in with the same credentials.
     */
    void registerAccount(const QString &serverUrl, const QString &username,
                         const QString &password);

    /**
     * @brief Revokes the current cloud token.
     */
    void logout(const QString &serverUrl, const QString &token);

    /**
     * @brief Exports and uploads a snapshot.
     * @param baseRevision Last successfully uploaded revision tracked locally.
     * @param overwrite When true, overwrite the latest server revision.
     */
    void uploadSnapshot(const QString &serverUrl, const QString &token,
                        const QString &storeRoot, qint64 baseRevision, bool overwrite);

    /**
     * @brief Downloads and restores the latest snapshot into storeRoot.
     */
    void restoreSnapshot(const QString &serverUrl, const QString &token,
                         const QString &storeRoot);

    /**
     * @brief Requests cancellation of the current operation.
     */
    void cancel();

signals:
    /**
     * @brief Emitted after login or register+login finishes.
     * @param action "login" or "register".
     */
    void authFinished(const QString &action, bool ok, const CloudAuthSession &session,
                      const CloudError &error);

    /**
     * @brief Emitted after logout finishes.
     */
    void logoutFinished(bool ok, const CloudError &error);

    /**
     * @brief Emitted after snapshot upload finishes.
     */
    void uploadFinished(bool ok, const CloudUploadResult &result, const CloudError &error);

    /**
     * @brief Emitted after snapshot restore finishes.
     */
    void restoreFinished(bool ok, const CloudRestoreResult &result, const CloudError &error);

    /**
     * @brief Human-readable progress/status updates from the worker thread.
     */
    void progressChanged(const QString &message);

    /**
     * @brief Emitted when the current operation enters a non-cancellable phase.
     */
    void cancelEnabledChanged(bool enabled);

private:
    QThread *m_thread = nullptr;
    CloudWorker *m_worker = nullptr;
    std::shared_ptr<std::atomic_bool> m_cancel;
};
