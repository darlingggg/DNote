#include "update/UpdatePackageVerifier.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

namespace {

bool isHexSha256(const QString &hash)
{
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-fA-F]{64}$"));
    return pattern.match(hash).hasMatch();
}

} // namespace

namespace UpdatePackageVerifier {

bool isValidSha256(const QString &hash)
{
    return isHexSha256(hash);
}

QString sha256OfFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer;
    buffer.resize(64 * 1024);
    while (!file.atEnd()) {
        const qint64 read = file.read(buffer.data(), buffer.size());
        if (read < 0)
            return QString();
        if (read == 0)
            break;
        hash.addData(QByteArrayView(buffer.constData(), read));
    }
    return QString::fromLatin1(hash.result().toHex());
}

QString safeFileName(const QString &urlString, const QString &fallback)
{
    const QUrl url(urlString, QUrl::StrictMode);
    QString baseName = QFileInfo(url.path()).fileName().trimmed();
    baseName.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")),
                     QStringLiteral("_"));
    while (baseName.startsWith(QLatin1Char('.')))
        baseName.remove(0, 1);
    if (baseName.isEmpty() || baseName == QLatin1String("."))
        baseName = fallback;
    if (baseName.isEmpty())
        baseName = QStringLiteral("DNote-update.bin");
    if (baseName.size() > 128)
        baseName = baseName.right(128);
    return baseName;
}

} // namespace UpdatePackageVerifier
