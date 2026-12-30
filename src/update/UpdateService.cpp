#include "update/UpdateService.h"

#include "update/UpdateManifestParser.h"
#include "update/UpdatePackageVerifier.h"
#include "update/VersionComparator.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

namespace {

QString networkErrorMessage(int status, QNetworkReply::NetworkError networkError,
                            const QString &errorString)
{
    switch (networkError) {
    case QNetworkReply::SslHandshakeFailedError:
        return QStringLiteral("HTTPS 证书校验失败");
    case QNetworkReply::TimeoutError:
        return QStringLiteral("网络请求超时");
    case QNetworkReply::OperationCanceledError:
        return QStringLiteral("网络请求已取消");
    case QNetworkReply::HostNotFoundError:
        return QStringLiteral("无法解析更新服务器地址");
    case QNetworkReply::ConnectionRefusedError:
        return QStringLiteral("更新服务器拒绝连接");
    default:
        if (status > 0)
            return QStringLiteral("网络请求失败（HTTP %1）").arg(status);
        return errorString.isEmpty() ? QStringLiteral("网络请求失败") : errorString;
    }
}

UpdateError makeError(const QString &code, const QString &message, int status = 0)
{
    UpdateError error;
    error.code = code;
    error.message = message;
    error.httpStatus = status;
    return error;
}

} // namespace

UpdateService::UpdateService(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_timeoutTimer(new QTimer(this))
{
    // NoteServer is reached directly at its own address; a desktop proxy for
    // this IP can fail (for example with a local Clash instance), so update
    // checks and downloads mirror CloudSyncService and bypass any proxy.
    m_manager->setProxy(QNetworkProxy::NoProxy);
    qRegisterMetaType<UpdateInfo>("UpdateInfo");
    qRegisterMetaType<UpdateError>("UpdateError");
    qRegisterMetaType<UpdateCheckResult>("UpdateCheckResult");
    m_timeoutTimer->setSingleShot(true);
    connect(m_timeoutTimer, &QTimer::timeout, this, [this] {
        if (!m_reply)
            return;
        m_timedOut = true;
        m_reply->abort();
    });
}

UpdateService::~UpdateService()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply.clear();
    }
    cleanupPartialDownload();
}

QString UpdateService::currentPlatform()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("linux");
#else
    return QStringLiteral("unknown");
#endif
}

QString UpdateService::currentArch()
{
    const QString cpu = QSysInfo::currentCpuArchitecture();
#if defined(Q_OS_WIN)
    if (cpu == QLatin1String("x86_64"))
        return QStringLiteral("x64");
    if (cpu == QLatin1String("arm64"))
        return QStringLiteral("arm64");
    if (cpu == QLatin1String("i386"))
        return QStringLiteral("x86");
#else
    if (cpu == QLatin1String("x86_64"))
        return QStringLiteral("amd64");
    if (cpu == QLatin1String("arm64"))
        return QStringLiteral("arm64");
    if (cpu == QLatin1String("i386"))
        return QStringLiteral("i386");
#endif
    return cpu;
}

QString UpdateService::defaultDownloadDirectory()
{
    return QDir(QDir::tempPath()).filePath(QStringLiteral("DNote-updates"));
}

void UpdateService::setTimeoutMs(int timeoutMs)
{
    m_timeoutMs = qMax(1, timeoutMs);
    m_downloadTimeoutMs = m_timeoutMs;
}

bool UpdateService::isBusy() const
{
    return m_operation != Operation::None;
}

QNetworkRequest UpdateService::makeRequest(const QUrl &url) const
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(5);
    request.setRawHeader("User-Agent", "DNote-Updater/1");
    request.setRawHeader("Accept-Encoding", "identity");
    return request;
}

void UpdateService::startTimeout(Operation operation)
{
    m_timedOut = false;
    m_activeTimeoutMs = operation == Operation::Download ? m_downloadTimeoutMs : m_timeoutMs;
    m_timeoutTimer->start(m_activeTimeoutMs);
}

void UpdateService::stopTimeout()
{
    m_timeoutTimer->stop();
}

void UpdateService::resetOperation()
{
    stopTimeout();
    m_operation = Operation::None;
    m_cancelled = false;
    m_timedOut = false;
    m_tooLarge = false;
    m_sizeExceeded = false;
    m_checkBody.clear();
    if (m_file) {
        m_file->close();
        delete m_file;
        m_file = nullptr;
    }
}

void UpdateService::cleanupPartialDownload()
{
    if (m_file) {
        m_file->close();
        delete m_file;
        m_file = nullptr;
    }
    if (!m_downloadPath.isEmpty() && QFile::exists(m_downloadPath))
        QFile::remove(m_downloadPath);
    m_downloadPath.clear();
}

void UpdateService::failDownload(const QString &code, const QString &message, int httpStatus)
{
    cleanupPartialDownload();
    emit downloadFinished(QString(), makeError(code, message, httpStatus));
}

void UpdateService::cancel()
{
    if (!m_reply)
        return;
    m_cancelled = true;
    m_reply->abort();
}

void UpdateService::checkForUpdates(const QString &serverUrl, const QString &currentVersion,
                                    const QString &platform, const QString &arch,
                                    const QString &channel)
{
    if (isBusy()) {
        cancel();
        return;
    }
    m_operation = Operation::Check;
    m_cancelled = false;
    m_timedOut = false;
    m_tooLarge = false;
    m_checkBody.clear();
    m_currentVersion = currentVersion;
    m_platform = platform;
    m_arch = arch;
    m_channel = channel;

    QString urlError;
    const QUrl url = UpdateManifestParser::latestUrl(serverUrl, platform, arch, channel,
                                                     &urlError);
    if (!url.isValid()) {
        resetOperation();
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(QStringLiteral("invalid_url"), urlError));
        return;
    }

    QNetworkReply *reply = m_manager->get(makeRequest(url));
    m_reply = reply;
    startTimeout(Operation::Check);

    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (m_operation != Operation::Check || reply != m_reply)
            return;
        m_checkBody.append(reply->readAll());
        if (m_checkBody.size() > UpdateManifestParser::MaxManifestBytes && !m_tooLarge) {
            m_tooLarge = true;
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply != m_reply)
            return;
        handleCheckFinished(reply);
    });
}

void UpdateService::handleCheckFinished(QNetworkReply *reply)
{
    if (m_operation != Operation::Check) {
        reply->deleteLater();
        return;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkErrorString = reply->errorString();
    if (!m_cancelled && !m_timedOut && !m_tooLarge && reply->bytesAvailable() > 0) {
        m_checkBody.append(reply->readAll());
        if (m_checkBody.size() > UpdateManifestParser::MaxManifestBytes)
            m_tooLarge = true;
    }
    m_reply.clear();
    reply->disconnect(this);
    reply->deleteLater();

    const bool cancelled = m_cancelled;
    const bool timedOut = m_timedOut;
    const bool tooLarge = m_tooLarge || m_checkBody.size() > UpdateManifestParser::MaxManifestBytes;
    const QString version = m_currentVersion;
    const QString platform = m_platform;
    const QString arch = m_arch;
    const QString channel = m_channel;
    const QByteArray body = m_checkBody;
    resetOperation();

    if (cancelled) {
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(QStringLiteral("cancelled"),
                                     QStringLiteral("已取消检查更新")));
        return;
    }
    if (tooLarge) {
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(QStringLiteral("response_too_large"),
                                     QStringLiteral("更新清单响应超过大小限制"), status));
        return;
    }
    if (timedOut) {
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(QStringLiteral("timeout"),
                                     QStringLiteral("检查更新超时"), status));
        return;
    }
    if (networkError == QNetworkReply::SslHandshakeFailedError) {
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(QStringLiteral("network"),
                                     networkErrorMessage(status, networkError,
                                                         networkErrorString),
                                     status));
        return;
    }
    if (status >= 300 && status < 400) {
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(QStringLiteral("redirect"),
                                     QStringLiteral("更新服务器重定向次数过多或地址不安全"),
                                     status));
        return;
    }
    if (status == 0) {
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(QStringLiteral("network"),
                                     networkErrorMessage(status, networkError,
                                                         networkErrorString)));
        return;
    }
    if (status < 200 || status >= 300 || networkError != QNetworkReply::NoError) {
        const QString message = status < 200 || status >= 300
            ? QStringLiteral("更新服务器返回 HTTP %1").arg(status)
            : networkErrorMessage(status, networkError, networkErrorString);
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(),
                           makeError(status < 200 || status >= 300
                                         ? QStringLiteral("http_status")
                                         : QStringLiteral("network"),
                                     message, status));
        return;
    }

    UpdateInfo info;
    UpdateError parseError;
    if (!UpdateManifestParser::parse(body, platform, arch, channel, &info, &parseError)) {
        emit checkFinished(UpdateCheckResult::Error, UpdateInfo(), parseError);
        return;
    }
    if (VersionComparator::isNewer(info.version, version))
        emit checkFinished(UpdateCheckResult::UpdateAvailable, info, UpdateError());
    else
        emit checkFinished(UpdateCheckResult::UpToDate, info, UpdateError());
}

void UpdateService::downloadPackage(const UpdateInfo &info, const QString &downloadDirectory)
{
    if (isBusy()) {
        emit downloadFinished(QString(),
                              makeError(QStringLiteral("busy"),
                                        QStringLiteral("已有更新操作正在进行")));
        return;
    }
    QString urlError;
    const QUrl url(info.downloadUrl, QUrl::StrictMode);
    if (!UpdateManifestParser::isAllowedDownloadUrl(url, &urlError)) {
        emit downloadFinished(QString(), makeError(QStringLiteral("invalid_url"), urlError));
        return;
    }
    if (!UpdatePackageVerifier::isValidSha256(info.sha256)) {
        emit downloadFinished(QString(),
                              makeError(QStringLiteral("invalid_sha256"),
                                        QStringLiteral("更新包 SHA-256 格式无效")));
        return;
    }
    if (info.packageSize <= 0 || info.packageSize > UpdateManifestParser::MaxPackageBytes) {
        emit downloadFinished(QString(),
                              makeError(QStringLiteral("invalid_size"),
                                        QStringLiteral("更新包大小无效")));
        return;
    }

    m_operation = Operation::Download;
    m_cancelled = false;
    m_timedOut = false;
    m_sizeExceeded = false;
    m_downloadInfo = info;
    m_expectedSize = info.packageSize;
    m_received = 0;

    QString directory = downloadDirectory;
    if (directory.isEmpty())
        directory = defaultDownloadDirectory();
    if (!QDir().mkpath(directory)) {
        resetOperation();
        emit downloadFinished(QString(),
                              makeError(QStringLiteral("io"),
                                        QStringLiteral("无法创建更新下载目录")));
        return;
    }
    const QString fallback = QStringLiteral("DNote-%1-update.bin").arg(info.version);
    const QString fileName = UpdatePackageVerifier::safeFileName(info.downloadUrl, fallback);
    const QString targetPath = QDir(directory).filePath(fileName);
    const QString baseDir = QDir(directory).absolutePath();
    const QString targetAbsolute = QFileInfo(targetPath).absoluteFilePath();
    if (targetAbsolute != baseDir
        && !targetAbsolute.startsWith(baseDir + QLatin1Char('/'))) {
        resetOperation();
        emit downloadFinished(QString(),
                              makeError(QStringLiteral("invalid_url"),
                                        QStringLiteral("更新包文件名无效")));
        return;
    }
    m_downloadPath = targetPath;
    m_file = new QFile(targetPath);
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString message = QStringLiteral("无法写入更新包文件");
        resetOperation();
        m_downloadPath.clear();
        emit downloadFinished(QString(), makeError(QStringLiteral("io"), message));
        return;
    }

    QNetworkReply *reply = m_manager->get(makeRequest(url));
    m_reply = reply;
    startTimeout(Operation::Download);

    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (m_operation != Operation::Download || reply != m_reply)
            return;
        const QByteArray chunk = reply->readAll();
        if (chunk.isEmpty())
            return;
        if (m_received + chunk.size() > m_expectedSize) {
            m_sizeExceeded = true;
            reply->abort();
            return;
        }
        if (!m_file || m_file->write(chunk) != chunk.size()) {
            m_sizeExceeded = false;
            m_cancelled = true;
            reply->abort();
            return;
        }
        m_received += chunk.size();
        m_timeoutTimer->start(m_activeTimeoutMs);
        emit downloadProgress(m_received, m_expectedSize);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply != m_reply)
            return;
        handleDownloadFinished(reply);
    });
}

void UpdateService::handleDownloadFinished(QNetworkReply *reply)
{
    if (m_operation != Operation::Download) {
        reply->deleteLater();
        return;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkErrorString = reply->errorString();
    if (!m_cancelled && !m_timedOut && !m_sizeExceeded && reply->bytesAvailable() > 0
        && m_file) {
        const QByteArray rest = reply->readAll();
        if (m_received + rest.size() > m_expectedSize) {
            m_sizeExceeded = true;
        } else if (m_file->write(rest) == rest.size()) {
            m_received += rest.size();
            emit downloadProgress(m_received, m_expectedSize);
        } else {
            m_cancelled = true;
        }
    }
    m_reply.clear();
    reply->disconnect(this);
    reply->deleteLater();

    const bool cancelled = m_cancelled;
    const bool timedOut = m_timedOut;
    const bool sizeExceeded = m_sizeExceeded;
    const qint64 expectedSize = m_expectedSize;
    const qint64 received = m_received;
    const QString expectedSha = m_downloadInfo.sha256;
    const QString path = m_downloadPath;
    if (m_file) {
        m_file->close();
        delete m_file;
        m_file = nullptr;
    }
    stopTimeout();
    m_operation = Operation::None;
    m_cancelled = false;
    m_timedOut = false;
    m_sizeExceeded = false;

    if (cancelled) {
        failDownload(QStringLiteral("cancelled"), QStringLiteral("已取消下载更新"));
        return;
    }
    if (timedOut) {
        failDownload(QStringLiteral("timeout"), QStringLiteral("下载更新超时"), status);
        return;
    }
    if (sizeExceeded) {
        failDownload(QStringLiteral("size_mismatch"),
                     QStringLiteral("更新包大小与清单不一致"), status);
        return;
    }
    if (networkError == QNetworkReply::SslHandshakeFailedError) {
        failDownload(QStringLiteral("network"),
                     networkErrorMessage(status, networkError, networkErrorString),
                     status);
        return;
    }
    if (status >= 300 && status < 400) {
        failDownload(QStringLiteral("redirect"),
                     QStringLiteral("更新包地址重定向次数过多或地址不安全"), status);
        return;
    }
    if (status == 0) {
        failDownload(QStringLiteral("network"),
                     networkErrorMessage(status, networkError, networkErrorString));
        return;
    }
    if (status < 200 || status >= 300 || networkError != QNetworkReply::NoError) {
        failDownload(status < 200 || status >= 300 ? QStringLiteral("http_status")
                                                   : QStringLiteral("network"),
                     status < 200 || status >= 300
                         ? QStringLiteral("更新服务器返回 HTTP %1").arg(status)
                         : networkErrorMessage(status, networkError, networkErrorString),
                     status);
        return;
    }
    if (received != expectedSize || QFileInfo(path).size() != expectedSize) {
        failDownload(QStringLiteral("size_mismatch"),
                     QStringLiteral("更新包大小与清单不一致"), status);
        return;
    }
    const QString actualSha = UpdatePackageVerifier::sha256OfFile(path);
    if (actualSha.compare(expectedSha, Qt::CaseInsensitive) != 0) {
        failDownload(QStringLiteral("sha256_mismatch"),
                     QStringLiteral("更新包 SHA-256 校验失败"), status);
        return;
    }

    m_downloadPath.clear();
    m_downloadInfo = UpdateInfo();
    emit downloadFinished(path, UpdateError());
}
