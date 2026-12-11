#include <QtTest>

#include "ReminderScheduler.h"

#include <QUuid>

class TestReminderScheduler : public QObject
{
    Q_OBJECT
private slots:
    // NoteManager::onReminderDue clears its own reminder and then rebuilds the
    // pending set, which re-enters check(). The same id must not fire twice.
    void firesEachReminderOnceWhenHandlerRebuildsPendingSet()
    {
        ReminderScheduler scheduler;
        const QDateTime past = QDateTime::currentDateTime().addSecs(-60);

        Note first;
        first.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        first.reminderAt = past;
        Note second = first;
        second.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QList<Note> notes = {first, second};

        QStringList fired;
        connect(&scheduler, &ReminderScheduler::reminderDue, &scheduler,
                [&fired, &scheduler, &notes](const QString &id) {
                    fired.append(id);
                    // NoteManager::onReminderDue clears the reminder of the
                    // note it just handled, then rebuilds the pending set.
                    for (Note &note : notes) {
                        if (note.id == id)
                            note.reminderAt = QDateTime();
                    }
                    scheduler.setNotes(notes);
                });

        scheduler.setNotes(notes);
        QCOMPARE(fired.size(), 2);
        QVERIFY(fired.contains(first.id));
        QVERIFY(fired.contains(second.id));
    }

    void ignoresArchivedNotes()
    {
        ReminderScheduler scheduler;
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.reminderAt = QDateTime::currentDateTime().addSecs(-60);
        note.archived = true;

        QStringList fired;
        connect(&scheduler, &ReminderScheduler::reminderDue, &scheduler,
                [&fired](const QString &id) { fired.append(id); });

        scheduler.setNotes({note});
        QVERIFY(fired.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestReminderScheduler)
#include "tst_reminder.moc"
