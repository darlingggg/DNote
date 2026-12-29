#include "WebView.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace Platform {

WebView::WebView(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_DontCreateNativeAncestors);
    setAttribute(Qt::WA_NativeWindow);
    setFocusPolicy(Qt::StrongFocus);
}

QByteArray WebView::resource(const QString &path, QByteArray &mime)
{
    if (path == "/index.html")
        mime = "text/html";
    else if (path == "/app.js")
        mime = "application/javascript";
    else if (path == "/app.css")
        mime = "text/css";
    else
        return {};
    QFile input(":/ui" + path);
    return input.open(QIODevice::ReadOnly) ? input.readAll() : QByteArray();
}

QVariant WebView::decode(const QByteArray &json)
{
    const auto values = QJsonDocument::fromJson('[' + json + ']').array();
    return values.size() == 1 ? values.first().toVariant() : QVariant();
}

} // namespace Platform
