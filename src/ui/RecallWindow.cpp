#include "RecallWindow.h"

#include "bridge/RecallBridge.h"
#include "shell/WebEngineRuntime.h"

#include <QCloseEvent>
#include <QColor>
#include <QCursor>
#include <QGuiApplication>
#include <QHideEvent>
#include <QJsonArray>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineView>

RecallWindow::RecallWindow(QWidget *parent)
    : FramelessWindow(QColor(QStringLiteral("#FDFDFC")), QColor(0, 0, 0, 60), parent)
{
    setWindowTitle(QStringLiteral("回忆便签"));
    resize(760, 640);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    m_bridge = new RecallBridge(this, this);
    m_view = WebEngineRuntime::instance()->createView(
        this, QStringLiteral("recall.html"), m_bridge);
    connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
        m_pageLoaded = ok;
        if (ok && m_pageReady && m_focusPending) {
            m_focusPending = false;
            m_bridge->pushEvent(QStringLiteral("focus"));
        }
    });
    installView(m_view);
}

void RecallWindow::showWithFocus()
{
    if (!isVisible()) {
        if (QScreen *screen = QGuiApplication::screenAt(QCursor::pos()))
            move(screen->availableGeometry().center() - rect().center());
    }
    show();
    raise();
    activateWindow();
    m_bridge->pushEvent(QStringLiteral("focus"));
    if (!m_pageLoaded)
        m_focusPending = true;
}

void RecallWindow::showLoading()
{
    m_loading = true;
    m_answer.clear();
    m_sources.clear();
    m_error.clear();
    m_bridge->pushEvent(QStringLiteral("loading"));
}

void RecallWindow::showAnswer(const QString &markdown, const QList<RecallSource> &sources)
{
    m_loading = false;
    m_answer = markdown;
    m_sources = sources;
    m_error.clear();
    QJsonObject payload;
    payload.insert(QStringLiteral("markdown"), markdown);
    payload.insert(QStringLiteral("sources"), sourcesJson());
    m_bridge->pushEvent(QStringLiteral("answer"), payload);
}

void RecallWindow::showError(const QString &message)
{
    m_loading = false;
    m_answer.clear();
    m_sources.clear();
    m_error = message;
    QJsonObject payload;
    payload.insert(QStringLiteral("message"), message);
    m_bridge->pushEvent(QStringLiteral("error"), payload);
}

QJsonObject RecallWindow::stateJson() const
{
    QJsonObject state;
    state.insert(QStringLiteral("loading"), m_loading);
    state.insert(QStringLiteral("question"), m_question);
    state.insert(QStringLiteral("answer"), m_answer);
    state.insert(QStringLiteral("sources"), sourcesJson());
    state.insert(QStringLiteral("error"), m_error);
    return state;
}

QJsonArray RecallWindow::sourcesJson() const
{
    QJsonArray sources;
    for (const RecallSource &source : m_sources) {
        QJsonObject object;
        object.insert(QStringLiteral("index"), source.index);
        object.insert(QStringLiteral("noteId"), source.noteId);
        object.insert(QStringLiteral("title"), source.title);
        object.insert(QStringLiteral("date"), source.date);
        object.insert(QStringLiteral("location"), source.location);
        object.insert(QStringLiteral("snippet"), source.snippet);
        sources.append(object);
    }
    return sources;
}

void RecallWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Active);
}

void RecallWindow::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    QTimer::singleShot(0, this, [this] {
        if (!isVisible())
            m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Frozen);
    });
}

void RecallWindow::closeEvent(QCloseEvent *event)
{
    if (m_loading) {
        m_loading = false;
        emit cancelRequested();
    }
    event->ignore();
    hide();
}
