#pragma once

#include "model/Note.h"

#include "shell/FramelessWindow.h"

#include <QJsonObject>
#include <QList>

class LibraryBridge;
class QCloseEvent;
class QHideEvent;
class QShowEvent;
class QWebEngineView;

/**
 * @brief Native window host for the WebEngine library page.
 */
class LibraryWindow : public FramelessWindow
{
    Q_OBJECT
public:
    /**
     * @brief Creates an empty library window.
     */
    explicit LibraryWindow(QWidget *parent = nullptr);

    /**
     * @brief Replaces the visible note list.
     */
    void setNotes(const QList<Note> &notes);

    /**
     * @brief Replaces a note by id or appends it, then refreshes the page.
     */
    void updateNote(const Note &note);

signals:
    /**
     * @brief Requests viewing a library note without taking it out of the library.
     */
    void viewRequested(const QString &id);

    /**
     * @brief Requests permanently deleting a library note.
     */
    void deleteRequested(const QString &id);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    friend class LibraryBridge;

    static QJsonObject summaryJson(const Note &note);
    QJsonObject notesPayload() const;
    void pushNoteUpdated(const Note &note);

    QList<Note> m_notes;
    QWebEngineView *m_view = nullptr;
    LibraryBridge *m_bridge = nullptr;
};
