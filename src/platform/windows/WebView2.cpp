#include "platform/WebView.h"
#include "util/Paths.h"

#include <QApplication>
#include <QDir>
#include <QPointer>
#include <QTimer>
#include <QWindow>
#include <QUrl>
#include <utility>
#include <windows.h>
#include <shlwapi.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;

namespace {
constexpr char origin[] = "https://dnote.invalid/";
constexpr auto entry = "https://dnote.invalid/index.html";

QString takeString(LPWSTR text)
{
    const QString result = text ? QString::fromWCharArray(text) : QString();
    CoTaskMemFree(text);
    return result;
}

// One environment and browser profile per process, one controller per window.
class Environment final : public QObject
{
public:
    using Handler = std::function<void(HRESULT, ICoreWebView2Environment *)>;
    explicit Environment(QObject *parent) : QObject(parent) {}

    void acquire(Handler handler)
    {
        if (instance) {
            handler(S_OK, instance.Get());
            return;
        }
        waiting.append(std::move(handler));
        if (waiting.size() > 1)
            return;
        const auto folder = QDir::toNativeSeparators(Paths::webCacheDir()).toStdWString();
        auto ready = Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [self = QPointer<Environment>(this)](HRESULT hr, ICoreWebView2Environment *env) -> HRESULT {
                if (self)
                    self->complete(hr, env);
                return S_OK;
            });
        auto options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
        // All documents are our own embedded app on the same origin.
        options->put_AdditionalBrowserArguments(L"--process-per-site");
        const auto hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, folder.c_str(), options.Get(), ready.Get());
        if (FAILED(hr))
            complete(hr, nullptr);
    }

private:
    void complete(HRESULT hr, ICoreWebView2Environment *env)
    {
        instance = env;
        const auto handlers = std::exchange(waiting, {});
        for (const auto &handler : handlers)
            handler(hr, env);
    }
    ComPtr<ICoreWebView2Environment> instance;
    QList<Handler> waiting;
};

HRESULT resourceRequest(ICoreWebView2Environment *env, ICoreWebView2WebResourceRequestedEventArgs *args)
{
    ComPtr<ICoreWebView2WebResourceRequest> request;
    LPWSTR uri = nullptr;
    if (FAILED(args->get_Request(&request)) || FAILED(request->get_Uri(&uri)))
        return E_FAIL;
    const QString url = takeString(uri);
    QByteArray mime;
    const auto bytes = url.startsWith(origin)
        ? Platform::WebView::resource(QUrl(url).path(), mime) : QByteArray();
    ComPtr<IStream> stream;
    if (!bytes.isEmpty())
        stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(bytes.constData()), UINT(bytes.size())));
    const auto headers = QString::fromLatin1("Content-Type: " + mime + "\r\nCache-Control: no-store").toStdWString();
    ComPtr<ICoreWebView2WebResourceResponse> response;
    HRESULT hr = env->CreateWebResourceResponse(stream.Get(), stream ? 200 : 403,
        stream ? L"OK" : L"Forbidden", stream ? headers.c_str() : nullptr, &response);
    return FAILED(hr) ? hr : args->put_Response(response.Get());
}

class EdgeView final : public Platform::WebView
{
public:
    explicit EdgeView(QWidget *parent) : WebView(parent)
    {
        QTimer::singleShot(0, this, [this] {
            static QPointer<Environment> shared;
            if (!shared)
                shared = new Environment(qApp);
            shared->acquire([self = QPointer<EdgeView>(this)](HRESULT hr, ICoreWebView2Environment *env) {
                if (!self)
                    return;
                if (FAILED(hr) || !env)
                    self->error(hr);
                else
                    self->createController(env);
            });
        });
    }
    ~EdgeView() override
    {
        if (controller)
            controller->Close();
    }

    void evaluate(const QString &source, WebView::Callback callback) override
    {
        if (!browser) {
            if (callback)
                callback({});
            return;
        }
        auto done = Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [callback](HRESULT result, LPCWSTR json) -> HRESULT {
                if (callback)
                    callback(SUCCEEDED(result) && json ? decode(QString::fromWCharArray(json).toUtf8()) : QVariant());
                return S_OK;
            });
        if (FAILED(browser->ExecuteScript(source.toStdWString().c_str(), done.Get())) && callback)
            callback({});
    }

    void reload() override
    {
        setPageReady(false);
        if (browser) browser->Reload();
    }
    void syncSurface() override
    {
        if (!controller) return;
        ComPtr<ICoreWebView2Controller2> colored;
        if (SUCCEEDED(controller.As(&colored))) {
            const auto color = palette().color(QPalette::Window);
            colored->put_DefaultBackgroundColor({255, BYTE(color.red()), BYTE(color.green()), BYTE(color.blue())});
        }
        controller->put_IsVisible(isVisible() && isPageReady());
    }
    void focusPage() override
    {
        setFocus();
        if (controller && isVisible() && isPageReady())
            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    }

protected:
    void resizeEvent(QResizeEvent *) override { updateBounds(); }
    void showEvent(QShowEvent *) override
    {
        updateBounds();
        syncSurface();
    }
    void hideEvent(QHideEvent *) override
    {
        if (controller)
            controller->put_IsVisible(FALSE);
    }
    bool event(QEvent *event) override
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        if (event->type() == QEvent::DevicePixelRatioChange)
            updateBounds();
#endif
        return WebView::event(event);
    }

private:
    void updateBounds()
    {
        if (controller) {
            RECT bounds{};
            GetClientRect(reinterpret_cast<HWND>(winId()), &bounds);
            controller->put_Bounds(bounds);
        }
    }

    void error(HRESULT hr)
    {
        if (controller)
            controller->Close();
        browser.Reset();
        controller.Reset();
        emit failed(QStringLiteral("无法启动 WebView2，请安装或修复 Microsoft Edge WebView2 运行时。\n错误码 0x%1")
                    .arg(quint32(hr), 8, 16, QLatin1Char('0')));
    }

    void createController(ICoreWebView2Environment *env)
    {
        environment = env;
        auto ready = Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [self = QPointer<EdgeView>(this)](HRESULT hr, ICoreWebView2Controller *value) -> HRESULT {
                if (!self) {
                    if (value)
                        value->Close();
                    return S_OK;
                }
                if (SUCCEEDED(hr) && value)
                    hr = self->initialize(value);
                if (FAILED(hr) || !value)
                    self->error(hr);
                return S_OK;
            });
        HRESULT hr = env->CreateCoreWebView2Controller(reinterpret_cast<HWND>(winId()), ready.Get());
        if (FAILED(hr))
            error(hr);
    }

    HRESULT initialize(ICoreWebView2Controller *value)
    {
        controller = value;
        syncSurface();
        HRESULT hr = controller->get_CoreWebView2(&browser);
        if (FAILED(hr))
            return hr;
        ComPtr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(browser->get_Settings(&settings))) {
            settings->put_AreDevToolsEnabled(FALSE);
            settings->put_IsStatusBarEnabled(FALSE);
            settings->put_AreHostObjectsAllowed(FALSE);
            settings->put_IsZoomControlEnabled(FALSE);
            ComPtr<ICoreWebView2Settings3> settings3;
            if (SUCCEEDED(settings.As(&settings3)))
                settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        }
        EventRegistrationToken token{};
        hr = browser->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        if (FAILED(hr)) return hr;
        hr = browser->add_WebResourceRequested(
            Microsoft::WRL::Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                [env = environment](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *args) {
                    return resourceRequest(env.Get(), args);
                }).Get(), &token);
        if (FAILED(hr)) return hr;
        hr = browser->add_NavigationStarting(
            Microsoft::WRL::Callback<ICoreWebView2NavigationStartingEventHandler>(
                [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
                    LPWSTR uri = nullptr;
                    args->get_Uri(&uri);
                    return args->put_Cancel(takeString(uri) != entry);
                }).Get(), &token);
        if (FAILED(hr)) return hr;
        hr = browser->add_NewWindowRequested(
            Microsoft::WRL::Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) {
                    return args->put_Handled(TRUE);
                }).Get(), &token);
        if (FAILED(hr)) return hr;
        hr = browser->add_WebMessageReceived(
            Microsoft::WRL::Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                [self = QPointer<EdgeView>(this)](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *args) -> HRESULT {
                    LPWSTR source = nullptr;
                    args->get_Source(&source);
                    if (takeString(source) != entry || !self)
                        return S_OK;
                    LPWSTR text = nullptr;
                    if (SUCCEEDED(args->TryGetWebMessageAsString(&text)))
                        emit self->received(takeString(text).toUtf8());
                    return S_OK;
                }).Get(), &token);
        if (FAILED(hr)) return hr;
        updateBounds();
        syncSurface();
        return browser->Navigate(L"https://dnote.invalid/index.html");
    }

    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> browser;
};
}

Platform::WebView *Platform::WebView::create(QWidget *parent)
{
    return new EdgeView(parent);
}
