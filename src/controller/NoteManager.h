#pragma once

#include "model/Note.h"
#include "sync/CloudSyncState.h"
#include "sync/CloudTypes.h"
#include "update/UpdateTypes.h"

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QObject>

class AiController;
class CloudSyncService;
class DockRail;
class LibraryWindow;
class MemoryExtractor;
class MemoryRecall;
class MemoryStore;
class NoteStore;
class NoteWindow;
class PreferencesWindow;
class RecallWindow;
class ReminderScheduler;
class Settings;
class Toast;
class TransferProgressDialog;
class UpdateInstaller;
class UpdateService;
class QTimer;

/**
 * @brief Owns note lifetime, windows, note library, preferences and reminders.
 */
class NoteManager : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates a manager around existing store and settings objects.
     * @param cloudStatePath Optional cloud.json path used by tests.
     */
    NoteManager(NoteStore *store, Settings *settings, QObject *parent = nullptr,
                const QString &cloudStatePath = QString());

    /**
     * @brief Releases dock rails that outlive the manager.
     */
    ~NoteManager() override;

    /**
     * @brief Loads notes and opens the active note windows.
     */
    void load();

    /**
     * @brief Silently starts organizing pending memories after app startup.
     */
    void startMemoryExtractionOnStartup();

    /**
     * @brief Creates and opens a new note.
     * @param color Initial background color.
     * @param location Normalized library location; empty for unclassified.
     */
    void createNote(NoteColor color = NoteColor::Yellow,
                    const QString &location = QString());

    /**
     * @brief Shows the new-note location dialog and creates a note on accept.
     * @param color Initial background color.
     */
    void showNewNoteDialog(NoteColor color = NoteColor::Yellow);

    /**
     * @brief Shows every desktop note and any open library view window.
     */
    void showAll();

    /**
     * @brief Hides every desktop note and any open library view window.
     */
    void hideAll();

    /**
     * @brief Toggles visibility of desktop notes and open library view windows.
     */
    void toggleNotes();

    /**
     * @brief Opens or raises the note library window.
     */
    void showLibrary();

    /**
     * @brief Opens or raises preferences.
     */
    void showPreferences();

    /**
     * @brief Checks the update server for a newer release.
     * @param manual True for user-initiated checks; errors are shown on the page.
     */
    void checkForUpdates(bool manual = true);

    /**
     * @brief Runs the startup update check when enabled and not throttled.
     */
    void checkForUpdatesOnStartup();

    /**
     * @brief Downloads and verifies the available update package.
     */
    void downloadUpdate();

    /**
     * @brief Installs the verified package and restarts the application.
     */
    void installUpdate();

    /**
     * @brief Opens or raises the memory recall window and focuses its input.
     */
    void showRecall();

    /**
     * @brief Opens the Markdown import dialog and starts a batch import.
     */
    void showImportMarkdownDialog();

    /**
     * @brief Opens the folder chooser and imports Markdown files into the library.
     */
    void showImportLibraryFolderDialog();

    /**
     * @brief Imports every Markdown file under a folder into the note library.
     */
    void importMarkdownFolderToLibrary(const QString &directory);

    /**
     * @brief Opens the note export selector and starts a batch export.
     */
    void showExportMarkdownDialog();

    /**
     * @brief Starts importing explicit Markdown file paths as desktop notes.
     */
    void importMarkdownFiles(const QStringList &filePaths);

    /**
     * @brief Starts exporting selected notes to a directory.
     */
    void exportNotesToDirectory(const QStringList &noteIds, const QString &directory);

    /**
     * @brief Flushes and closes all windows, then quits the application.
     */
    void quit();

    /**
     * @brief Dispatches one CLI/hotkey command.
     */
    void handleCommand(const QString &command);

    /**
     * @brief Stores a note in the library and shows the undo toast; empty notes are deleted.
     */
    void storeNote(const QString &id);

    /**
     * @brief Opens a note window for a library note while keeping it in the library.
     */
    void viewLibraryNote(const QString &id);

    /**
     * @brief Takes a library note back to the desktop and opens its window.
     */
    void restoreNote(const QString &id);

    /**
     * @brief Shows, restores or expands a note by ID and hides the recall window.
     */
    bool openNoteById(const QString &id);

    /**
     * @brief Permanently deletes a note without asking for confirmation.
     * @return true when the note file and attachments were removed.
     */
    bool deleteNotePermanently(const QString &id);

    /**
     * @brief Docks a visible note to a screen edge in memory and closes its window.
     * @param edge Edge to dock to; None is rejected.
     * @param screenName Screen that owns the edge.
     * @return true when the note was docked and its window closed.
     */
    bool dockNote(const QString &id, DockEdge edge, const QString &screenName);

    /**
     * @brief Expands a docked note back into a window.
     */
    void expandDockedNote(const QString &id);

    /**
     * @brief Collapses a note into the nearest edge rail without saving to disk.
     */
    void collapseNote(const QString &id);

    /**
     * @brief Returns whether deleting a note needs a confirmation dialog.
     */
    static bool requiresDeleteConfirmation(const Note &note);

    /**
     * @brief Returns all notes, including library and hidden ones.
     */
    QList<Note> notes() const { return m_notes; }

    /**
     * @brief Returns all notes sorted by location and title.
     */
    QList<Note> libraryNotes() const;

    /**
     * @brief Returns the number of notes not in the library.
     */
    int activeCount() const;

    /**
     * @brief Returns the number of notes in the library.
     */
    int libraryCount() const;

    /**
     * @brief Returns the AI controller shared by note windows.
     */
    AiController *aiController() const { return m_aiController; }

    /**
     * @brief Returns the silent memory extractor used for Ctrl+S and exit.
     */
    MemoryExtractor *memoryExtractor() const { return m_memoryExtractor; }

    /**
     * @brief Returns the memory recall controller used by the recall window.
     */
    MemoryRecall *memoryRecall() const { return m_memoryRecall; }

signals:
    /**
     * @brief Emitted when shortcut preferences change.
     */
    void shortcutsChanged(const QKeySequence &newShortcut,
                          const QKeySequence &showAllShortcut,
                          const QKeySequence &hideAllShortcut);

    /**
     * @brief Emitted when the global recall shortcut changes.
     */
    void recallShortcutChanged(const QKeySequence &shortcut);

    /**
     * @brief Emitted when the global feature center shortcut changes.
     */
    void featureCenterShortcutChanged(const QKeySequence &shortcut);

    /**
     * @brief Emitted when active/library counts change.
     */
    void dataCountsChanged(int active, int library);

    /**
     * @brief Emitted when the preferences window is shown or hidden.
     */
    void preferencesVisibilityChanged(bool visible);

private:
    /**
     * @brief Finds a note by ID or returns nullptr.
     */
    Note *findNote(const QString &id);
    const Note *findNote(const QString &id) const;

    /**
     * @brief Creates or raises the window for a note.
     */
    NoteWindow *createWindow(Note &note);

    /**
     * @brief Refreshes counts and library/preferences UI.
     */
    void updateCounts();

    /**
     * @brief Refreshes the reminder scheduler snapshot.
     */
    void updateReminders();

    /**
     * @brief Saves one note, logs failures and reports the result.
     */
    bool saveNote(Note &note);

    /**
     * @brief Deletes attachments the saved document no longer references.
     *
     * Only called once a window is closed, because an open undo stack can still
     * bring a deleted image back.
     */
    void reconcileAttachments(Note &note);

    /**
     * @brief Rebuilds the edge rails from all docked, visible notes.
     */
    void rebuildDockRails();

    /**
     * @brief Returns the screen a docked note should be shown on.
     */
    QString screenNameFor(const Note &note) const;

    /**
     * @brief Returns a centered, cascading geometry for the next note.
     */
    QRect nextGeometry() const;

    /**
     * @brief Moves every note in one rail to a new edge.
     */
    void moveDockRail(DockEdge fromEdge, const QString &fromScreen,
                      DockEdge toEdge, const QString &toScreen);

    /**
     * @brief Shows a delete confirmation and performs the removal.
     */
    void confirmDelete(const QString &id, QWidget *parent);

    /**
     * @brief Closes and destroys a note window.
     */
    void closeWindow(const QString &id, bool allowClose = true);

    void onSaveRequested(const Note &note);
    void onManualSaveRequested(const QString &id);
    void onHideRequested(const QString &id);
    void onStoreRequested(const QString &id);
    void onReminderDue(const QString &id);
    void onDragFinished(const QString &id, const QPoint &globalPosition);
    void organizeMemories();
    void updateMemoryStatus();
    void onRecallQuestion(const QString &question);

    void cloudLogin(const QString &serverUrl, const QString &username, const QString &password,
                    bool registerAccount);
    void cloudLogout();
    void cloudUpload(bool overwrite);
    void cloudRestore();
    void onCloudAuthFinished(const QString &action, bool ok, const CloudAuthSession &session,
                             const CloudError &error);
    void onCloudLogoutFinished(bool ok, const CloudError &error);
    void onCloudUploadFinished(bool ok, const CloudUploadResult &result, const CloudError &error);
    void onCloudRestoreFinished(bool ok, const CloudRestoreResult &result, const CloudError &error);
    void saveCloudSettings();
    void setCloudStatus(const QString &message);
    void updateCloudUi(const QString &message = QString());
    void reloadAfterCloudRestore();

    void onUpdateCheckFinished(UpdateCheckResult result, const UpdateInfo &info,
                               const UpdateError &error);
    void onUpdateDownloadFinished(const QString &filePath, const UpdateError &error);
    void updateUpdateUi();
    void setUpdateStatus(const QString &message);

    enum class TransferDirection {
        Import,
        ImportLibrary,
        Export,
    };
    struct TransferJob
    {
        QString displayName;
        QString sourcePath;
        QString targetPath;
        QString location;
        Note note;
    };
    void beginTransfer(TransferDirection direction, const QList<TransferJob> &jobs);
    void onTransferTimer();
    void runTransferJob(int index);
    void finishTransfer();
    void closeTransferDialog();
    void openTransferResult();
    void cancelTransfer();

    NoteStore *m_store = nullptr;
    Settings *m_settings = nullptr;
    AiController *m_aiController = nullptr;
    MemoryStore *m_memoryStore = nullptr;
    MemoryExtractor *m_memoryExtractor = nullptr;
    MemoryRecall *m_memoryRecall = nullptr;
    CloudSyncService *m_cloudSync = nullptr;
    CloudSyncState *m_cloudState = nullptr;
    CloudSyncSettings m_cloudSettings;
    QString m_cloudStatusMessage;
    bool m_cloudBusy = false;
    bool m_cloudLastUploadOverwrite = false;
    bool m_cloudRestoreInProgress = false;
    UpdateService *m_updateService = nullptr;
    UpdateInstaller *m_updateInstaller = nullptr;
    UpdateInfo m_availableUpdate;
    QString m_updateStatusMessage;
    QString m_updatePackagePath;
    QString m_updatePackageSha256;
    bool m_updateChecking = false;
    bool m_updateDownloading = false;
    bool m_updateInstalling = false;
    bool m_updateAvailable = false;
    bool m_updateFromAutoCheck = false;
    RecallWindow *m_recallWindow = nullptr;
    QList<Note> m_notes;
    QHash<QString, NoteWindow *> m_windows;
    QHash<QString, DockRail *> m_dockRails;
    PreferencesWindow *m_preferencesWindow = nullptr;
    Toast *m_toast = nullptr;
    ReminderScheduler *m_reminderScheduler = nullptr;
    QString m_lastStoredId;
    bool m_creatingNote = false;
    bool m_quitting = false;

    TransferDirection m_transferDirection = TransferDirection::Import;
    QList<TransferJob> m_transferJobs;
    QTimer *m_transferTimer = nullptr;
    TransferProgressDialog *m_transferDialog = nullptr;
    QString m_transferOutputDir;
    QStringList m_lastImportIds;
    int m_transferNext = 0;
    int m_transferPendingRow = -1;
    bool m_transferRunning = false;
    bool m_transferCancelled = false;
};
