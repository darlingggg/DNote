#pragma once

#include <QObject>

class QMenu;

/**
 * @brief Platform tray icon backend.
 *
 * TrayController owns the menu and action wiring; the backend only presents
 * the icon/menu to the desktop environment and reports activation events.
 */
class TrayBackend : public QObject
{
    Q_OBJECT
public:
    explicit TrayBackend(QObject *parent = nullptr)
        : QObject(parent)
    {
    }
    ~TrayBackend() override = default;

    /**
     * @brief Starts presenting the tray icon with the given menu.
     * @param menu Application tray menu owned by TrayController.
     * @return true when the tray item was registered/shown.
     */
    virtual bool start(QMenu *menu) = 0;

    /**
     * @brief Returns true when the backend exports the menu to the tray host.
     *
     * In that case the host renders the menu and TrayController must not also
     * pop up the QMenu locally.
     */
    virtual bool menuExported() const { return false; }

signals:
    /**
     * @brief Emitted when the tray icon is activated.
     */
    void activateRequested();

    /**
     * @brief Emitted for a secondary activation (for example double click).
     */
    void secondaryActivateRequested();

    /**
     * @brief Emitted when the host requests the context menu.
     */
    void contextMenuRequested();
};

/**
 * @brief Creates the platform-specific tray backend.
 */
TrayBackend *createTrayBackend(QObject *parent = nullptr);
