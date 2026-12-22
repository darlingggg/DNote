#pragma once

#include "model/Note.h"

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QObject>

class AiController;
class ArchiveWindow;
class DockRail;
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
class QTimer;

/**
 * @brief Owns note lifetime, windows, archive, preferences and reminders.
 */
class NoteManager : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Creates a manager around existing store and settings objects.
     */
    NoteManager(NoteStore *store, Settings *settings, QObject *parent = nullptr);

    /**
     * @brief Releases dock rails that outlive the manager.
     */
    ~NoteManager() override;

    /**
     * @brief Loads notes and opens the active note windows.
     */
    void load();

    /**
     * @brief Creates and opens a new note.
     * @param color Initial background color.
     */
    void createNote(NoteColor color = NoteColor::Yellow);

    /**
     * @brief Shows every non-archived note.
     */
    void showAll();

    /**
     * @brief Hides every non-archived note.
     */
    void hideAll();

    /**
     * @brief Toggles visibility of all non-archived notes.
     */
    void toggleNotes();

    /**
     * @brief Opens or raises the archive window.
     */
    void showArchive();

    /**
     * @brief Opens or raises preferences.
     */
    void showPreferences();

    /**
     * @brief Opens or raises the memory recall window and focuses its input.
     */
    void showRecall();

    /**
     * @brief Opens the Markdown import dialog and starts a batch import.
     */
    void showImportMarkdownDialog();

    /**
     * @brief Opens the note export selector and starts a batch export.
     */
    void showExportMarkdownDialog();

    /**
     * @brief Starts importing explicit Markdown file paths.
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
     * @brief Archives a note and shows the undo toast; empty notes are deleted.
     */
    void archiveNote(const QString &id);

    /**
     * @brief Restores an archived note and opens its window.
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
     * @brief Returns all notes, including archived and hidden ones.
     */
    QList<Note> notes() const { return m_notes; }

    /**
     * @brief Returns archived notes sorted by modification time.
     */
    QList<Note> archivedNotes() const;

    /**
     * @brief Returns the number of non-archived notes.
     */
    int activeCount() const;

    /**
     * @brief Returns the number of archived notes.
     */
    int archivedCount() const;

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
     * @brief Emitted when active/archived counts change.
     */
    void dataCountsChanged(int active, int archived);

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
     * @brief Refreshes counts and archive/preferences UI.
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
    void onArchiveRequested(const QString &id);
    void onReminderDue(const QString &id);
    void onDragFinished(const QString &id, const QPoint &globalPosition);
    void organizeMemories();
    void updateMemoryStatus();
    void onRecallQuestion(const QString &question);

    enum class TransferDirection {
        Import,
        Export,
    };
    struct TransferJob
    {
        QString displayName;
        QString sourcePath;
        QString targetPath;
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
    RecallWindow *m_recallWindow = nullptr;
    QList<Note> m_notes;
    QHash<QString, NoteWindow *> m_windows;
    QHash<QString, DockRail *> m_dockRails;
    ArchiveWindow *m_archiveWindow = nullptr;
    PreferencesWindow *m_preferencesWindow = nullptr;
    Toast *m_toast = nullptr;
    ReminderScheduler *m_reminderScheduler = nullptr;
    QString m_lastArchivedId;
    bool m_quitting = false;
    bool m_quitWaitingForMemory = false;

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
