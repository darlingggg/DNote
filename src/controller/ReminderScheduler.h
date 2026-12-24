#pragma once

#include "model/Note.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QTimer>

/**
 * @brief Periodic reminder dispatcher for active notes.
 */
class ReminderScheduler : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Starts the 15-second reminder polling timer.
     */
    explicit ReminderScheduler(QObject *parent = nullptr);

    /**
     * @brief Replaces the set of notes whose reminders are monitored.
     */
    void setNotes(const QList<Note> &notes);

    /**
     * @brief Checks due reminders immediately.
     */
    void checkNow();

signals:
    /**
     * @brief Emitted once when a note reminder becomes due.
     * @param noteId UUID of the due note.
     */
    void reminderDue(const QString &noteId);

private:
    /**
     * @brief Emits due reminders and removes them from the pending map.
     */
    void check();

    QTimer m_timer;
    QHash<QString, QDateTime> m_pending;
};
