#pragma once

#include <QMetaType>
#include <QString>
#include <QtGlobal>

/**
 * @brief Update manifest information for one release.
 */
struct UpdateInfo {
    QString version;
    QString channel;
    QString platform;
    QString arch;
    QString downloadUrl;
    QString sha256;
    qint64 packageSize = 0;
    // Optional incremental package for upgrading from one specific version.
    QString deltaFromVersion;
    QString deltaUrl;
    QString deltaSha256;
    qint64 deltaSize = 0;
    QString releaseNotes;
    QString publishedAt;
    bool mandatory = false;

    bool hasDelta() const { return !deltaFromVersion.isEmpty() && !deltaUrl.isEmpty(); }
};

/**
 * @brief Error reported by update check/download operations.
 */
struct UpdateError {
    QString code;
    QString message;
    int httpStatus = 0;

    bool isError() const { return !code.isEmpty(); }
    void clear()
    {
        code.clear();
        message.clear();
        httpStatus = 0;
    }
};

/**
 * @brief Outcome of one update check.
 */
enum class UpdateCheckResult {
    UpToDate,
    UpdateAvailable,
    Error,
};

Q_DECLARE_METATYPE(UpdateInfo)
Q_DECLARE_METATYPE(UpdateError)
Q_DECLARE_METATYPE(UpdateCheckResult)
