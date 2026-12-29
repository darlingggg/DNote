#pragma once

#include <QWidget>
#include <QColor>
#include <functional>

namespace Platform {

// A native browser child. Each instance owns one local page and one message
// endpoint. System integrations never expose QObject or filesystem access.
class WebView : public QWidget
{
    Q_OBJECT
public:
    using Callback = std::function<void(const QVariant &)>;
    static WebView *create(QWidget *parent);
    static QByteArray resource(const QString &path, QByteArray &mime);
    static QVariant decode(const QByteArray &json);

    virtual void evaluate(const QString &source, Callback callback = {}) = 0;
    void setBackground(const QColor &color);
    void setPageReady(bool ready);
    bool isPageReady() const { return ready; }
    virtual void reload() = 0;
    virtual void focusPage() = 0;

signals:
    void received(const QByteArray &message);
    void failed(const QString &reason);

protected:
    explicit WebView(QWidget *parent);
    virtual void syncSurface() = 0;

private:
    bool ready = false;
};

} // namespace Platform
