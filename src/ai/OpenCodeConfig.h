#pragma once

#include <QList>
#include <QString>
#include <QStringList>

/**
 * @brief One OpenAI-compatible provider found in OpenCode's configuration.
 */
struct OpenCodeProvider {
    QString id;          ///< Provider key in opencode.json.
    QString displayName; ///< Optional display name, or the provider id.
    QString baseUrl;     ///< Expanded base URL.
    QString apiKey;      ///< Expanded API key; never persisted by DNote.
    QStringList models;  ///< Model identifiers exposed by the provider.
};

/**
 * @brief Read-only access to OpenCode's opencode.json provider settings.
 */
class OpenCodeConfig
{
public:
    /**
     * @brief Returns the default config path honouring XDG_CONFIG_HOME.
     */
    static QString defaultPath();

    /**
     * @brief Loads OpenAI-compatible providers from an OpenCode config file.
     *
     * Unsupported provider protocols are skipped. `{env:NAME}` placeholders
     * are resolved from the current process environment.
     */
    static QList<OpenCodeProvider> load(const QString &filePath, QString *error = nullptr);

    /**
     * @brief Finds a provider and model from loaded configuration.
     */
    static bool findProvider(const QList<OpenCodeProvider> &providers,
                             const QString &providerId, const QString &modelId,
                             OpenCodeProvider *provider, QString *error = nullptr);

    /**
     * @brief Resolves the selected OpenCode provider/model for a request.
     * @param configPath opencode.json path; empty uses the default path.
     * @param selectionPath ai.json path; empty uses the default path.
     * @param provider Output provider including base URL and API key.
     * @param model Output selected model id.
     * @param error Optional output for the failure reason.
     */
    static bool resolveSelectedProvider(const QString &configPath,
                                        const QString &selectionPath,
                                        OpenCodeProvider *provider, QString *model,
                                        QString *error = nullptr);

    /**
     * @brief Validates a base URL and builds the chat completions endpoint.
     */
    static QString chatCompletionsUrl(const QString &baseUrl, QString *error = nullptr);
};
