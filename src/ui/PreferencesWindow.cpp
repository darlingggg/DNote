#include "PreferencesWindow.h"

#include "bridge/PreferencesBridge.h"
#include "shell/WebEngineRuntime.h"
#include "util/Paths.h"

#include <QCloseEvent>
#include <QColor>
#include <QGuiApplication>
#include <QHideEvent>
#include <QJsonArray>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineView>

PreferencesWindow::PreferencesWindow(QWidget *parent)
    : FramelessWindow(QColor(250, 250, 249), QColor(0, 0, 0, 28), parent)
{
    setWindowTitle(QStringLiteral("偏好设置"));
    resize(860, 680);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    m_bridge = new PreferencesBridge(this, this);
    m_view = WebEngineRuntime::instance()->createView(
        this, QStringLiteral("preferences.html"), m_bridge);
    installView(m_view);
}

void PreferencesWindow::setShortcuts(const QKeySequence &newShortcut,
                                     const QKeySequence &showAllShortcut,
                                     const QKeySequence &hideAllShortcut)
{
    m_newShortcut = newShortcut;
    m_showAllShortcut = showAllShortcut;
    m_hideAllShortcut = hideAllShortcut;
    pushState();
}

void PreferencesWindow::setRecallShortcut(const QKeySequence &shortcut)
{
    m_recallShortcut = shortcut;
    pushState();
}

void PreferencesWindow::setDataCounts(int active, int library)
{
    m_activeCount = active;
    m_libraryCount = library;
    pushState();
}

void PreferencesWindow::setDockAtEdges(bool enabled)
{
    m_dockAtEdges = enabled;
    pushState();
}

void PreferencesWindow::setDefaultFontFamily(const QString &family)
{
    m_defaultFontFamily = family;
    pushState();
}

void PreferencesWindow::setAiShortcuts(const QKeySequence &translateShortcut,
                                       const QKeySequence &explainShortcut)
{
    m_aiTranslateShortcut = translateShortcut;
    m_aiExplainShortcut = explainShortcut;
    pushState();
}

void PreferencesWindow::setAiProviders(const QList<OpenCodeProvider> &providers,
                                       const QString &providerId, const QString &modelId,
                                       const QString &errorMessage)
{
    m_aiProviders = providers;
    // The UI only needs non-sensitive identifiers; never retain API keys there.
    for (OpenCodeProvider &provider : m_aiProviders)
        provider.apiKey.clear();

    QString effectiveProvider;
    if (!m_aiProviders.isEmpty()) {
        effectiveProvider = m_aiProviders.first().id;
        for (const OpenCodeProvider &provider : m_aiProviders) {
            if (provider.id == providerId) {
                effectiveProvider = providerId;
                break;
            }
        }
    }

    QString effectiveModel;
    for (const OpenCodeProvider &provider : m_aiProviders) {
        if (provider.id != effectiveProvider)
            continue;
        effectiveModel = provider.models.contains(modelId)
            ? modelId
            : provider.models.value(0);
        break;
    }

    m_aiProviderId = effectiveProvider;
    m_aiModelId = effectiveModel;
    m_aiError = errorMessage;
    pushState();
}

void PreferencesWindow::setAiStatusMessage(const QString &message)
{
    m_aiStatus = message;
    pushState();
}

void PreferencesWindow::setMemoryEnabled(bool enabled)
{
    m_memoryEnabled = enabled;
    pushState();
}

void PreferencesWindow::setMemoryStatus(int extractedNotes, int pendingNotes,
                                        const QString &lastError, bool organizing)
{
    m_memoryExtracted = extractedNotes;
    m_memoryPending = pendingNotes;
    m_memoryLastError = lastError;
    m_memoryOrganizing = organizing;
    pushState();
}

void PreferencesWindow::setCloudSessionState(const QString &serverUrl, const QString &username,
                                             bool loggedIn, const QString &statusMessage)
{
    if (!serverUrl.isEmpty())
        m_cloudServerUrl = serverUrl;
    if (!username.isEmpty())
        m_cloudUsername = username;
    m_cloudLoggedIn = loggedIn;
    if (!statusMessage.isEmpty())
        m_cloudStatus = statusMessage;
    pushState();
}

void PreferencesWindow::setCloudStatusMessage(const QString &message)
{
    m_cloudStatus = message;
    pushState();
}

void PreferencesWindow::setCloudBusy(bool busy)
{
    m_cloudBusy = busy;
    if (busy)
        m_cloudCancelEnabled = true;
    pushState();
}

void PreferencesWindow::setCloudCancelEnabled(bool enabled)
{
    m_cloudCancelEnabled = enabled;
    pushState();
}

void PreferencesWindow::clearCloudPassword()
{
    m_bridge->pushEvent(QStringLiteral("clearPassword"));
}

QJsonObject PreferencesWindow::stateJson() const
{
    QJsonObject shortcuts;
    shortcuts.insert(QStringLiteral("new"),
                     m_newShortcut.toString(QKeySequence::PortableText));
    shortcuts.insert(QStringLiteral("showAll"),
                     m_showAllShortcut.toString(QKeySequence::PortableText));
    shortcuts.insert(QStringLiteral("hideAll"),
                     m_hideAllShortcut.toString(QKeySequence::PortableText));
    shortcuts.insert(QStringLiteral("recall"),
                     m_recallShortcut.toString(QKeySequence::PortableText));
    shortcuts.insert(QStringLiteral("aiTranslate"),
                     m_aiTranslateShortcut.toString(QKeySequence::PortableText));
    shortcuts.insert(QStringLiteral("aiExplain"),
                     m_aiExplainShortcut.toString(QKeySequence::PortableText));

    QJsonObject counts;
    counts.insert(QStringLiteral("active"), m_activeCount);
    counts.insert(QStringLiteral("library"), m_libraryCount);

    QJsonArray providers;
    for (const OpenCodeProvider &provider : m_aiProviders) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), provider.id);
        object.insert(QStringLiteral("displayName"), provider.displayName);
        object.insert(QStringLiteral("models"), QJsonArray::fromStringList(provider.models));
        providers.append(object);
    }
    QJsonObject ai;
    ai.insert(QStringLiteral("providers"), providers);
    ai.insert(QStringLiteral("providerId"), m_aiProviderId);
    ai.insert(QStringLiteral("modelId"), m_aiModelId);
    ai.insert(QStringLiteral("error"), m_aiError);
    ai.insert(QStringLiteral("status"), m_aiStatus);

    QJsonObject memory;
    memory.insert(QStringLiteral("enabled"), m_memoryEnabled);
    memory.insert(QStringLiteral("extracted"), m_memoryExtracted);
    memory.insert(QStringLiteral("pending"), m_memoryPending);
    memory.insert(QStringLiteral("lastError"), m_memoryLastError);
    memory.insert(QStringLiteral("organizing"), m_memoryOrganizing);

    QJsonObject cloud;
    cloud.insert(QStringLiteral("serverUrl"), m_cloudServerUrl);
    cloud.insert(QStringLiteral("username"), m_cloudUsername);
    cloud.insert(QStringLiteral("loggedIn"), m_cloudLoggedIn);
    cloud.insert(QStringLiteral("status"), m_cloudStatus);
    cloud.insert(QStringLiteral("busy"), m_cloudBusy);
    cloud.insert(QStringLiteral("cancelEnabled"), m_cloudCancelEnabled);

    QJsonObject state;
    state.insert(QStringLiteral("shortcuts"), shortcuts);
    state.insert(QStringLiteral("counts"), counts);
    state.insert(QStringLiteral("dockAtEdges"), m_dockAtEdges);
    state.insert(QStringLiteral("defaultFontFamily"), m_defaultFontFamily);
    state.insert(QStringLiteral("ai"), ai);
    state.insert(QStringLiteral("memory"), memory);
    state.insert(QStringLiteral("cloud"), cloud);
    state.insert(QStringLiteral("dataPath"), Paths::dataRoot());
    return state;
}

void PreferencesWindow::pushState()
{
    if (m_bridge)
        m_bridge->pushEvent(QStringLiteral("state"), stateJson());
}

void PreferencesWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Active);
    emit visibilityChanged(true);
}

void PreferencesWindow::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    QTimer::singleShot(0, this, [this] {
        if (!isVisible())
            m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Frozen);
    });
    emit visibilityChanged(false);
}

void PreferencesWindow::closeEvent(QCloseEvent *event)
{
    event->ignore();
    hide();
}
