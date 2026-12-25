#pragma once

#include "WebBridge.h"

class RecallWindow;

/**
 * @brief Narrow QWebChannel bridge for recall.html.
 */
class RecallBridge : public WebBridge
{
    Q_OBJECT
public:
    explicit RecallBridge(RecallWindow *window, QObject *parent = nullptr);

    void pushEvent(const QString &event, const QJsonObject &payload = QJsonObject())
    {
        sendEvent(event, payload);
    }

protected:
    BridgeResult handle(const QString &method, const QJsonObject &params) override;

private:
    RecallWindow *m_window = nullptr;
};
