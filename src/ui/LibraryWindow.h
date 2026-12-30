#pragma once

#include "model/Note.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QWidget>

class QLabel;
class QTreeWidget;
class QVBoxLayout;

/**
 * @brief Window listing library notes organized by their folder location.
 *
 * The left pane is a folder tree built from Note::location and the right pane
 * shows the notes under the selected folder (including its descendants).
 */
class LibraryWindow : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Creates an empty library window.
     * @param parent Parent widget.
     * @param embedded When true builds a page suitable for embedding in the
     *        feature center instead of a standalone window.
     */
    explicit LibraryWindow(QWidget *parent = nullptr, bool embedded = false);

    /**
     * @brief Replaces the visible folder tree and note rows.
     */
    void setNotes(const QList<Note> &notes);

    /**
     * @brief Refreshes a note's stored copy and any visible row after a save.
     *
     * Location changes rebuild the folder tree; otherwise only the visible row
     * labels and color dot are updated so debounced saves stay cheap.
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
    /**
     * @brief Paints the window shadow and white card.
     */
    void paintEvent(QPaintEvent *event) override;

private:
    /**
     * @brief Builds the folder tree from the current notes and restores the
     *        previous selection when the folder still exists.
     */
    void rebuildFolderTree();

    /**
     * @brief Filters the note rows by the selected folder tree item.
     */
    void applyFolderFilter();

    /**
     * @brief Hides and schedules deletion of all current note rows.
     */
    void clearRows();

    /**
     * @brief Rebuilds the right-hand rows for the supplied notes.
     */
    void setVisibleNotes(const QList<Note> &notes);

    /**
     * @brief Builds one library note row.
     */
    QWidget *createRow(const Note &note);

    bool m_embedded = false;
    QList<Note> m_notes;
    QHash<QString, QWidget *> m_rowById;
    QTreeWidget *m_folderTree = nullptr;
    QVBoxLayout *m_rowsLayout = nullptr;
    QLabel *m_countLabel = nullptr;
    QLabel *m_emptyLabel = nullptr;
};
