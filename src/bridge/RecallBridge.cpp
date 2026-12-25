#include "RecallBridge.h"

#include "ui/RecallWindow.h"

RecallBridge::RecallBridge(RecallWindow *window, QObject *parent)
    : WebBridge(parent)
    , m_window(window)
{
}

BridgeResult RecallBridge::handle(const QString &method, const QJsonObject &params)
{
    if (method == QLatin1String("getState")) {
        const QJsonObject state = m_window->stateJson();
        m_window->m_pageReady = true;
        if (m_window->m_pageLoaded && m_window->m_focusPending) {
            m_window->m_focusPending = false;
            sendEvent(QStringLiteral("focus"));
        }
        return BridgeResult::success(state);
    }

    if (method == QLatin1String("ask")) {
        if (m_window->m_loading)
            return BridgeResult::success();
        const QString question =
            params.value(QStringLiteral("question")).toString().trimmed();
        if (question.isEmpty())
            return BridgeResult::success();
        m_window->m_question = question.left(1000);
        emit m_window->questionSubmitted(m_window->m_question);
        return BridgeResult::success();
    }

    if (method == QLatin1String("cancel")) {
        m_window->m_loading = false;
        emit m_window->cancelRequested();
        return BridgeResult::success();
    }

    if (method == QLatin1String("openNote")) {
        emit m_window->openNoteRequested(
            params.value(QStringLiteral("noteId")).toString());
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
