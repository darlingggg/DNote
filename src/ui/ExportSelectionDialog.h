#pragma once

#include "model/Note.h"

#include <QDialog>
#include <QList>
#include <QStringList>

class QAbstractButton;
class QLabel;
class QPushButton;
class QToolButton;

/**
 * @brief Dark dialog for choosing which notes to export as Markdown files.
 */
class ExportSelectionDialog : public QDialog
{
    Q_OBJECT
public:
    /**
     * @brief Builds the note selection dialog.
     * @param notes Notes displayed in the list.
     */
    explicit ExportSelectionDialog(const QList<Note> &notes, QWidget *parent = nullptr);

    /**
     * @brief Returns the selected note IDs in display order.
     */
    QStringList selectedNoteIds() const;

    /**
     * @brief Returns how many notes are selected.
     */
    int selectedCount() const;

    /**
     * @brief Selects or clears one row.
     */
    void setNoteSelected(int index, bool selected);

    /**
     * @brief Selects or clears every row.
     */
    void selectAllNotes(bool selected);

signals:
    /**
     * @brief Emitted when the user confirms the selection.
     */
    void exportRequested(const QStringList &noteIds);

protected:
    /**
     * @brief Paints the dark rounded dialog card.
     */
    void paintEvent(QPaintEvent *event) override;

private:
    struct Row
    {
        QAbstractButton *check = nullptr;
    };

    void updateActionState();

    QList<Note> m_notes;
    QList<Row> m_rows;
    QPushButton *m_exportButton = nullptr;
    QToolButton *m_selectAllButton = nullptr;
};
