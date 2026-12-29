#include "WebSurface.h"

#include <QCoreApplication>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>

namespace {
const QUrl entry(QStringLiteral("qrc:///ui/index.html"));

class LocalPage final : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

private:
    bool acceptNavigationRequest(const QUrl &url, NavigationType, bool mainFrame) override
    {
        return mainFrame && url == entry;
    }
    QWebEnginePage *createWindow(WebWindowType) override { return nullptr; }
};
}

void WebSurface::configure()
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    // All windows render the same qrc page. Reuse Chromium's renderer for
    // that site without exposing one window's WebChannel to another.
    QByteArray flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    if (!flags.contains("--process-per-site"))
        flags.append(" --process-per-site");
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags.trimmed());
}

WebSurface::WebSurface(QWidget *parent)
    : QObject(parent), view(new QWebEngineView(parent))
{
    auto *page = new LocalPage(view);
    view->setPage(page);
    page->setBackgroundColor(Qt::transparent);
    view->setAttribute(Qt::WA_TranslucentBackground);
    auto *settings = page->settings();
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);
    settings->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
    settings->setAttribute(QWebEngineSettings::LocalStorageEnabled, false);
    settings->setAttribute(QWebEngineSettings::NavigateOnDropEnabled, false);
    auto *channel = new QWebChannel(page);
    channel->registerObject(QStringLiteral("host"), this);
    page->setWebChannel(channel);
    view->load(entry);
}

QJsonObject WebSurface::request(const QString &command, const QJsonObject &args)
{
    if (view->url() != entry || !handle)
        return {};
    return handle(command, args);
}
