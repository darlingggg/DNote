#pragma once

#include <QJsonObject>
#include <QObject>
#include <functional>

class QWebEngineView;
class QWidget;

// Only this object is visible to the embedded, offline page. Each window
// supplies its own small set of commands, scoped to the current document.
class WebSurface final : public QObject
{
    Q_OBJECT
public:
    static void configure();
    explicit WebSurface(QWidget *parent);
    QWebEngineView *view;
    std::function<QJsonObject(const QString &, const QJsonObject &)> handle;

    Q_INVOKABLE QJsonObject request(const QString &command, const QJsonObject &args);

signals:
    void message(const QString &event, const QJsonObject &data);
};
