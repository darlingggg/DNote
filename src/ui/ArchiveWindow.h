#pragma once

#include "model/Note.h"

#include <QList>
#include <QWidget>

class QLabel;
class QVBoxLayout;

/**
 * @brief Window listing archived notes with restore/delete actions.
 */
class ArchiveWindow : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Creates an empty archive window.
     */
    explicit ArchiveWindow(QWidget *parent = nullptr);

    /**
     * @brief Replaces the visible rows with the supplied notes.
     */
    void setNotes(const QList<Note> &notes);

signals:
    /**
     * @brief Requests restoring an archived note.
     */
    void restoreRequested(const QString &id);

    /**
     * @brief Requests permanently deleting an archived note.
     */
    void deleteRequested(const QString &id);

protected:
    /**
     * @brief Paints the window shadow and white card.
     */
    void paintEvent(QPaintEvent *event) override;

private:
    /**
     * @brief Hides and schedules deletion of all current rows.
     */
    void clearRows();

    /**
     * @brief Builds one archive row.
     */
    QWidget *createRow(const Note &note);

    QVBoxLayout *m_rowsLayout = nullptr;
    QLabel *m_countLabel = nullptr;
    QLabel *m_emptyLabel = nullptr;
};
