#pragma once

#include <QObject>

class QMenu;
class TrayBackend;

/**
 * @brief Platform-neutral tray icon and menu controller.
 */
class TrayController : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Constructs an idle tray controller.
     */
    explicit TrayController(QObject *parent = nullptr);

    /**
     * @brief Unregisters the tray item and destroys the menu.
     */
    ~TrayController() override;

    /**
     * @brief Creates the menu and registers the SNI item.
     * @return true when the tray item was registered.
     */
    bool start();

signals:
    /**
     * @brief Requests opening the feature center window.
     */
    void featureCenterRequested();

    /**
     * @brief Requests creating a new note (tray middle click).
     */
    void newNoteRequested();

    /**
     * @brief Requests showing the About dialog.
     */
    void aboutRequested();

    /**
     * @brief Requests quitting the application from the tray menu.
     */
    void quitRequested();

private:
    /**
     * @brief Pops up the tray menu at the cursor.
     */
    void showMenu();

    TrayBackend *m_backend = nullptr;
    QMenu *m_menu = nullptr;
};
