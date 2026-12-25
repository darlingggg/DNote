#pragma once

#include <QObject>
#include <QUrl>

class QWebEngineProfile;
class QWebEngineView;
class WebBridge;

/**
 * @brief Owns the shared WebEngine profile and creates bridge-bound views.
 */
class WebEngineRuntime : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Registers the dnote:// scheme; must run before QApplication exists.
     */
    static void registerScheme();

    /**
     * @brief Returns the process-wide runtime (created on first use).
     */
    static WebEngineRuntime *instance();

    /**
     * @brief Returns the URL for one frontend page (honours DNOTE_WEB_DEV_URL).
     */
    QUrl pageUrl(const QString &page) const;

    /**
     * @brief Creates a page-bound view for a frontend page and bridge.
     */
    QWebEngineView *createView(QWidget *parent, const QString &page, WebBridge *bridge);

    QWebEngineProfile *profile() const { return m_profile; }

private:
    explicit WebEngineRuntime(QObject *parent = nullptr);

    QWebEngineProfile *m_profile = nullptr;
};
