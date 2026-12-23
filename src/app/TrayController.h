#pragma once

#include <QObject>

class DBusMenu;
class QMenu;
class StatusNotifierItem;

/**
 * @brief DDE tray icon and menu controller.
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
     * @brief Unregisters the SNI item and destroys the menu.
     */
    ~TrayController() override;

    /**
     * @brief Creates the menu and registers the SNI item.
     * @return true when the tray item was registered.
     */
    bool start();

signals:
    /**
     * @brief Requests opening preferences.
     */
    void preferencesRequested();

    /**
     * @brief Requests opening the memory recall window.
     */
    void recallRequested();

    /**
     * @brief Requests creating a new note.
     */
    void newNoteRequested();

    /**
     * @brief Requests showing all notes.
     */
    void showAllRequested();

    /**
     * @brief Requests hiding all notes.
     */
    void hideAllRequested();

    /**
     * @brief Requests opening the note library.
     */
    void libraryRequested();

    /**
     * @brief Requests choosing a folder to import into the note library.
     */
    void importLibraryFolderRequested();

    /**
     * @brief Requests choosing Markdown files to import.
     */
    void importMarkdownRequested();

    /**
     * @brief Requests choosing notes and a directory to export.
     */
    void exportMarkdownRequested();

    /**
     * @brief Requests showing the About dialog.
     */
    void aboutRequested();

    /**
     * @brief Requests quitting the application.
     */
    void quitRequested();

private:
    /**
     * @brief Pops up the tray menu at the cursor.
     */
    void showMenu();

    StatusNotifierItem *m_item = nullptr;
    QMenu *m_menu = nullptr;
    DBusMenu *m_dbusMenu = nullptr;
    bool m_menuExported = false;
};
