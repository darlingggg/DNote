#pragma once

#include "ai/OpenCodeConfig.h"
#include "model/Note.h"
#include "sync/CloudSyncState.h"

#include <QKeySequence>
#include <QList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class LibraryWindow;
class QPushButton;
class QProgressBar;
class QStackedWidget;

/**
 * @brief Preferences window for shortcuts and local data.
 */
class PreferencesWindow : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds the preferences UI.
     */
    explicit PreferencesWindow(QWidget *parent = nullptr);

    /**
     * @brief Populates the three shortcut editors.
     */
    void setShortcuts(const QKeySequence &newShortcut,
                      const QKeySequence &showAllShortcut,
                      const QKeySequence &hideAllShortcut);

    /**
     * @brief Populates the global memory recall shortcut editor.
     */
    void setRecallShortcut(const QKeySequence &shortcut);

    /**
     * @brief Populates the global feature center shortcut editor.
     */
    void setFeatureCenterShortcut(const QKeySequence &shortcut);

    /**
     * @brief Updates the active/library counts on the data page.
     */
    void setDataCounts(int active, int library);

    /**
     * @brief Replaces the note list shown on the embedded library page.
     */
    void setLibraryNotes(const QList<Note> &notes);

    /**
     * @brief Refreshes one note row on the embedded library page after a save.
     */
    void updateLibraryNote(const Note &note);

    /**
     * @brief Switches the feature center to the library page.
     */
    void showLibraryPage();

    /**
     * @brief Updates the edge-docking checkbox without emitting a change.
     */
    void setDockAtEdges(bool enabled);

    /**
     * @brief Updates the default body font shown on the general page.
     */
    void setDefaultFontFamily(const QString &family);

    /**
     * @brief Populates the two window-scoped AI shortcut editors.
     */
    void setAiShortcuts(const QKeySequence &translateShortcut,
                        const QKeySequence &explainShortcut);

    /**
     * @brief Populates provider/model choices from OpenCode configuration.
     * @param providers Available OpenAI-compatible providers.
     * @param providerId Currently selected provider id.
     * @param modelId Currently selected model id.
     * @param errorMessage Optional configuration read error to show.
     */
    void setAiProviders(const QList<OpenCodeProvider> &providers,
                        const QString &providerId, const QString &modelId,
                        const QString &errorMessage = QString());

    /**
     * @brief Updates the small status/error text on the AI page.
     */
    void setAiStatusMessage(const QString &message);

    /**
     * @brief Updates the automatic memory checkbox without emitting.
     */
    void setMemoryEnabled(bool enabled);

    /**
     * @brief Updates memory coverage counts and the latest pending error.
     * @param organizing Shows the organizing status instead of stale error text.
     */
    void setMemoryStatus(int extractedNotes, int pendingNotes, const QString &lastError,
                         bool organizing = false);

    /**
     * @brief Populates cloud login fields, action availability and status text.
     */
    void setCloudSessionState(const QString &serverUrl, const QString &username,
                              bool loggedIn, const QString &statusMessage = QString());

    /**
     * @brief Updates the cloud status/error text.
     */
    void setCloudStatusMessage(const QString &message);

    /**
     * @brief Disables cloud actions and fields while a worker operation runs.
     */
    void setCloudBusy(bool busy);

    /**
     * @brief Enables or disables the cancel button during the busy phase.
     */
    void setCloudCancelEnabled(bool enabled);

    /**
     * @brief Clears the transient password input after auth succeeds or fails.
     */
    void clearCloudPassword();

    /**
     * @brief Updates the automatic update check checkbox without emitting.
     */
    void setUpdateAutoCheck(bool enabled);

    /**
     * @brief Updates the current application version label on the update page.
     */
    void setUpdateCurrentVersion(const QString &version);

    /**
     * @brief Updates the software update status/error text.
     */
    void setUpdateStatusMessage(const QString &message);

    /**
     * @brief Shows release notes as plain text; empty hides the notes block.
     */
    void setUpdateReleaseNotes(const QString &notes);

    /**
     * @brief Updates whether a newer version is available and install capability.
     */
    void setUpdateAvailable(bool available, bool canInstall,
                            const QString &installBlockReason = QString());

    /**
     * @brief Marks the downloaded package as verified and ready to install.
     */
    void setUpdateInstallReady(bool ready);

    /**
     * @brief Updates busy action states for checking/downloading/installing.
     */
    void setUpdateBusy(bool checking, bool downloading, bool installing);

    /**
     * @brief Updates download progress on the update page.
     */
    void setUpdateDownloadProgress(qint64 received, qint64 total);

signals:
    /**
     * @brief Emitted when any shortcut editor changes.
     */
    void shortcutsChanged(const QKeySequence &newShortcut,
                          const QKeySequence &showAllShortcut,
                          const QKeySequence &hideAllShortcut);

    /**
     * @brief Emitted when the user asks to restore defaults.
     */
    void restoreDefaultsRequested();

    /**
     * @brief Emitted when the global memory recall shortcut changes.
     */
    void recallShortcutChanged(const QKeySequence &shortcut);

    /**
     * @brief Emitted when the global feature center shortcut changes.
     */
    void featureCenterShortcutChanged(const QKeySequence &shortcut);

    /**
     * @brief Emitted when the user asks to open the data directory.
     */
    void openDataDirRequested();

    /**
     * @brief Emitted when the edge-docking checkbox changes.
     */
    void dockAtEdgesChanged(bool enabled);

    /**
     * @brief Emitted when the default body font changes; empty restores the built-in default font.
     */
    void defaultFontFamilyChanged(const QString &family);

    /**
     * @brief Emitted when either AI shortcut editor changes.
     */
    void aiShortcutsChanged(const QKeySequence &translateShortcut,
                            const QKeySequence &explainShortcut);

    /**
     * @brief Emitted when the selected OpenCode provider/model changes.
     */
    void aiSelectionChanged(const QString &provider, const QString &model);

    /**
     * @brief Emitted when automatic note memory extraction is toggled.
     */
    void memoryEnabledChanged(bool enabled);

    /**
     * @brief Emitted when the user asks to extract all pending memories now.
     */
    void organizeMemoryRequested();

    /**
     * @brief Emitted when the user asks to log in to cloud sync.
     */
    void cloudLoginRequested(const QString &serverUrl, const QString &username,
                             const QString &password);

    /**
     * @brief Emitted when the user asks to register a cloud account and log in.
     */
    void cloudRegisterRequested(const QString &serverUrl, const QString &username,
                                const QString &password);

    /**
     * @brief Emitted when the user asks to log out of cloud sync.
     */
    void cloudLogoutRequested();

    /**
     * @brief Emitted when the user asks to upload the current cloud snapshot.
     */
    void cloudUploadRequested();

    /**
     * @brief Emitted when the user asks to restore the latest cloud snapshot.
     */
    void cloudRestoreRequested();

    /**
     * @brief Emitted when the user asks to cancel the running cloud operation.
     */
    void cloudCancelRequested();

    /**
     * @brief Emitted when the user asks to check for software updates.
     */
    void checkUpdateRequested();

    /**
     * @brief Emitted when the user asks to download the available update.
     */
    void downloadUpdateRequested();

    /**
     * @brief Emitted when the user asks to cancel the running update download.
     */
    void cancelUpdateDownloadRequested();

    /**
     * @brief Emitted when the user asks to install the downloaded update and restart.
     */
    void installUpdateRequested();

    /**
     * @brief Emitted when the user asks to skip the available version.
     */
    void skipUpdateVersionRequested();

    /**
     * @brief Emitted when the automatic update check checkbox changes.
     */
    void updateAutoCheckChanged(bool enabled);

    /**
     * @brief Emitted when the user asks to create a new note.
     */
    void newNoteRequested();

    /**
     * @brief Emitted when the user asks to show all notes.
     */
    void showAllRequested();

    /**
     * @brief Emitted when the user asks to hide all notes.
     */
    void hideAllRequested();

    /**
     * @brief Emitted when the user asks to open the note library.
     */
    void libraryRequested();

    /**
     * @brief Emitted when the user asks to view a library note.
     */
    void libraryViewRequested(const QString &id);

    /**
     * @brief Emitted when the user asks to delete a library note.
     */
    void libraryDeleteRequested(const QString &id);

    /**
     * @brief Emitted when the user asks to open memory recall.
     */
    void recallRequested();

    /**
     * @brief Emitted when the user asks to import Markdown files.
     */
    void importMarkdownRequested();

    /**
     * @brief Emitted when the user asks to import a folder into the library.
     */
    void importLibraryFolderRequested();

    /**
     * @brief Emitted when the user asks to export notes as Markdown.
     */
    void exportMarkdownRequested();

    /**
     * @brief Emitted when the user asks to quit the application.
     */
    void quitRequested();

    /**
     * @brief Emitted when the preferences window is shown or hidden.
     */
    void visibilityChanged(bool visible);

protected:
    /**
     * @brief Paints the window shadow and white card.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Emits visibilityChanged(true) and repaints editors.
     */
    void showEvent(QShowEvent *event) override;

    /**
     * @brief Emits visibilityChanged(false).
     */
    void hideEvent(QHideEvent *event) override;

    /**
     * @brief Closes the feature center when Escape is pressed.
     */
    void keyPressEvent(QKeyEvent *event) override;

private:
    /**
     * @brief Builds the note actions and quick navigation page.
     */
    QWidget *buildActionsPage();

    /**
     * @brief Builds the import/export page.
     */
    QWidget *buildTransferPage();

    /**
     * @brief Builds the shortcuts page.
     */
    QWidget *buildShortcutsPage();

    /**
     * @brief Builds the data page.
     */
    QWidget *buildDataPage();

    /**
     * @brief Builds the general behavior page.
     */
    QWidget *buildGeneralPage();

    /**
     * @brief Builds the OpenCode AI settings page.
     */
    QWidget *buildAiPage();

    /**
     * @brief Builds the embedded note library page.
     */
    QWidget *buildLibraryPage();

    /**
     * @brief Builds the cloud sync account and action page.
     */
    QWidget *buildCloudPage();

    /**
     * @brief Builds the software update page.
     */
    QWidget *buildUpdatePage();

    /**
     * @brief Enables cloud buttons and fields according to busy/logged-in state.
     */
    void updateCloudActionState();

    /**
     * @brief Enables update buttons according to the current state.
     */
    void updateUpdateActionState();

    /**
     * @brief Emits the current shortcut values.
     */
    void emitShortcuts();

    /**
     * @brief Emits the current window-scoped AI shortcut values.
     */
    void emitAiShortcuts();

    /**
     * @brief Emits the current global memory recall shortcut.
     */
    void emitRecallShortcut();

    /**
     * @brief Emits the current global feature center shortcut.
     */
    void emitFeatureCenterShortcut();

    /**
     * @brief Fills model choices for the selected provider.
     */
    void populateAiModels(const QString &providerId, const QString &preferredModel);

    /**
     * @brief Emits the current provider/model selection.
     */
    void emitAiSelection();

    QStackedWidget *m_stack = nullptr;
    QPushButton *m_shortcutTab = nullptr;
    QPushButton *m_generalTab = nullptr;
    QPushButton *m_dataTab = nullptr;
    QPushButton *m_aiTab = nullptr;
    QPushButton *m_cloudTab = nullptr;
    QKeySequenceEdit *m_newEdit = nullptr;
    QKeySequenceEdit *m_showAllEdit = nullptr;
    QKeySequenceEdit *m_hideAllEdit = nullptr;
    QKeySequenceEdit *m_recallEdit = nullptr;
    QKeySequenceEdit *m_featureCenterEdit = nullptr;
    QKeySequenceEdit *m_aiTranslateEdit = nullptr;
    QKeySequenceEdit *m_aiExplainEdit = nullptr;
    QComboBox *m_aiProviderCombo = nullptr;
    QComboBox *m_aiModelCombo = nullptr;
    QLabel *m_aiStatusLabel = nullptr;
    QCheckBox *m_memoryCheckbox = nullptr;
    QLabel *m_memoryStatusLabel = nullptr;
    QPushButton *m_organizeMemoryButton = nullptr;
    QList<OpenCodeProvider> m_aiProviders;
    QLineEdit *m_cloudServerEdit = nullptr;
    QLineEdit *m_cloudUserEdit = nullptr;
    QLineEdit *m_cloudPasswordEdit = nullptr;
    QLabel *m_cloudStatusLabel = nullptr;
    QPushButton *m_cloudLoginButton = nullptr;
    QPushButton *m_cloudRegisterButton = nullptr;
    QPushButton *m_cloudLogoutButton = nullptr;
    QPushButton *m_cloudUploadButton = nullptr;
    QPushButton *m_cloudRestoreButton = nullptr;
    QPushButton *m_cloudCancelButton = nullptr;
    LibraryWindow *m_libraryWindow = nullptr;
    bool m_cloudLoggedIn = false;
    bool m_cloudBusy = false;
    bool m_cloudCancelEnabled = true;
    QLabel *m_updateCurrentLabel = nullptr;
    QLabel *m_updateStatusLabel = nullptr;
    QLabel *m_updateNotesLabel = nullptr;
    QLabel *m_updateInstallHintLabel = nullptr;
    QCheckBox *m_updateAutoCheck = nullptr;
    QProgressBar *m_updateProgress = nullptr;
    QPushButton *m_updateCheckButton = nullptr;
    QPushButton *m_updateDownloadButton = nullptr;
    QPushButton *m_updateCancelButton = nullptr;
    QPushButton *m_updateInstallButton = nullptr;
    QPushButton *m_updateSkipButton = nullptr;
    bool m_updateChecking = false;
    bool m_updateDownloading = false;
    bool m_updateInstalling = false;
    bool m_updateAvailable = false;
    bool m_updateInstallReady = false;
    bool m_updateCanInstall = true;
    QString m_updateInstallReason;
    QCheckBox *m_dockCheckbox = nullptr;
    QLabel *m_countsLabel = nullptr;
    QPushButton *m_defaultFontButton = nullptr;
    QPushButton *m_resetFontButton = nullptr;
    QString m_defaultFontFamily;
    QKeySequence m_acceptedNew;
    QKeySequence m_acceptedShowAll;
    QKeySequence m_acceptedHideAll;
    QKeySequence m_acceptedRecall;
    QKeySequence m_acceptedFeatureCenter;
    QKeySequence m_acceptedAiTranslate;
    QKeySequence m_acceptedAiExplain;
    bool m_updating = false;
};
