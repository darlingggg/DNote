#include "LibraryWindow.h"

#include "bridge/LibraryBridge.h"
#include "shell/WebEngineRuntime.h"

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

LibraryWindow::LibraryWindow(QWidget *parent)
    : FramelessWindow(QColor(250, 250, 249), QColor(0, 0, 0, 28), parent)
{
    setWindowTitle(QStringLiteral("便签库"));
    resize(760, 620);
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());

    m_bridge = new LibraryBridge(this, this);
    m_view = WebEngineRuntime::instance()->createView(this, QStringLiteral("library.html"), m_bridge);
    installView(m_view);
}

void LibraryWindow::setNotes(const QList<Note> &notes)
{
    m_notes = notes;
    m_bridge->pushEvent(QStringLiteral("notes"), notesPayload());
}

void LibraryWindow::updateNote(const Note &note)
{
    bool replaced = false;
    for (Note &stored : m_notes) {
        if (stored.id != note.id)
            continue;
        stored = note;
        replaced = true;
        break;
    }
    if (!replaced)
        m_notes.append(note);
    pushNoteUpdated(note);
}

QJsonObject LibraryWindow::summaryJson(const Note &note)
{
    QJsonObject object = note.toJson();
    object.insert(QStringLiteral("contentHtml"), QString());
    object.insert(QStringLiteral("contentJson"), QString());
    object.insert(QStringLiteral("plainText"), note.plainText.left(512));
    object.insert(QStringLiteral("attachments"), QJsonArray());
    object.insert(QStringLiteral("collapsedTodos"), QJsonArray());
    return object;
}

QJsonObject LibraryWindow::notesPayload() const
{
    QJsonArray notes;
    for (const Note &note : m_notes)
        notes.append(summaryJson(note));
    QJsonObject payload;
    payload.insert(QStringLiteral("notes"), notes);
    return payload;
}

void LibraryWindow::pushNoteUpdated(const Note &note)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("note"), summaryJson(note));
    m_bridge->pushEvent(QStringLiteral("noteUpdated"), payload);
}

void LibraryWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Active);
}

void LibraryWindow::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    // The page still reports itself visible during this event; freeze once the
    // widget hide has propagated.
    QTimer::singleShot(0, this, [this] {
        if (!isVisible())
            m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Frozen);
    });
}

void LibraryWindow::closeEvent(QCloseEvent *event)
{
    event->ignore();
    hide();
}
