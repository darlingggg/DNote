#include "LibraryBridge.h"

#include "ui/LibraryWindow.h"

LibraryBridge::LibraryBridge(LibraryWindow *window, QObject *parent)
    : WebBridge(parent)
    , m_window(window)
{
}

BridgeResult LibraryBridge::handle(const QString &method, const QJsonObject &params)
{
    if (method == QLatin1String("getState"))
        return BridgeResult::success(m_window->notesPayload());
    if (method == QLatin1String("view")) {
        emit m_window->viewRequested(params.value(QStringLiteral("id")).toString());
        return BridgeResult::success();
    }
    if (method == QLatin1String("delete")) {
        emit m_window->deleteRequested(params.value(QStringLiteral("id")).toString());
        return BridgeResult::success();
    }
    if (method == QLatin1String("close")) {
        m_window->hide();
        return BridgeResult::success();
    }
    if (method == QLatin1String("beginMove")) {
        m_window->beginMove();
        return BridgeResult::success();
    }
    return BridgeResult::failure(QStringLiteral("未知请求：%1").arg(method));
}
