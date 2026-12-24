#pragma once

#include <QKeySequence>
#include <QMap>
#include <QObject>

/**
 * @brief Platform-neutral global keyboard shortcut service.
 *
 * start() applies the given action-to-key mapping and emits triggered() when
 * one of the registered shortcuts is pressed. Implementations own their
 * native thread/event-loop details and stop them in stop()/destructor.
 */
class GlobalHotkey : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Constructs an idle shortcut service.
     */
    explicit GlobalHotkey(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    /**
     * @brief Stops native shortcut resources.
     */
    ~GlobalHotkey() override = default;

    /**
     * @brief Starts or replaces the active shortcut bindings.
     * @param bindings Logical action name -> key sequence; empty sequences are ignored.
     * @return true when the backend started, false when shortcuts are unavailable.
     */
    virtual bool start(const QMap<QString, QKeySequence> &bindings) = 0;

    /**
     * @brief Stops shortcut dispatch and releases native resources synchronously.
     */
    virtual void stop() = 0;

    /**
     * @brief Returns the latest startup/registration error, empty when none.
     */
    virtual QString lastError() const = 0;

signals:
    /**
     * @brief Emitted when a registered shortcut is pressed.
     * @param action Logical action name such as "new" or "toggle".
     */
    void triggered(const QString &action);
};

/**
 * @brief Creates the platform-specific global shortcut service.
 * @param parent QObject owner.
 */
GlobalHotkey *createGlobalHotkey(QObject *parent = nullptr);
