#pragma once

#include "ai/AiTypes.h"
#include "model/Note.h"

#include <QImage>
#include <QKeySequence>
#include <QTextCursor>
#include <QTimer>
#include <QWidget>

#include <functional>

class AiController;
class AiResultPopup;
class EditorToolBar;
class NoteEditor;
class NoteTopBar;
class ReminderPopup;
class QLabel;
class QKeyEvent;
class QEnterEvent;
class QHideEvent;
class QShortcut;

/**
 * @brief Frameless note window containing the top bar, editor and toolbar.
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
     * @brief Replaces the window contents with another note snapshot.
     */
    void setNote(const Note &note);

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
     * @brief Returns the current editor contents and window geometry without saving.
     */
    Note snapshot() const;

    /**
     * @brief Stops pending debounced saves and ignores further save requests.
     */
    void suspendSaving();

    /**
     * @brief Saves the current editor contents immediately.
     */
    void flushSave();

    /**
     * @brief Shows the reminder popup below the top bar.
     */
    void showReminderPopup();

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

    /**
     * @brief Returns the floating AI result card, creating it on demand.
     */
    AiResultPopup *aiPopup() const { return m_aiPopup; }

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
     * @brief Cancels AI requests and dismisses the popup when the window hides.
     */
    void hideEvent(QHideEvent *event) override;

    /**
     * @brief Consumes Escape to dismiss the AI popup before editor handling.
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

    /**
     * @brief Collapses the note when Escape is pressed inside the window.
     */
    void keyPressEvent(QKeyEvent *event) override;

    /**
     * @brief Applies X11 window state and restores focus chrome.
     */
    void showEvent(QShowEvent *event) override;

    /**
     * @brief Starts edge resizing.
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief Updates resize cursor or manual resize geometry.
     */
    void mouseMoveEvent(QMouseEvent *event) override;

    /**
     * @brief Ends a manual resize.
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
     * @brief Toggles chrome and edit mode on activation changes.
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
    /**
     * @brief Applies edit mode and optionally persists when leaving editing.
     */
    void updateEditing(bool editing, bool persist);

    /**
     * @brief Starts a translation or translation explanation for the current selection.
     */
    void triggerAiAction(AiAction action);

    /**
     * @brief Shows/positions the AI result popup for the current selection.
     */
    void showAiPopupAtSelection();

    /**
     * @brief Closes the AI popup and cancels any in-flight request.
     */
    void cancelAiRequest();

    /**
     * @brief Hides the AI popup without cancelling a completed result state.
     */
    void closeAiPopup();

    /**
     * @brief Restores note window activation after a user-closed AI popup.
     */
    void restoreNoteFocus();

    /**
     * @brief Applies the current AI result to the captured selection.
     */
    void applyAiResult();

    void onAiFinished(quint64 requestId, AiAction action, const QString &markdown);
    void onAiFailed(quint64 requestId, AiAction action, AiError error, const QString &message);

    /**
     * @brief Builds the card layout and child controls.
     */
    void buildUi();

    /**
     * @brief Connects top bar, editor, toolbar and reminder signals.
     */
    void connectSignals();

    /**
     * @brief Applies the note color to all child controls.
     */
    void applyColor();

    /**
     * @brief Applies the pin state through X11.
     */
    void applyPinned();

    /**
     * @brief Applies the stored opacity to the card/top bar.
     */
    void applyOpacity();

    /**
     * @brief Applies the stored font size to the editor and toolbar combo.
     */
    void applyFontSize();

    /**
     * @brief Opens the image chooser and inserts the picked file.
     */
    void insertImageFromDialog();

    /**
     * @brief Shows opacity, font size and edit-mode actions.
     */
    void showMoreMenu();

    /**
     * @brief Snaps the visible card to screen edges after dragging.
     */
    void snapToEdges();

    /**
     * @brief Keeps the top bar visible and shows/hides editing chrome.
     */
    void setChromeVisible(bool visible);

    /**
     * @brief Refreshes the reminder label from note data.
     */
    void updateReminderLabel();

    /**
     * @brief Refreshes toolbar checked states from the editor cursor.
     */
    void updateFormatState();

    /**
     * @brief Starts the debounced save timer.
     */
    void scheduleSave();

    /**
     * @brief Emits the current note snapshot for persistence.
     */
    void saveNow();

    /**
     * @brief Moves the window back onto a visible screen.
     */
    void ensureOnScreen();

    /**
     * @brief Returns the resize edges at a local position.
     */
    Qt::Edges edgesAt(const QPoint &position) const;

    Note m_note;
    QString m_defaultFontFamily;
    NoteTopBar *m_topBar = nullptr;
    NoteEditor *m_editor = nullptr;
    EditorToolBar *m_toolBar = nullptr;
    ReminderPopup *m_reminderPopup = nullptr;
    QLabel *m_reminderLabel = nullptr;
    QWidget *m_card = nullptr;

    QTimer m_saveTimer;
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
    std::function<QString(const QString &)> m_fileSaver;
    std::function<QString(const QImage &)> m_imageSaver;

    AiController *m_aiController = nullptr;
    AiResultPopup *m_aiPopup = nullptr;
    QShortcut *m_aiTranslateShortcut = nullptr;
    QShortcut *m_aiExplainShortcut = nullptr;
    QShortcut *m_saveShortcut = nullptr;
    quint64 m_aiRequestId = 0;
    AiAction m_aiAction = AiAction::Translate;
    QTextCursor m_aiSelection;
    QString m_aiSelectedText;
    QString m_aiResultMarkdown;
};
