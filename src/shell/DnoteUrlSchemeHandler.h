#pragma once

#include <QWebEngineUrlSchemeHandler>

class QWebEngineUrlRequestJob;
class QUrl;

/**
 * @brief Serves dnote://app (bundled frontend) and dnote://media (attachments).
 */
class DnoteUrlSchemeHandler : public QWebEngineUrlSchemeHandler
{
    Q_OBJECT
public:
    explicit DnoteUrlSchemeHandler(QObject *parent = nullptr);

    void requestStarted(QWebEngineUrlRequestJob *job) override;

    /**
     * @brief Maps an app URL path to its Qt resource path, or empty when invalid.
     */
    static QString appResourcePath(const QUrl &url);

    /**
     * @brief Maps a media URL to the canonical attachment file path, or empty.
     */
    static QString mediaFilePath(const QUrl &url);

private:
    void handleApp(QWebEngineUrlRequestJob *job, const QUrl &url);
    void handleMedia(QWebEngineUrlRequestJob *job, const QUrl &url);
};
