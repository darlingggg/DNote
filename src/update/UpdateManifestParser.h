#pragma once

#include "update/UpdateTypes.h"

#include <QByteArray>
#include <QString>
#include <QUrl>

/**
 * @brief Parses and validates update manifests and endpoint URLs.
 */
class UpdateManifestParser
{
public:
    static constexpr qint64 MaxManifestBytes = 256 * 1024;
    static constexpr qint64 MaxPackageBytes = 4LL * 1024 * 1024 * 1024;

    /**
     * @brief Normalizes a NoteServer base URL.
     *
     * HTTPS is required except for localhost/loopback hosts used in tests.
     */
    static bool normalizeServerUrl(const QString &input, QString *normalized,
                                   QString *error = nullptr);

    /**
     * @brief Returns true when url is an allowed download URL.
     */
    static bool isAllowedDownloadUrl(const QUrl &url, QString *error = nullptr);

    /**
     * @brief Builds the latest-release manifest endpoint for a platform/channel.
     */
    static QUrl latestUrl(const QString &serverUrl, const QString &platform,
                          const QString &arch, const QString &channel,
                          QString *error = nullptr);

    /**
     * @brief Parses and validates a manifest payload.
     */
    static bool parse(const QByteArray &payload, const QString &expectedPlatform,
                      const QString &expectedArch, const QString &expectedChannel,
                      UpdateInfo *info, UpdateError *error = nullptr);
};
