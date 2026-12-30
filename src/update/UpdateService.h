#pragma once

#include "update/UpdateTypes.h"

#include <QByteArray>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

class QNetworkReply;
class QTimer;

/**
 * @brief Asynchronous update check and package download service.
 */
class UpdateService : public QObject
{
    Q_OBJECT
public:
    explicit UpdateService(QObject *parent = nullptr);
    ~UpdateService() override;

    /**
     * @brief Returns the manifest platform token for the running build.
     */
    static QString currentPlatform();

    /**
     * @brief Returns the manifest architecture token for the running build.
     */
    static QString currentArch();

    /**
     * @brief Checks the NoteServer manifest for a newer version.
     */
    void checkForUpdates(const QString &serverUrl, const QString &currentVersion,
                         const QString &platform, const QString &arch,
                         const QString &channel);

    /**
     * @brief Downloads and verifies the package described by info.
     * @param downloadDirectory Optional target directory; defaults to temp/DNote-updates.
     */
    void downloadPackage(const UpdateInfo &info, const QString &downloadDirectory = QString());

    /**
     * @brief Cancels the active check or download.
     */
    void cancel();

    /**
     * @brief Overrides the network timeout used by tests; milliseconds.
     *
     * For checks this is the total request timeout. For downloads it is the
     * idle timeout between received chunks, so long downloads can complete
     * as long as data keeps arriving.
     */
    void setTimeoutMs(int timeoutMs);

    /**
     * @brief Returns true while a check or download is running.
     */
    bool isBusy() const;

    /**
     * @brief Returns the directory used when no download directory is given.
     */
    static QString defaultDownloadDirectory();

signals:
    /**
     * @brief Emitted when a manifest check finishes.
     */
    void checkFinished(UpdateCheckResult result, const UpdateInfo &info,
                       const UpdateError &error);

    /**
     * @brief Emitted as package bytes are received.
     */
    void downloadProgress(qint64 received, qint64 total);

    /**
     * @brief Emitted when a package download finishes; filePath is empty on error.
     */
    void downloadFinished(const QString &filePath, const UpdateError &error);

private:
    enum class Operation { None, Check, Download };

    QNetworkRequest makeRequest(const QUrl &url) const;
    void startTimeout(Operation operation);
    void stopTimeout();
    void handleCheckFinished(QNetworkReply *reply);
    void handleDownloadFinished(QNetworkReply *reply);
    void failDownload(const QString &code, const QString &message, int httpStatus = 0);
    void resetOperation();
    void cleanupPartialDownload();

    QNetworkAccessManager *m_manager = nullptr;
    QTimer *m_timeoutTimer = nullptr;
    QPointer<QNetworkReply> m_reply;
    QFile *m_file = nullptr;

    Operation m_operation = Operation::None;
    int m_timeoutMs = 15000;
    int m_downloadTimeoutMs = 30000;
    int m_activeTimeoutMs = 15000;
    bool m_cancelled = false;
    bool m_timedOut = false;
    bool m_tooLarge = false;
    bool m_sizeExceeded = false;

    QString m_currentVersion;
    QString m_platform;
    QString m_arch;
    QString m_channel;
    QByteArray m_checkBody;

    UpdateInfo m_downloadInfo;
    QString m_downloadPath;
    qint64 m_expectedSize = 0;
    qint64 m_received = 0;
};
