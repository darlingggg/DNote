#pragma once

#include "model/Note.h"

#include <QImage>
#include <QKeySequence>
#include <QPoint>
#include <QRect>
#include <QTimer>
#include <QWidget>

#include <functional>

class AiController;
class NoteBridge;
class QCloseEvent;
class QEnterEvent;
class QEvent;
class QHideEvent;
class QKeyEvent;
class QMouseEvent;
class QMoveEvent;
class QResizeEvent;
class QShowEvent;
class QWebEngineView;

/**
 * @brief Frameless note window hosting the WebEngine note page.
 */
class NoteWindow : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds a note window from stored note data.
     */
    explicit NoteWindow(const Note &note, QWidget *parent = nullptr);

    /**
     * @brief Returns the current note snapshot.
     */
    const Note &note() const { return m_note; }

    /**
     * @brief Applies the application-wide default body font.
     */
    void setDefaultFontFamily(const QString &family);

    /**
     * @brief Updates the toolbar save status.
     */
    void setSaveState(const QString &state);

    /**
     * @brief Sets the callback that copies image files into managed storage.
     */
    void setAttachmentFileSaver(std::function<QString(const QString &)> saver);

    /**
     * @brief Sets the callback that saves pasted images into managed storage.
     */
    void setImageSaver(std::function<QString(const QImage &)> saver);

    /**
     * @brief Connects AI requests to a controller shared by note windows.
     */
    void setAiController(AiController *controller);

    /**
     * @brief Updates the two window-scoped AI action shortcuts.
     */
    void setAiShortcuts(const QKeySequence &translateShortcut,
                        const QKeySequence &explainShortcut);

    /**
     * @brief Allows the next close to destroy the window during app shutdown.
     */
    void setAllowClose(bool allow);

    /**
     * @brief Returns the current note snapshot and window geometry without saving.
     */
    Note snapshot() const;

    /**
     * @brief Stops pending geometry saves and ignores further save requests.
     */
    void suspendSaving();

    /**
     * @brief Saves the current note snapshot immediately.
     */
    void flushSave();

    /**
     * @brief Updates the displayed reminder without reloading the document.
     * @param dateTime Reminder time; invalid when cleared.
     * @param fired Whether the reminder already fired.
     */
    void setReminder(const QDateTime &dateTime, bool fired = false);

    /**
     * @brief Switches between read-only view and editable mode.
     */
    void setEditing(bool editing);

    /**
     * @brief Returns true while the note is editable.
     */
    bool isEditing() const { return m_editing; }

signals:
    /**
     * @brief Requests saving a note snapshot.
     */
    void saveRequested(const Note &note);

    /**
     * @brief Emitted on Ctrl+S after the note is saved, requesting silent memory extraction.
     */
    void manualSaveRequested(const QString &noteId);

    /**
     * @brief Requests creating another note.
     */
    void newNoteRequested();

    /**
     * @brief Requests hiding this note.
     */
    void hideRequested(const QString &id);

    /**
     * @brief Requests storing this note in the library.
     */
    void storeRequested(const QString &id);

    /**
     * @brief Requests collapsing this note into the edge rail.
     */
    void collapseRequested(const QString &id);

    /**
     * @brief Reports a changed reminder time.
     */
    void reminderChanged(const QString &id, const QDateTime &dateTime);

    /**
     * @brief Reports that this note became active.
     */
    void windowActivated(const QString &id);

    /**
     * @brief Reports the end of a top-bar drag.
     * @param id Note identifier.
     * @param globalPosition Cursor position in global coordinates.
     */
    void dragFinished(const QString &id, const QPoint &globalPosition);

    /**
     * @brief Reports that the note was copied to the clipboard as Markdown.
     */
    void markdownCopied();

protected:
    /**
     * @brief Paints the shadow, card background and active border.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Hides instead of closing unless app shutdown is in progress.
     */
    void closeEvent(QCloseEvent *event) override;

    /**
     * @brief Freezes the web page while the window is hidden.
     */
    void hideEvent(QHideEvent *event) override;

    /**
     * @brief Collapses the note when Escape reaches the shell.
     */
    void keyPressEvent(QKeyEvent *event) override;

    /**
     * @brief Restores the web page and applies X11 window state.
     */
    void showEvent(QShowEvent *event) override;

    /**
     * @brief Starts edge resizing in the shell margin.
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief Moves/resizes the window or updates the edge resize cursor.
     */
    void mouseMoveEvent(QMouseEvent *event) override;

    /**
     * @brief Finishes a manual drag or resize and persists geometry.
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

    /**
     * @brief Persists moved geometry.
     */
    void moveEvent(QMoveEvent *event) override;

    /**
     * @brief Persists resized geometry.
     */
    void resizeEvent(QResizeEvent *event) override;

    /**
     * @brief Tracks activation changes and publishes chrome state.
     */
    void changeEvent(QEvent *event) override;

    /**
     * @brief Shows chrome when the cursor enters.
     */
    void enterEvent(QEnterEvent *event) override;

    /**
     * @brief Hides chrome when the inactive window loses hover.
     */
    void leaveEvent(QEvent *event) override;

private:
    friend class NoteBridge;

    /**
     * @brief Applies edit mode and optionally persists when leaving editing.
     */
    void updateEditing(bool editing, bool persist);

    /**
     * @brief Applies the pin state through the platform window integration.
     */
    void applyPinned();

    /**
     * @brief Starts a manual window drag from the top bar request.
     */
    void beginMove();

    /**
     * @brief Starts a native or manual edge resize from a bridge request.
     */
    void beginResize(Qt::Edges edges);

    /**
     * @brief Starts a manual resize tracked by shell mouse events.
     */
    void startManualResize(Qt::Edges edges, const QPoint &globalPosition);

    /**
     * @brief Hides the note, saves it and reports the hide request.
     */
    void hideNote();

    /**
     * @brief Emits the current note snapshot for persistence.
     */
    void saveNow();

    /**
     * @brief Publishes hover/activation chrome state to the page.
     */
    void publishChrome();

    /**
     * @brief Moves the window back onto a visible screen.
     */
    void ensureOnScreen();

    /**
     * @brief Returns the resize edges at a local position.
     */
    Qt::Edges edgesAt(const QPoint &position) const;

    /**
     * @brief Snaps the visible card to screen edges after dragging.
     */
    void snapToEdges();

    Note m_note;
    QString m_defaultFontFamily;
    NoteBridge *m_bridge = nullptr;
    QWebEngineView *m_view = nullptr;

    QTimer m_geometryTimer;

    bool m_dragging = false;
    bool m_dragMoved = false;
    QPoint m_dragOffset;
    bool m_resizing = false;
    Qt::Edges m_resizeEdges;
    QPoint m_resizeStart;
    QRect m_resizeGeometry;

    bool m_allowClose = false;
    bool m_saveSuspended = false;
    bool m_active = false;
    bool m_chromeVisible = true;
    bool m_editing = false;
    bool m_pageLoaded = false;
    std::function<QString(const QString &)> m_fileSaver;
    std::function<QString(const QImage &)> m_imageSaver;
};
