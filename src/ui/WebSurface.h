#pragma once

#include "platform/WebView.h"
#include <QJsonObject>

class WebSurface final : public QObject
{
    Q_OBJECT
public:
    explicit WebSurface(QWidget *parent);
    Platform::WebView *const view;
    std::function<QJsonObject(const QString &, const QJsonObject &)> handle;

signals:
    void message(const QString &event, const QJsonObject &data);

private:
    bool eventFilter(QObject *object, QEvent *event) override;
    void send(const QJsonObject &payload);
    void receive(const QByteArray &bytes);
    QList<QJsonObject> pending;
};
