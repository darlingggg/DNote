#include "sync/CloudSyncState.h"

#include "util/Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

} // namespace

CloudSyncState::CloudSyncState(const QString &filePath)
    : m_filePath(filePath.isEmpty() ? defaultPath() : filePath)
{
}

QString CloudSyncState::defaultPath()
{
    return QFileInfo(Paths::configFile()).dir().filePath(QStringLiteral("cloud.json"));
}

bool CloudSyncState::load(CloudSyncSettings *settings, QString *error) const
{
    CloudSyncSettings result;
    QFile file(m_filePath);
    if (!file.exists()) {
        if (settings)
            *settings = result;
        if (error)
            error->clear();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("无法读取 %1：%2").arg(m_filePath, file.errorString()));
        return false;
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(m_filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, QStringLiteral("云同步配置损坏 %1：%2")
                           .arg(m_filePath, parseError.errorString()));
        return false;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("version")).toInt(0) != 1) {
        setError(error, QStringLiteral("不支持的云同步配置版本：%1").arg(m_filePath));
        return false;
    }
    result.serverUrl = object.value(QStringLiteral("serverUrl")).toString().trimmed();
    while (result.serverUrl.endsWith(QLatin1Char('/')))
        result.serverUrl.chop(1);
    result.username = object.value(QStringLiteral("username")).toString().trimmed();
    result.token = object.value(QStringLiteral("token")).toString();
    result.userId = object.value(QStringLiteral("userId")).toString();
    const QString expires = object.value(QStringLiteral("expiresAt")).toString();
    if (!expires.isEmpty()) {
        result.expiresAt = QDateTime::fromString(expires, Qt::ISODateWithMs);
        if (!result.expiresAt.isValid())
            result.expiresAt = QDateTime::fromString(expires, Qt::ISODate);
        if (!result.expiresAt.isValid()) {
            setError(error, QStringLiteral("云同步配置的过期时间无效"));
            return false;
        }
    }
    const QJsonValue revisionValue = object.value(QStringLiteral("lastRevision"));
    if (revisionValue.isDouble() && revisionValue.toDouble() >= 0) {
        result.lastRevision = static_cast<qint64>(revisionValue.toDouble());
    }
    if (settings)
        *settings = result;
    if (error)
        error->clear();
    return true;
}

bool CloudSyncState::save(const CloudSyncSettings &settings, QString *error) const
{
    const QString directory = QFileInfo(m_filePath).absolutePath();
    if (!Paths::ensureDir(directory)) {
        setError(error, QStringLiteral("无法创建配置目录：%1").arg(directory));
        return false;
    }
    QJsonObject object;
    object.insert(QStringLiteral("version"), 1);
    object.insert(QStringLiteral("serverUrl"), settings.serverUrl);
    object.insert(QStringLiteral("username"), settings.username);
    object.insert(QStringLiteral("token"), settings.token);
    object.insert(QStringLiteral("userId"), settings.userId);
    object.insert(QStringLiteral("expiresAt"),
                  settings.expiresAt.isValid()
                      ? settings.expiresAt.toString(Qt::ISODateWithMs)
                      : QString());
    object.insert(QStringLiteral("lastRevision"),
                  static_cast<double>(settings.lastRevision));
    const QByteArray payload = QJsonDocument(object).toJson(QJsonDocument::Indented);

    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("无法写入 %1：%2").arg(m_filePath, file.errorString()));
        return false;
    }
#ifndef Q_OS_WIN
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    if (file.write(payload) != payload.size()) {
        setError(error, QStringLiteral("写入不完整：%1").arg(m_filePath));
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("保存失败 %1：%2").arg(m_filePath, file.errorString()));
        return false;
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(m_filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    if (error)
        *error = QString();
    return true;
}

bool CloudSyncState::clear(QString *error) const
{
    if (!QFile::exists(m_filePath)) {
        if (error)
            *error = QString();
        return true;
    }
    if (!QFile::remove(m_filePath)) {
        setError(error, QStringLiteral("无法删除 %1").arg(m_filePath));
        return false;
    }
    if (error)
        *error = QString();
    return true;
}
