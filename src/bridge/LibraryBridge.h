#pragma once

#include "WebBridge.h"

class LibraryWindow;

/**
 * @brief Narrow QWebChannel bridge for library.html.
 */
class LibraryBridge : public WebBridge
{
    Q_OBJECT
public:
    explicit LibraryBridge(LibraryWindow *window, QObject *parent = nullptr);

    void pushEvent(const QString &event, const QJsonObject &payload = QJsonObject())
    {
        sendEvent(event, payload);
    }

protected:
    BridgeResult handle(const QString &method, const QJsonObject &params) override;

private:
    LibraryWindow *m_window = nullptr;
};
