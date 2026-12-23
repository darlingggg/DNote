#pragma once

#include <QObject>

class NoteManager;
class NoteStore;
class Settings;
class TrayController;
class X11Hotkey;

/**
 * @brief Application composition root: notes, tray and global shortcuts.
 */
class AppController : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Constructs an unstarted controller.
     */
    explicit AppController(QObject *parent = nullptr);

    /**
     * @brief Stops the hotkey thread.
     */
    ~AppController() override;

    /**
     * @brief Creates stores, loads notes, starts the tray and shortcuts.
     */
    void start();

    /**
     * @brief Dispatches a CLI or hotkey action.
     * @param command One of new/show-all/hide-all/toggle/library/preferences/quit/about,
     *        or import-library:<directory>.
     */
    void handleCommand(const QString &command);

    /**
     * @brief Shows the About dialog.
     */
    void showAbout();

private:
    /**
     * @brief Stops and restarts the X11 shortcut thread with current settings.
     */
    void restartHotkeys();

    NoteStore *m_store = nullptr;
    Settings *m_settings = nullptr;
    NoteManager *m_manager = nullptr;
    TrayController *m_tray = nullptr;
    X11Hotkey *m_hotkey = nullptr;
    bool m_preferencesVisible = false;
};
