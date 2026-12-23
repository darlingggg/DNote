#include "OpenCodeConfig.h"

#include "ai/AiSelectionStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QUrl>

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

bool expandEnvPlaceholders(QString *text, QString *missingVariable)
{
    static const QRegularExpression pattern(
        QStringLiteral("\\{env:([A-Za-z_][A-Za-z0-9_]*)\\}"));
    QRegularExpressionMatchIterator matches = pattern.globalMatch(*text);
    if (!matches.hasNext())
        return true;
    QString result;
    int last = 0;
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const QString name = match.captured(1);
        const QByteArray rawName = name.toUtf8();
        const QString value = qEnvironmentVariable(rawName.constData());
        if (value.isEmpty()) {
            if (missingVariable)
                *missingVariable = name;
            return false;
        }
        result += text->mid(last, match.capturedStart() - last);
        result += value;
        last = match.capturedEnd();
    }
    result += text->mid(last);
    *text = result;
    return true;
}

bool isLoopbackHost(const QString &host)
{
    const QString lower = host.toLower();
    return lower == QLatin1String("localhost")
        || lower == QLatin1String("127.0.0.1")
        || lower == QLatin1String("::1")
        || lower == QLatin1String("[::1]");
}

bool containsControlCharacter(const QString &text)
{
    for (const QChar character : text) {
        if (character.unicode() < 0x20 || character.unicode() == 0x7f)
            return true;
    }
    return false;
}

} // namespace

QString OpenCodeConfig::defaultPath()
{
    QString configRoot = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (configRoot.isEmpty())
        configRoot = QDir::homePath() + QStringLiteral("/.config");
    return QDir(configRoot).filePath(QStringLiteral("opencode/opencode.json"));
}

QList<OpenCodeProvider> OpenCodeConfig::load(const QString &filePath, QString *error)
{
    QList<OpenCodeProvider> providers;
    const QString path = filePath.isEmpty() ? defaultPath() : filePath;
    QFile file(path);
    if (!file.exists()) {
        setError(error, QStringLiteral("未找到 OpenCode 配置：%1").arg(path));
        return providers;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("无法读取 OpenCode 配置 %1：%2")
                           .arg(path, file.errorString()));
        return providers;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, QStringLiteral("OpenCode 配置格式错误：%1")
                           .arg(parseError.errorString()));
        return providers;
    }
    const QJsonObject providersObject =
        document.object().value(QStringLiteral("provider")).toObject();
    QString firstSkipReason;
    for (auto it = providersObject.begin(); it != providersObject.end(); ++it) {
        if (!it.value().isObject())
            continue;
        const QJsonObject entry = it.value().toObject();
        const QString npm = entry.value(QStringLiteral("npm")).toString();
        if (npm != QLatin1String("@ai-sdk/openai-compatible"))
            continue;
        const QJsonObject options = entry.value(QStringLiteral("options")).toObject();
        QString baseUrl = options.value(QStringLiteral("baseURL")).toString().trimmed();
        QString apiKey = options.value(QStringLiteral("apiKey")).toString().trimmed();
        if (baseUrl.isEmpty()) {
            if (firstSkipReason.isEmpty())
                firstSkipReason = QStringLiteral("provider %1 缺少 baseURL").arg(it.key());
            continue;
        }
        QString missingVariable;
        if (!expandEnvPlaceholders(&baseUrl, &missingVariable)) {
            if (firstSkipReason.isEmpty()) {
                firstSkipReason = QStringLiteral("provider %1 的 baseURL 引用了未设置的环境变量 %2")
                                      .arg(it.key(), missingVariable);
            }
            continue;
        }
        if (!expandEnvPlaceholders(&apiKey, &missingVariable)) {
            if (firstSkipReason.isEmpty()) {
                firstSkipReason = QStringLiteral("provider %1 的 apiKey 引用了未设置的环境变量 %2")
                                      .arg(it.key(), missingVariable);
            }
            continue;
        }
        if (containsControlCharacter(baseUrl) || containsControlCharacter(apiKey)
            || apiKey.size() > 4096) {
            if (firstSkipReason.isEmpty()) {
                firstSkipReason = QStringLiteral("provider %1 的认证字段包含非法字符")
                                      .arg(it.key());
            }
            continue;
        }
        QString urlError;
        if (chatCompletionsUrl(baseUrl, &urlError).isEmpty()) {
            if (firstSkipReason.isEmpty())
                firstSkipReason = QStringLiteral("provider %1 的 baseURL 无效：%2")
                                      .arg(it.key(), urlError);
            continue;
        }
        const QJsonObject modelsObject = entry.value(QStringLiteral("models")).toObject();
        QStringList models;
        for (auto modelIt = modelsObject.begin(); modelIt != modelsObject.end(); ++modelIt) {
            if (!modelIt.key().trimmed().isEmpty())
                models.append(modelIt.key());
        }
        if (models.isEmpty())
            continue;
        OpenCodeProvider provider;
        provider.id = it.key();
        provider.displayName = entry.value(QStringLiteral("name")).toString().trimmed();
        if (provider.displayName.isEmpty())
            provider.displayName = provider.id;
        provider.baseUrl = baseUrl;
        provider.apiKey = apiKey;
        provider.models = models;
        providers.append(provider);
    }
    if (providers.isEmpty()) {
        setError(error, firstSkipReason.isEmpty()
                           ? QStringLiteral("OpenCode 配置中没有可用的 OpenAI 兼容 provider")
                           : QStringLiteral("OpenCode 配置中没有可用的 provider：%1")
                                 .arg(firstSkipReason));
        return providers;
    }
    if (error)
        error->clear();
    return providers;
}

bool OpenCodeConfig::findProvider(const QList<OpenCodeProvider> &providers,
                                  const QString &providerId, const QString &modelId,
                                  OpenCodeProvider *provider, QString *error)
{
    for (const OpenCodeProvider &candidate : providers) {
        if (candidate.id != providerId)
            continue;
        if (!candidate.models.contains(modelId)) {
            setError(error, QStringLiteral("OpenCode provider %1 中不存在模型 %2")
                               .arg(providerId, modelId));
            return false;
        }
        if (provider)
            *provider = candidate;
        if (error)
            error->clear();
        return true;
    }
    setError(error, QStringLiteral("OpenCode 配置中不存在 provider：%1").arg(providerId));
    return false;
}

bool OpenCodeConfig::resolveSelectedProvider(const QString &configPath,
                                             const QString &selectionPath,
                                             OpenCodeProvider *provider, QString *model,
                                             QString *error)
{
    AiSelection selection;
    const QString selectedPath =
        selectionPath.isEmpty() ? AiSelectionStore::defaultPath() : selectionPath;
    if (!AiSelectionStore(selectedPath).load(&selection, error))
        return false;
    if (!selection.isValid()) {
        setError(error, QStringLiteral("请先在偏好设置 → AI 中选择 OpenCode provider 和模型"));
        return false;
    }
    const QString path = configPath.isEmpty() ? defaultPath() : configPath;
    const QList<OpenCodeProvider> providers = load(path, error);
    if (error && !error->isEmpty())
        return false;
    OpenCodeProvider selected;
    if (!findProvider(providers, selection.provider, selection.model, &selected, error))
        return false;
    if (provider)
        *provider = selected;
    if (model)
        *model = selection.model;
    if (error)
        error->clear();
    return true;
}

QString OpenCodeConfig::chatCompletionsUrl(const QString &baseUrl, QString *error)
{
    const QString trimmed = baseUrl.trimmed();
    if (trimmed.isEmpty()) {
        setError(error, QStringLiteral("Base URL 为空"));
        return QString();
    }
    if (containsControlCharacter(trimmed)) {
        setError(error, QStringLiteral("Base URL 包含非法字符"));
        return QString();
    }
    const QUrl url(trimmed);
    if (!url.isValid() || url.host().isEmpty()) {
        setError(error, QStringLiteral("Base URL 无效"));
        return QString();
    }
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("https")
        && !(scheme == QLatin1String("http") && isLoopbackHost(url.host()))) {
        setError(error, QStringLiteral("Base URL 必须使用 HTTPS，或指向本机回环地址"));
        return QString();
    }
    if (!url.userName().isEmpty() || !url.password().isEmpty()) {
        setError(error, QStringLiteral("Base URL 不能包含用户名或密码"));
        return QString();
    }
    if (url.hasQuery() || url.hasFragment()) {
        setError(error, QStringLiteral("Base URL 不能包含 query 或 fragment"));
        return QString();
    }
    QString normalized = trimmed;
    while (normalized.endsWith(QLatin1Char('/')))
        normalized.chop(1);
    const QUrl endpoint(normalized + QStringLiteral("/chat/completions"));
    if (!endpoint.isValid()) {
        setError(error, QStringLiteral("Base URL 无效"));
        return QString();
    }
    if (error)
        error->clear();
    return endpoint.toString();
}
