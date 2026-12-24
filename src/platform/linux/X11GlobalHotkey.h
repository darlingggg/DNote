#pragma once

#include "platform/GlobalHotkey.h"

#include <QKeySequence>
#include <QMap>
#include <QThread>

#include <atomic>

/**
 * @brief Internal X11 key-grab worker thread.
 */
class X11HotkeyWorker : public QThread
{
    Q_OBJECT
public:
    explicit X11HotkeyWorker(QObject *parent = nullptr);
    ~X11HotkeyWorker() override;

    void setBindings(const QMap<QString, QKeySequence> &bindings);
    void prepareStart();
    void stop();

signals:
    void triggered(const QString &action);

protected:
    void run() override;

private:
    struct Grab {
        QString action;
        int keycode = 0;
        unsigned int modifiers = 0;
    };

    QMap<QString, QKeySequence> m_bindings;
    std::atomic_bool m_stop{false};
};

/**
 * @brief X11 global shortcut backend.
 */
class X11GlobalHotkey : public GlobalHotkey
{
    Q_OBJECT
public:
    explicit X11GlobalHotkey(QObject *parent = nullptr);
    ~X11GlobalHotkey() override;

    bool start(const QMap<QString, QKeySequence> &bindings) override;
    void stop() override;
    QString lastError() const override;

private:
    X11HotkeyWorker *m_worker = nullptr;
    QString m_lastError;
};
