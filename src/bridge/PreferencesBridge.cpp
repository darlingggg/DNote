#include "PreferencesBridge.h"

#include "ui/PreferencesWindow.h"

#include <QFont>
#include <QFontDialog>
#include <QKeySequence>

namespace {

QKeySequence portableSequence(const QString &text)
{
    return QKeySequence::fromString(text, QKeySequence::PortableText);
}

} // namespace

PreferencesBridge::PreferencesBridge(PreferencesWindow *window, QObject *parent)
    : WebBridge(parent)
    , m_window(window)
{
}

BridgeResult PreferencesBridge::handle(const QString &method, const QJsonObject &params)
{
    if (method == QLatin1String("getState"))
        return BridgeResult::success(m_window->stateJson());

    if (method == QLatin1String("setShortcuts")) {
        const QKeySequence newShortcut =
            portableSequence(params.value(QStringLiteral("new")).toString());
        const QKeySequence showAll =
            portableSequence(params.value(QStringLiteral("showAll")).toString());
        const QKeySequence hideAll =
            portableSequence(params.value(QStringLiteral("hideAll")).toString());
        m_window->setShortcuts(newShortcut, showAll, hideAll);
        emit m_window->shortcutsChanged(newShortcut, showAll, hideAll);
        return BridgeResult::success();
    }

    if (method == QLatin1String("restoreDefaults")) {
        const QKeySequence newShortcut =
            portableSequence(QStringLiteral("Alt+1"));
        const QKeySequence showAll =
            portableSequence(QStringLiteral("Alt+2"));
        const QKeySequence hideAll =
            portableSequence(QStringLiteral("Alt+3"));
        const QKeySequence recall =
            portableSequence(QStringLiteral("Ctrl+I"));
        m_window->setShortcuts(newShortcut, showAll, hideAll);
        m_window->setRecallShortcut(recall);
        emit m_window->restoreDefaultsRequested();
        return BridgeResult::success();
    }

    if (method == QLatin1String("setRecallShortcut")) {
        const QKeySequence shortcut =
            portableSequence(params.value(QStringLiteral("shortcut")).toString());
        m_window->setRecallShortcut(shortcut);
        emit m_window->recallShortcutChanged(shortcut);
        return BridgeResult::success();
    }

    if (method == QLatin1String("setAiShortcuts")) {
        const QKeySequence translate =
            portableSequence(params.value(QStringLiteral("translate")).toString());
        const QKeySequence explain =
            portableSequence(params.value(QStringLiteral("explain")).toString());
        m_window->setAiShortcuts(translate, explain);
        emit m_window->aiShortcutsChanged(translate, explain);
        return BridgeResult::success();
    }

    if (method == QLatin1String("setAiSelection")) {
        const QString provider = params.value(QStringLiteral("provider")).toString();
        const QString model = params.value(QStringLiteral("model")).toString();
        if (!provider.isEmpty() && !model.isEmpty()) {
            m_window->m_aiProviderId = provider;
            m_window->m_aiModelId = model;
            m_window->pushState();
            emit m_window->aiSelectionChanged(provider, model);
        }
        return BridgeResult::success();
    }

    if (method == QLatin1String("setDockAtEdges")) {
        const bool enabled = params.value(QStringLiteral("enabled")).toBool();
        m_window->setDockAtEdges(enabled);
        emit m_window->dockAtEdgesChanged(enabled);
        return BridgeResult::success();
    }

    if (method == QLatin1String("setDefaultFontFamily")) {
        const QString family = params.value(QStringLiteral("family")).toString();
        m_window->setDefaultFontFamily(family);
        emit m_window->defaultFontFamilyChanged(family);
        return BridgeResult::success();
    }

    if (method == QLatin1String("pickFont")) {
        bool accepted = false;
        const QFont initial(params.value(QStringLiteral("family")).toString());
        const QFont picked = QFontDialog::getFont(&accepted, initial, m_window,
                                                  QStringLiteral("默认正文字体"));
        QJsonObject result;
        result.insert(QStringLiteral("family"),
                      accepted ? picked.family() : QString());
        return BridgeResult::success(result);
    }

    if (method == QLatin1String("openDataDir")) {
        emit m_window->openDataDirRequested();
        return BridgeResult::success();
    }

    if (method == QLatin1String("setMemoryEnabled")) {
        const bool enabled = params.value(QStringLiteral("enabled")).toBool();
        m_window->setMemoryEnabled(enabled);
        emit m_window->memoryEnabledChanged(enabled);
        return BridgeResult::success();
    }

    if (method == QLatin1String("organizeMemory")) {
        emit m_window->organizeMemoryRequested();
        return BridgeResult::success();
    }

    if (method == QLatin1String("cloudLogin")
        || method == QLatin1String("cloudRegister")) {
        const QString serverUrl =
            params.value(QStringLiteral("serverUrl")).toString().trimmed();
        const QString username =
            params.value(QStringLiteral("username")).toString().trimmed();
        const QString password = params.value(QStringLiteral("password")).toString();
        if (method == QLatin1String("cloudLogin"))
            emit m_window->cloudLoginRequested(serverUrl, username, password);
        else
            emit m_window->cloudRegisterRequested(serverUrl, username, password);
        return BridgeResult::success();
    }

    if (method == QLatin1String("cloudLogout")) {
        emit m_window->cloudLogoutRequested();
        return BridgeResult::success();
    }
    if (method == QLatin1String("cloudUpload")) {
        emit m_window->cloudUploadRequested();
        return BridgeResult::success();
    }
    if (method == QLatin1String("cloudRestore")) {
        emit m_window->cloudRestoreRequested();
        return BridgeResult::success();
    }
    if (method == QLatin1String("cloudCancel")) {
        emit m_window->cloudCancelRequested();
        return BridgeResult::success();
    }

    if (method == QLatin1String("beginMove")) {
        m_window->beginMove();
        return BridgeResult::success();
    }

    if (method == QLatin1String("close")) {
        m_window->close();
        return BridgeResult::success();
    }

    return BridgeResult::failure(QStringLiteral("未知请求：%1").arg(method));
}
