#pragma once

#include "WebBridge.h"
#include "model/Note.h"

#include <QKeySequence>
#include <QSet>

class AiController;
class NoteWindow;
enum class AiAction;
enum class AiError;

/**
 * @brief Web bridge for one note window (index.html).
 *
 * Handles the narrow note-window contract and forwards host state changes as
 * bridge events.
 */
class NoteBridge : public WebBridge
{
    Q_OBJECT
public:
    /**
     * @brief Binds the bridge to its note window host.
     */
    explicit NoteBridge(NoteWindow *host, QObject *parent = nullptr);

    /**
     * @brief Connects AI action signals from the shared controller.
     */
    void setAiController(AiController *controller);

    /**
     * @brief Stores the window-scoped AI action shortcuts and notifies the page.
     */
    void setAiShortcuts(const QKeySequence &translateShortcut,
                        const QKeySequence &explainShortcut);

    /**
     * @brief Cancels every in-flight AI request started by this window.
     */
    void cancelPendingAiRequests();

    void notifySaveState(const QString &state);
    void notifyReminder(const QDateTime &reminderAt, bool fired);
    void notifyEditing(bool editing);
    void notifyDefaultFont(const QString &family);
    void notifyChrome(bool visible, bool active);
    void notifyShown();

protected:
    BridgeResult handle(const QString &method, const QJsonObject &params) override;

private:
    QJsonObject stateJson() const;
    BridgeResult savedAttachment(const QString &savedPath);
    void onAiFinished(quint64 requestId, AiAction action, const QString &markdown);
    void onAiFailed(quint64 requestId, AiAction action, AiError error, const QString &message);

    NoteWindow *m_host = nullptr;
    AiController *m_aiController = nullptr;
    QKeySequence m_aiTranslateShortcut{QStringLiteral("Alt+4")};
    QKeySequence m_aiExplainShortcut{QStringLiteral("Alt+5")};
    QSet<quint64> m_aiRequests;
};
