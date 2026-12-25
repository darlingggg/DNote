#pragma once

#include "WebBridge.h"

class PreferencesWindow;

/**
 * @brief Narrow QWebChannel bridge for preferences.html.
 */
class PreferencesBridge : public WebBridge
{
    Q_OBJECT
public:
    explicit PreferencesBridge(PreferencesWindow *window, QObject *parent = nullptr);

    void pushEvent(const QString &event, const QJsonObject &payload = QJsonObject())
    {
        sendEvent(event, payload);
    }

protected:
    BridgeResult handle(const QString &method, const QJsonObject &params) override;

private:
    PreferencesWindow *m_window = nullptr;
};
