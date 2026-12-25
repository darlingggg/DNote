#pragma once

#include "ai/OpenCodeConfig.h"

#include "shell/FramelessWindow.h"

#include <QJsonObject>
#include <QKeySequence>
#include <QList>
#include <QString>

class PreferencesBridge;
class QCloseEvent;
class QHideEvent;
class QShowEvent;
class QWebEngineView;

/**
 * @brief Native window host for the WebEngine preferences page.
 */
class PreferencesWindow : public FramelessWindow
{
    Q_OBJECT
public:
    /**
     * @brief Creates the preferences window.
     */
    explicit PreferencesWindow(QWidget *parent = nullptr);

    /**
     * @brief Populates the three shortcut settings.
     */
    void setShortcuts(const QKeySequence &newShortcut,
                      const QKeySequence &showAllShortcut,
                      const QKeySequence &hideAllShortcut);

    /**
     * @brief Populates the global memory recall shortcut.
     */
    void setRecallShortcut(const QKeySequence &shortcut);

    /**
     * @brief Updates the active/library counts.
     */
    void setDataCounts(int active, int library);

    /**
     * @brief Updates the edge-docking checkbox without emitting a change.
     */
    void setDockAtEdges(bool enabled);

    /**
     * @brief Updates the default body font family.
     */
    void setDefaultFontFamily(const QString &family);

    /**
     * @brief Populates the two window-scoped AI shortcut settings.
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
     * @brief Updates the small status text on the AI page.
     */
    void setAiStatusMessage(const QString &message);

    /**
     * @brief Updates the automatic memory setting without emitting.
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

signals:
    void shortcutsChanged(const QKeySequence &newShortcut,
                          const QKeySequence &showAllShortcut,
                          const QKeySequence &hideAllShortcut);
    void restoreDefaultsRequested();
    void recallShortcutChanged(const QKeySequence &shortcut);
    void openDataDirRequested();
    void dockAtEdgesChanged(bool enabled);
    void defaultFontFamilyChanged(const QString &family);
    void aiShortcutsChanged(const QKeySequence &translateShortcut,
                            const QKeySequence &explainShortcut);
    void aiSelectionChanged(const QString &provider, const QString &model);
    void memoryEnabledChanged(bool enabled);
    void organizeMemoryRequested();
    void cloudLoginRequested(const QString &serverUrl, const QString &username,
                             const QString &password);
    void cloudRegisterRequested(const QString &serverUrl, const QString &username,
                                const QString &password);
    void cloudLogoutRequested();
    void cloudUploadRequested();
    void cloudRestoreRequested();
    void cloudCancelRequested();
    void visibilityChanged(bool visible);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    friend class PreferencesBridge;

    QJsonObject stateJson() const;
    void pushState();

    QKeySequence m_newShortcut;
    QKeySequence m_showAllShortcut;
    QKeySequence m_hideAllShortcut;
    QKeySequence m_recallShortcut;
    QKeySequence m_aiTranslateShortcut;
    QKeySequence m_aiExplainShortcut;
    int m_activeCount = 0;
    int m_libraryCount = 0;
    bool m_dockAtEdges = false;
    QString m_defaultFontFamily;
    QList<OpenCodeProvider> m_aiProviders;
    QString m_aiProviderId;
    QString m_aiModelId;
    QString m_aiError;
    QString m_aiStatus;
    bool m_memoryEnabled = false;
    int m_memoryExtracted = 0;
    int m_memoryPending = 0;
    QString m_memoryLastError;
    bool m_memoryOrganizing = false;
    QString m_cloudServerUrl;
    QString m_cloudUsername;
    QString m_cloudStatus;
    bool m_cloudLoggedIn = false;
    bool m_cloudBusy = false;
    bool m_cloudCancelEnabled = false;

    QWebEngineView *m_view = nullptr;
    PreferencesBridge *m_bridge = nullptr;
};
