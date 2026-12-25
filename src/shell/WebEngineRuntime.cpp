#include "WebEngineRuntime.h"

#include "DnoteUrlSchemeHandler.h"
#include "bridge/WebBridge.h"

#include <QApplication>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineUrlScheme>
#include <QWebEngineView>

WebEngineRuntime::WebEngineRuntime(QObject *parent)
    : QObject(parent)
{
    m_profile = new QWebEngineProfile(this);
    m_profile->setSpellCheckEnabled(false);
    QWebEngineSettings *settings = m_profile->settings();
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);
    settings->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
    settings->setAttribute(QWebEngineSettings::AllowRunningInsecureContent, false);
    settings->setAttribute(QWebEngineSettings::PluginsEnabled, false);
    settings->setAttribute(QWebEngineSettings::PdfViewerEnabled, false);
    settings->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, false);
    settings->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
    m_profile->installUrlSchemeHandler("dnote", new DnoteUrlSchemeHandler(this));
}

void WebEngineRuntime::registerScheme()
{
    QWebEngineUrlScheme scheme("dnote");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    scheme.setDefaultPort(QWebEngineUrlScheme::PortUnspecified);
    scheme.setFlags(QWebEngineUrlScheme::LocalScheme
                    | QWebEngineUrlScheme::LocalAccessAllowed
                    | QWebEngineUrlScheme::CorsEnabled
                    | QWebEngineUrlScheme::SecureScheme);
    QWebEngineUrlScheme::registerScheme(scheme);
}

WebEngineRuntime *WebEngineRuntime::instance()
{
    static WebEngineRuntime *runtime = nullptr;
    if (!runtime)
        runtime = new WebEngineRuntime(qApp);
    return runtime;
}

QUrl WebEngineRuntime::pageUrl(const QString &page) const
{
    const QString devUrl = qEnvironmentVariable("DNOTE_WEB_DEV_URL");
    if (!devUrl.isEmpty()) {
        QString base = devUrl;
        while (base.endsWith(QLatin1Char('/')))
            base.chop(1);
        return QUrl(base + QLatin1Char('/') + page);
    }
    return QUrl(QStringLiteral("dnote://app/") + page);
}

QWebEngineView *WebEngineRuntime::createView(QWidget *parent, const QString &page, WebBridge *bridge)
{
    auto *view = new QWebEngineView(parent);
    auto *webPage = new QWebEnginePage(m_profile, view);
    view->setPage(webPage);
    auto *channel = new QWebChannel(webPage);
    channel->registerObject(QStringLiteral("bridge"), bridge);
    webPage->setWebChannel(channel);
    view->load(pageUrl(page));
    return view;
}
