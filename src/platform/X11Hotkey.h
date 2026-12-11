#pragma once

#include <QKeySequence>
#include <QMap>
#include <QThread>

#include <atomic>

/**
 * @brief Global X11 shortcut grabber running on a dedicated thread.
 */
class X11Hotkey : public QThread
{
    Q_OBJECT
public:
    /**
     * @brief Constructs an idle hotkey thread.
     */
    explicit X11Hotkey(QObject *parent = nullptr);

    /**
     * @brief Stops and joins the thread.
     */
    ~X11Hotkey() override;

    /**
     * @brief Sets the action-to-key mapping used by the next run().
     */
    void setBindings(const QMap<QString, QKeySequence> &bindings);

    /**
     * @brief Clears the stop flag before start().
     */
    void prepareStart();

    /**
     * @brief Requests the event loop to stop.
     */
    void stop();

signals:
    /**
     * @brief Emitted when a registered shortcut is pressed.
     * @param action Logical action name such as "new" or "toggle".
     */
    void triggered(const QString &action);

protected:
    /**
     * @brief Grabs keys, pumps X events and emits triggered().
     */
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
