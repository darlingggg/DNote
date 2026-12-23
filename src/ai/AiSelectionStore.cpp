#include "AiSelectionStore.h"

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

AiSelectionStore::AiSelectionStore(const QString &filePath)
    : m_filePath(filePath.isEmpty() ? defaultPath() : filePath)
{
}

QString AiSelectionStore::defaultPath()
{
    return QFileInfo(Paths::configFile()).dir().filePath(QStringLiteral("ai.json"));
}

bool AiSelectionStore::load(AiSelection *selection, QString *error) const
{
    AiSelection result;
    QFile file(m_filePath);
    if (!file.exists()) {
        if (selection)
            *selection = result;
        if (error)
            error->clear();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("无法读取 %1：%2").arg(m_filePath, file.errorString()));
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, QStringLiteral("AI 选择配置损坏 %1：%2")
                           .arg(m_filePath, parseError.errorString()));
        return false;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("version")).toInt(0) != 1) {
        setError(error, QStringLiteral("不支持的 AI 选择配置版本：%1").arg(m_filePath));
        return false;
    }
    result.provider = object.value(QStringLiteral("provider")).toString().trimmed();
    result.model = object.value(QStringLiteral("model")).toString().trimmed();
    if (!result.isValid())
        result.clear();
    if (selection)
        *selection = result;
    if (error)
        error->clear();
    return true;
}

bool AiSelectionStore::save(const AiSelection &selection, QString *error) const
{
    if (!selection.isValid())
        return clear(error);
    const QString directory = QFileInfo(m_filePath).absolutePath();
    if (!Paths::ensureDir(directory)) {
        setError(error, QStringLiteral("无法创建配置目录：%1").arg(directory));
        return false;
    }
    QJsonObject object;
    object.insert(QStringLiteral("version"), 1);
    object.insert(QStringLiteral("provider"), selection.provider);
    object.insert(QStringLiteral("model"), selection.model);
    const QByteArray payload = QJsonDocument(object).toJson(QJsonDocument::Indented);

    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("无法写入 %1：%2").arg(m_filePath, file.errorString()));
        return false;
    }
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
        error->clear();
    return true;
}

bool AiSelectionStore::clear(QString *error) const
{
    if (!QFile::exists(m_filePath)) {
        if (error)
            error->clear();
        return true;
    }
    if (!QFile::remove(m_filePath)) {
        setError(error, QStringLiteral("无法删除 %1").arg(m_filePath));
        return false;
    }
    if (error)
        error->clear();
    return true;
}
