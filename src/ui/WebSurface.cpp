#include "WebSurface.h"

#include "Theme.h"
#include <QJsonDocument>
#include <QPainterPath>
#include <QEvent>
#include <QLabel>
#include <QPointer>
#include <QVBoxLayout>
#include <utility>

WebSurface::WebSurface(QWidget *parent)
    : QObject(parent), view(Platform::WebView::create(parent))
{
    view->setBackground(QColor(246, 247, 250));
#ifdef Q_OS_WIN
    parent->window()->installEventFilter(this);
#endif
    connect(view, &Platform::WebView::received, this, &WebSurface::receive, Qt::QueuedConnection);
    connect(view, &Platform::WebView::failed, this, [this](const QString &reason) {
        qWarning().noquote() << reason;
        auto *label = new QLabel(reason, view);
        label->setWordWrap(true);
        label->setAlignment(Qt::AlignCenter);
        label->setTextFormat(Qt::PlainText);
        if (!view->layout())
            new QVBoxLayout(view);
        view->layout()->addWidget(label);
    });
    connect(this, &WebSurface::message, this, [this](const QString &name, const QJsonObject &data) {
        const QJsonObject payload{{"event", name}, {"data", data}};
        if (view->isPageReady()) {
            send(payload);
            return;
        }
        // Native controls are already interactive while the browser starts.
        // Keep actions in order but retain only the latest panel/note state.
        if (name == "refresh" || name == "state" || name == "status") {
            pending.removeIf([&name](const QJsonObject &item) { return item.value("event") == name; });
        }
        pending.append(payload);
    });
}

bool WebSurface::eventFilter(QObject *object, QEvent *event)
{
    // A per-pixel translucent Qt backing store cannot composite a native
    // child HWND. Clip the window itself, including the browser corners.
    if (event->type() == QEvent::Resize || event->type() == QEvent::Show) {
        auto *window = static_cast<QWidget *>(object);
        const auto margin = Theme::ShadowMargin;
        QPainterPath shape;
        shape.addRoundedRect(window->rect().adjusted(margin, margin, -margin, -margin),
                             Theme::CornerRadius, Theme::CornerRadius);
        window->setMask(QRegion(shape.toFillPolygon().toPolygon()));
    }
    return QObject::eventFilter(object, event);
}

void WebSurface::send(const QJsonObject &payload)
{
    const QString json = QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact));
    view->evaluate(QStringLiteral("window.dnoteReceive?.(") + json + QStringLiteral(")"));
}

void WebSurface::receive(const QByteArray &bytes)
{
    const auto request = QJsonDocument::fromJson(bytes).object();
    const auto command = request.value("command").toString();
    if (!handle || command.isEmpty() || !request.value("args").isObject())
        return;
    if (command == "mounted") {
        view->setPageReady(true);
        for (const auto &payload : std::as_const(pending))
            send(payload);
        pending.clear();
        return;
    }
    // A command can close a window or open a native modal dialog.
    QPointer<WebSurface> guard(this);
    const auto result = handle(command, request.value("args").toObject());
    if (guard && request.value("id").isDouble())
        send({{"id", request.value("id")}, {"data", result}});
}
