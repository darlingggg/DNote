#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QObject>

/**
 * @brief Result returned by one bridge method call.
 */
struct BridgeResult
{
    bool ok = true;
    QJsonValue result = QJsonObject();
    QString error;

    static BridgeResult success(const QJsonValue &value = QJsonObject());
    static BridgeResult failure(const QString &message);
};

/**
 * @brief Base QWebChannel object shared by every DNote web surface.
 *
 * The page calls request(id, method, paramsJson). The bridge replies through
 * reply(id, ok, json) and pushes state changes through notify(event, json).
 */
class WebBridge : public QObject
{
    Q_OBJECT
public:
    explicit WebBridge(QObject *parent = nullptr);

    Q_INVOKABLE void request(const QString &id, const QString &method, const QString &paramsJson);

signals:
    void reply(const QString &id, bool ok, const QString &json);
    void notify(const QString &event, const QString &payloadJson);

protected:
    virtual BridgeResult handle(const QString &method, const QJsonObject &params) = 0;
    void sendEvent(const QString &event, const QJsonObject &payload = QJsonObject());
};
