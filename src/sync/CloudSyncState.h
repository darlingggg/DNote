#pragma once

#include <QDateTime>
#include <QString>

/**
 * @brief Persisted cloud sync configuration and token (never a password).
 */
struct CloudSyncSettings {
    QString serverUrl;
    QString username;
    QString token;
    QDateTime expiresAt;
    QString userId;
    qint64 lastRevision = 0;

    /**
     * @brief Returns whether a non-empty login token is stored.
     */
    bool hasToken() const { return !token.isEmpty() && !serverUrl.isEmpty(); }

    /**
     * @brief Clears the authenticated session while retaining server/username.
     */
    void clearSession()
    {
        token.clear();
        expiresAt = QDateTime();
        userId.clear();
        lastRevision = 0;
    }
};

/**
 * @brief Stores cloud sync settings in a 0600 per-user JSON file.
 */
class CloudSyncState
{
public:
    /**
     * @brief Creates a state store at filePath, or the default path.
     */
    explicit CloudSyncState(const QString &filePath = QString());

    /**
     * @brief Returns the default cloud.json next to DNote.conf.
     */
    static QString defaultPath();

    /**
     * @brief Loads settings; a missing file is treated as empty defaults.
     */
    bool load(CloudSyncSettings *settings, QString *error = nullptr) const;

    /**
     * @brief Saves settings with owner-only permissions.
     */
    bool save(const CloudSyncSettings &settings, QString *error = nullptr) const;

    /**
     * @brief Removes the persisted file.
     */
    bool clear(QString *error = nullptr) const;

private:
    QString m_filePath;
};
