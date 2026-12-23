#pragma once

#include "model/Note.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QEvent;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;

/**
 * @brief Dialog choosing the library location for a new note.
 *
 * The input accepts a hierarchy path such as "/英语/语法" and completes it
 * against existing note locations with Tab. An empty path means the
 * unclassified root (未分类). Missing paths require explicit confirmation
 * before the note and its location are created.
 */
class NewNoteLocationDialog : public QDialog
{
    Q_OBJECT
public:
    /**
     * @brief Builds the dialog from the locations of current notes.
     */
    explicit NewNoteLocationDialog(const QList<Note> &notes, QWidget *parent = nullptr);

    /**
     * @brief Returns the normalized selected path; empty means unclassified.
     */
    QString selectedLocation() const { return m_selectedLocation; }

    /**
     * @brief Collects all non-empty note locations and their ancestor folders.
     */
    static QStringList existingLocations(const QList<Note> &notes);

protected:
    /**
     * @brief Handles Tab completion inside the location input.
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /**
     * @brief Rebuilds the suggestion list for the current input prefix.
     */
    void filterLocations();

    /**
     * @brief Completes the input to a unique/longest-common existing prefix.
     */
    void completeInput();

    /**
     * @brief Fills the input from a clicked suggestion list item.
     */
    void chooseListItem(QListWidgetItem *item);

    /**
     * @brief Validates the input, confirms missing paths and accepts the dialog.
     */
    void confirmSelection();

    static QString normalizedPrefix(const QString &raw);
    static QString longestCommonPrefix(const QStringList &values);

    QStringList m_locations;
    QString m_selectedLocation;
    QLineEdit *m_input = nullptr;
    QListWidget *m_list = nullptr;
    QPushButton *m_confirm = nullptr;
    QPushButton *m_cancel = nullptr;
};
