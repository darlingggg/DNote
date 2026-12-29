#include "platform/WebView.h"

#include <QApplication>
#include <QTimer>
#include <QWindow>
#include <QPlatformSurfaceEvent>
#include <QUrl>
#include <memory>
#include <QSet>

// GLib headers also declare fields called "signals" and "slots".
#undef signals
#undef slots
#include <gtk/gtkx.h>
#include <gdk/gdkx.h>
#include <webkit2/webkit2.h>

namespace {
constexpr auto entry = "dnote://app/index.html";

void serve(WebKitURISchemeRequest *request, gpointer)
{
    const QUrl url(QString::fromUtf8(webkit_uri_scheme_request_get_uri(request)));
    QByteArray mime;
    const auto bytes = url.host() == "app"
        ? Platform::WebView::resource(url.path(), mime) : QByteArray();
    if (bytes.isEmpty()) {
        auto *error = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Unknown DNote resource");
        webkit_uri_scheme_request_finish_error(request, error);
        g_error_free(error);
        return;
    }
    GBytes *data = g_bytes_new(bytes.constData(), bytes.size());
    auto *stream = g_memory_input_stream_new_from_bytes(data);
    webkit_uri_scheme_request_finish(request, stream, bytes.size(), mime.constData());
    g_object_unref(stream);
    g_bytes_unref(data);
}

WebKitWebContext *context()
{
    // Qt's Linux dispatcher services GTK's default GLib main context.
    static auto *shared = []() -> WebKitWebContext * {
        gdk_set_allowed_backends("x11");
        if (!gtk_init_check(nullptr, nullptr))
            return nullptr;
        auto *ctx = webkit_web_context_new_ephemeral();
        webkit_web_context_register_uri_scheme(ctx, "dnote", serve, nullptr, nullptr);
        auto *security = webkit_web_context_get_security_manager(ctx);
        webkit_security_manager_register_uri_scheme_as_secure(security, "dnote");
        webkit_security_manager_register_uri_scheme_as_cors_enabled(security, "dnote");
        return ctx;
    }();
    return shared;
}

// These views all render the same bundled app. Share a WebKit content
// process, but give each note its own message handler and document.
QSet<WebKitWebView *> pages;

class GtkView final : public Platform::WebView
{
public:
    explicit GtkView(QWidget *parent) : WebView(parent)
    {
        QTimer::singleShot(0, this, &GtkView::initialize);
    }

    ~GtkView() override { destroyPlug(); }

    void destroyPlug()
    {
        if (!plug)
            return;
        auto *manager = webkit_web_view_get_user_content_manager(browser);
        g_signal_handlers_disconnect_by_data(manager, this);
        webkit_user_content_manager_unregister_script_message_handler(manager, "dnote");
        pages.remove(browser);
        gtk_widget_destroy(plug);
        plug = nullptr;
        browser = nullptr;
        // GTK and Qt use separate X11 connections. Finish GTK teardown
        // before Qt destroys the parent XID and all of its child windows.
        gdk_display_sync(gdk_display_get_default());
    }

    void evaluate(const QString &source, Callback callback) override
    {
        if (!browser) {
            if (callback) callback({});
            return;
        }
        const auto script = source.toUtf8();
        auto *done = callback ? new Callback(std::move(callback)) : nullptr;
        webkit_web_view_evaluate_javascript(browser, script.constData(), script.size(), nullptr,
            nullptr, nullptr, done ? &GtkView::evaluated : nullptr, done);
    }

    void reload() override
    {
        setPageReady(false);
        if (browser) webkit_web_view_reload(browser);
    }

    void syncSurface() override
    {
        if (!browser) return;
        const auto color = palette().color(QPalette::Window);
        const GdkRGBA background{color.redF(), color.greenF(), color.blueF(), 1};
        webkit_web_view_set_background_color(browser, &background);
        updateBounds();
    }
    void focusPage() override
    {
        setFocus();
        if (!browser || !isVisible() || !isPageReady() || !gtk_widget_get_window(plug))
            return;
        gtk_widget_grab_focus(GTK_WIDGET(browser));
        gdk_window_focus(gtk_widget_get_window(plug), GDK_CURRENT_TIME);
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::PlatformSurface
            && static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()
                   == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
            destroyPlug();
        return WebView::eventFilter(object, event);
    }

    void resizeEvent(QResizeEvent *) override { updateBounds(); }
    void showEvent(QShowEvent *) override
    {
        if (plug) {
            gtk_widget_show_all(plug);
            updateBounds();
        }
    }
    void hideEvent(QHideEvent *) override { if (plug) gtk_widget_hide(plug); }

private:
    static void evaluated(GObject *object, GAsyncResult *result, gpointer data)
    {
        std::unique_ptr<Callback> done(static_cast<Callback *>(data));
        JSCValue *value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), result, nullptr);
        char *json = value ? jsc_value_to_json(value, 0) : nullptr;
        const QVariant decoded = json ? decode(json) : QVariant();
        g_free(json);
        if (value) g_object_unref(value);
        (*done)(decoded);
    }

    static void receive(WebKitUserContentManager *, WebKitJavascriptResult *result, gpointer data)
    {
        auto *self = static_cast<GtkView *>(data);
        if (g_strcmp0(webkit_web_view_get_uri(self->browser), entry) != 0)
            return;
        auto *value = webkit_javascript_result_get_js_value(result);
        if (!jsc_value_is_string(value))
            return;
        char *json = jsc_value_to_string(value);
        emit self->received(QByteArray(json));
        g_free(json);
    }

    static gboolean policy(WebKitWebView *, WebKitPolicyDecision *decision,
                           WebKitPolicyDecisionType type, gpointer)
    {
        if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE)
            return FALSE;
        auto *action = webkit_navigation_policy_decision_get_navigation_action(
            WEBKIT_NAVIGATION_POLICY_DECISION(decision));
        const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(action));
        if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && g_strcmp0(uri, entry) == 0)
            return FALSE;
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }

    void updateBounds()
    {
        if (!plug) return;
        const auto scale = devicePixelRatioF() / gtk_widget_get_scale_factor(plug);
        const int w = qMax(1, qRound(width() * scale));
        const int h = qMax(1, qRound(height() * scale));
        if (auto *native = gtk_widget_get_window(plug)) {
            // GtkPlug expects a GtkSocket to map and allocate the embedded
            // window. Here Qt owns that socket, so perform those two steps.
            GtkAllocation allocation{0, 0, w, h};
            gtk_widget_size_allocate(plug, &allocation);
            gdk_window_move_resize(native, 0, 0, w, h);
            if (isVisible() && isPageReady())
                gdk_window_show(native);
            else
                gdk_window_hide(native);
        }
    }

    void initialize()
    {
        if (QGuiApplication::platformName() != "xcb" || !context()) {
            emit failed(QStringLiteral("WebKitGTK 需要 X11，请使用 xcb 平台启动。"));
            return;
        }
        // GtkPlug embeds an X11 child directly in the native Qt widget.
        plug = gtk_plug_new(static_cast<Window>(winId()));
        windowHandle()->installEventFilter(this);
        window()->windowHandle()->installEventFilter(this);
        if (pages.isEmpty()) {
            browser = WEBKIT_WEB_VIEW(webkit_web_view_new_with_context(context()));
        } else {
            // The related page must start with the same rendering settings,
            // including its software compositor, before the first navigation.
            auto *channel = webkit_user_content_manager_new();
            browser = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
                "related-view", *pages.cbegin(),
                "settings", webkit_web_view_get_settings(*pages.cbegin()),
                "user-content-manager", channel, nullptr));
            g_object_unref(channel);
        }
        pages.insert(browser);
        // Accelerated surfaces can stay blank when the XEmbed parent has a
        // different visual (notably Xvfb and XWayland). Notes are text-first.
        webkit_settings_set_hardware_acceleration_policy(webkit_web_view_get_settings(browser),
                                                         WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);
        auto *manager = webkit_web_view_get_user_content_manager(browser);
        g_signal_connect(manager, "script-message-received::dnote", G_CALLBACK(receive), this);
        webkit_user_content_manager_register_script_message_handler(manager, "dnote");
        g_signal_connect(browser, "decide-policy", G_CALLBACK(policy), nullptr);
        gtk_container_add(GTK_CONTAINER(plug), GTK_WIDGET(browser));
        if (isVisible())
            gtk_widget_show_all(plug);
        syncSurface();
        webkit_web_view_load_uri(browser, entry);
    }

    GtkWidget *plug = nullptr;
    WebKitWebView *browser = nullptr;
};
}

Platform::WebView *Platform::WebView::create(QWidget *parent)
{
    return new GtkView(parent);
}
