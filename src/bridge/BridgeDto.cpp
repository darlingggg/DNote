#include "BridgeDto.h"

#include <QFileInfo>
#include <QUrl>

namespace BridgeDto {

QString mediaUrl(const QString &noteId, const QString &attachmentPath)
{
    const QString filename = QFileInfo(attachmentPath).fileName();
    return QStringLiteral("dnote://media/%1/%2").arg(noteId, QString::fromLatin1(QUrl::toPercentEncoding(filename)));
}

QJsonObject attachment(const QString &noteId, const QString &attachmentPath)
{
    QJsonObject object;
    object.insert(QStringLiteral("path"), attachmentPath);
    object.insert(QStringLiteral("filename"), QFileInfo(attachmentPath).fileName());
    object.insert(QStringLiteral("url"), mediaUrl(noteId, attachmentPath));
    return object;
}

} // namespace BridgeDto
