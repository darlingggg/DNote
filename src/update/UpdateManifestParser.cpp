#include "update/UpdateManifestParser.h"

#include "update/VersionComparator.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QUrlQuery>

namespace {

bool isLoopbackHost(const QString &host)
{
    const QString lower = host.toLower();
    if (lower == QLatin1String("localhost") || lower == QLatin1String("::1"))
        return true;
    return lower.startsWith(QLatin1String("127."));
}

bool isToken(const QString &value)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9_-]{1,32}$"));
    return pattern.match(value).hasMatch();
}

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

void setUpdateError(UpdateError *error, const QString &code, const QString &message,
                    int httpStatus = 0)
{
    if (!error)
        return;
    error->code = code;
    error->message = message;
    error->httpStatus = httpStatus;
}

} // namespace

bool UpdateManifestParser::normalizeServerUrl(const QString &input, QString *normalized,
                                              QString *error)
{
    setError(error, QString());
    QString trimmed = input.trimmed();
    while (trimmed.endsWith(QLatin1Char('/')))
        trimmed.chop(1);
    if (trimmed.isEmpty()) {
        setError(error, QStringLiteral("请填写 NoteServer 地址"));
        return false;
    }
    const QUrl url(trimmed, QUrl::StrictMode);
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        setError(error, QStringLiteral("NoteServer 地址无效"));
        return false;
    }
    if (!url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()) {
        setError(error, QStringLiteral("NoteServer 地址不能包含认证信息、查询或片段"));
        return false;
    }
    const QString path = url.path();
    if (!path.isEmpty() && path != QLatin1String("/")) {
        setError(error, QStringLiteral("NoteServer 地址只支持根地址"));
        return false;
    }
    const QString scheme = url.scheme().toLower();
    const QString host = url.host().toLower();
    if (scheme != QLatin1String("https")
        && !(scheme == QLatin1String("http") && isLoopbackHost(host))) {
        setError(error, QStringLiteral("NoteServer 地址必须使用 HTTPS（本机回环地址除外）"));
        return false;
    }
    QString result = scheme + QStringLiteral("://");
    if (host.contains(QLatin1Char(':')))
        result += QLatin1Char('[') + host + QLatin1Char(']');
    else
        result += host;
    if (url.port() != -1)
        result += QLatin1Char(':') + QString::number(url.port());
    if (normalized)
        *normalized = result;
    return true;
}

bool UpdateManifestParser::isAllowedDownloadUrl(const QUrl &url, QString *error)
{
    setError(error, QString());
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        setError(error, QStringLiteral("更新包地址无效"));
        return false;
    }
    if (!url.userInfo().isEmpty()) {
        setError(error, QStringLiteral("更新包地址不能包含认证信息"));
        return false;
    }
    const QString scheme = url.scheme().toLower();
    const QString host = url.host().toLower();
    if (scheme != QLatin1String("https")
        && !(scheme == QLatin1String("http") && isLoopbackHost(host))) {
        setError(error, QStringLiteral("更新包地址必须使用 HTTPS（本机回环地址除外）"));
        return false;
    }
    if (url.path().isEmpty() || url.path() == QLatin1String("/")) {
        setError(error, QStringLiteral("更新包地址缺少文件名"));
        return false;
    }
    return true;
}

QUrl UpdateManifestParser::latestUrl(const QString &serverUrl, const QString &platform,
                                     const QString &arch, const QString &channel,
                                     QString *error)
{
    setError(error, QString());
    QString normalized;
    if (!normalizeServerUrl(serverUrl, &normalized, error))
        return QUrl();
    if (!isToken(platform) || !isToken(arch) || !isToken(channel)) {
        setError(error, QStringLiteral("更新平台、架构或渠道参数无效"));
        return QUrl();
    }
    QUrl url(normalized + QStringLiteral("/api/v1/update/latest"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("platform"), platform);
    query.addQueryItem(QStringLiteral("arch"), arch);
    query.addQueryItem(QStringLiteral("channel"), channel);
    url.setQuery(query);
    if (!url.isValid()) {
        setError(error, QStringLiteral("更新检查地址无效"));
        return QUrl();
    }
    return url;
}

bool UpdateManifestParser::parse(const QByteArray &payload, const QString &expectedPlatform,
                                 const QString &expectedArch, const QString &expectedChannel,
                                 UpdateInfo *info, UpdateError *error)
{
    if (error)
        error->clear();
    if (payload.size() > MaxManifestBytes) {
        setUpdateError(error, QStringLiteral("response_too_large"),
                       QStringLiteral("更新清单响应超过大小限制"));
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setUpdateError(error, QStringLiteral("invalid_manifest"),
                       QStringLiteral("更新清单不是有效的 JSON 对象"));
        return false;
    }
    const QJsonObject root = document.object();

    UpdateInfo result;
    result.version = root.value(QStringLiteral("version")).toString();
    if (!VersionComparator::isValidVersion(result.version)) {
        setUpdateError(error, QStringLiteral("invalid_version"),
                       QStringLiteral("更新清单版本号无效"));
        return false;
    }
    result.channel = root.value(QStringLiteral("channel")).toString();
    result.platform = root.value(QStringLiteral("platform")).toString();
    result.arch = root.value(QStringLiteral("arch")).toString();
    if (result.channel != expectedChannel || result.platform != expectedPlatform
        || result.arch != expectedArch) {
        setUpdateError(error, QStringLiteral("unsupported_platform"),
                       QStringLiteral("更新清单与当前平台、架构或更新渠道不匹配"));
        return false;
    }
    result.publishedAt = root.value(QStringLiteral("publishedAt")).toString();
    result.mandatory = root.value(QStringLiteral("mandatory")).toBool(false);
    result.releaseNotes = root.value(QStringLiteral("releaseNotes")).toString();

    const QJsonValue packageValue = root.value(QStringLiteral("package"));
    if (!packageValue.isObject()) {
        setUpdateError(error, QStringLiteral("invalid_manifest"),
                       QStringLiteral("更新清单缺少 package 对象"));
        return false;
    }
    const QJsonObject package = packageValue.toObject();
    result.downloadUrl = package.value(QStringLiteral("url")).toString();
    QString urlError;
    const QUrl url(result.downloadUrl, QUrl::StrictMode);
    if (!isAllowedDownloadUrl(url, &urlError)) {
        setUpdateError(error, QStringLiteral("invalid_url"), urlError);
        return false;
    }
    result.sha256 = package.value(QStringLiteral("sha256")).toString();
    static const QRegularExpression shaPattern(QStringLiteral("^[0-9a-fA-F]{64}$"));
    if (!shaPattern.match(result.sha256).hasMatch()) {
        setUpdateError(error, QStringLiteral("invalid_sha256"),
                       QStringLiteral("更新清单 SHA-256 格式无效"));
        return false;
    }
    result.sha256 = result.sha256.toLower();
    const QJsonValue sizeValue = package.value(QStringLiteral("size"));
    if (!sizeValue.isDouble()) {
        setUpdateError(error, QStringLiteral("invalid_size"),
                       QStringLiteral("更新清单缺少安装包大小"));
        return false;
    }
    const qint64 size = static_cast<qint64>(sizeValue.toDouble());
    if (size <= 0 || size > MaxPackageBytes) {
        setUpdateError(error, QStringLiteral("invalid_size"),
                       QStringLiteral("更新清单安装包大小无效"));
        return false;
    }
    result.packageSize = size;

    const QJsonValue deltaValue = root.value(QStringLiteral("delta"));
    if (!deltaValue.isUndefined() && !deltaValue.isNull()) {
        if (!deltaValue.isObject()) {
            setUpdateError(error, QStringLiteral("invalid_manifest"),
                           QStringLiteral("更新清单 delta 字段无效"));
            return false;
        }
        const QJsonObject delta = deltaValue.toObject();
        result.deltaFromVersion = delta.value(QStringLiteral("fromVersion")).toString();
        if (!VersionComparator::isValidVersion(result.deltaFromVersion)) {
            setUpdateError(error, QStringLiteral("invalid_version"),
                           QStringLiteral("增量更新清单 fromVersion 无效"));
            return false;
        }
        result.deltaUrl = delta.value(QStringLiteral("url")).toString();
        const QUrl deltaUrl(result.deltaUrl, QUrl::StrictMode);
        if (!isAllowedDownloadUrl(deltaUrl, &urlError)) {
            setUpdateError(error, QStringLiteral("invalid_url"), urlError);
            return false;
        }
        result.deltaSha256 = delta.value(QStringLiteral("sha256")).toString();
        if (!shaPattern.match(result.deltaSha256).hasMatch()) {
            setUpdateError(error, QStringLiteral("invalid_sha256"),
                           QStringLiteral("增量更新清单 SHA-256 格式无效"));
            return false;
        }
        result.deltaSha256 = result.deltaSha256.toLower();
        const QJsonValue deltaSizeValue = delta.value(QStringLiteral("size"));
        if (!deltaSizeValue.isDouble()) {
            setUpdateError(error, QStringLiteral("invalid_size"),
                           QStringLiteral("增量更新清单缺少安装包大小"));
            return false;
        }
        const qint64 parsedDeltaSize = static_cast<qint64>(deltaSizeValue.toDouble());
        if (parsedDeltaSize <= 0 || parsedDeltaSize > MaxPackageBytes) {
            setUpdateError(error, QStringLiteral("invalid_size"),
                           QStringLiteral("增量更新清单安装包大小无效"));
            return false;
        }
        result.deltaSize = parsedDeltaSize;
    }

    if (info)
        *info = result;
    return true;
}
