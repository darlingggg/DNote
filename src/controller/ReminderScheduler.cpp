#include "ReminderScheduler.h"

ReminderScheduler::ReminderScheduler(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(15000);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ReminderScheduler::check);
    m_timer.start();
}

void ReminderScheduler::setNotes(const QList<Note> &notes)
{
    m_pending.clear();
    for (const Note &note : notes) {
        if (!note.inLibrary && note.reminderAt.isValid() && !note.reminderFired)
            m_pending.insert(note.id, note.reminderAt);
    }
    checkNow();
}

void ReminderScheduler::checkNow()
{
    check();
}

void ReminderScheduler::check()
{
    const QDateTime now = QDateTime::currentDateTime();
    QStringList due;
    for (auto it = m_pending.cbegin(); it != m_pending.cend(); ++it) {
        if (it.value() <= now)
            due.append(it.key());
    }
    for (const QString &id : due) {
        // A handler rebuilds the pending set through setNotes() and may have
        // dispatched this reminder already; never fire the same id twice.
        if (!m_pending.contains(id))
            continue;
        m_pending.remove(id);
        emit reminderDue(id);
    }
}
