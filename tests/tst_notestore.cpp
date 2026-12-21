#include <QtTest>

#include "NoteStore.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>

namespace {

void writeLegacyNote(const QString &notesDirPath, const QString &fileName, const Note &note)
{
    QDir().mkpath(notesDirPath);
    QFile file(notesDirPath + QLatin1Char('/') + fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(note.toJson()).toJson(QJsonDocument::Indented));
    file.close();
}

} // namespace

class TestNoteStore : public QObject
{
    Q_OBJECT
private slots:
    void roundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());

        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.color = NoteColor::Pink;
        note.customColor = QStringLiteral("#3E4254");
        note.fontFamily = QStringLiteral("Noto Sans CJK SC");
        note.pinned = false;
        note.hidden = true;
        note.dockEdge = DockEdge::Right;
        note.dockScreen = QStringLiteral("HDMI-1");
        note.geometry = QRect(10, 20, 400, 500);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.reminderAt = note.createdAt.addSecs(3600);
        note.reminderFired = true;
        note.contentHtml = QStringLiteral("<p>你好</p>");
        note.plainText = QStringLiteral("你好");
        note.attachments = {QStringLiteral("/tmp/a.png")};
        note.collapsedTodos = {QStringLiteral("0")};
        note.opacity = 0.7;
        note.fontPointSize = 16;

        QString error;
        QVERIFY2(store.save(note, &error), qPrintable(error));
        QVERIFY(QFile::exists(store.databasePath()));
        QVERIFY2((QFileInfo(store.databasePath()).permissions()
                  & (QFileDevice::ReadGroup | QFileDevice::WriteGroup
                     | QFileDevice::ReadOther | QFileDevice::WriteOther)) == 0,
                 "database should not be group/world readable");
        const QList<Note> loaded = store.loadAll(&error);
        QVERIFY2(loaded.size() == 1, qPrintable(error));
        QCOMPARE(loaded.first().id, note.id);
        QCOMPARE(loaded.first().color, NoteColor::Pink);
        QCOMPARE(loaded.first().customColor, QStringLiteral("#3E4254"));
        QCOMPARE(loaded.first().fontFamily, QStringLiteral("Noto Sans CJK SC"));
        QCOMPARE(loaded.first().dockEdge, DockEdge::Right);
        QCOMPARE(loaded.first().dockScreen, QStringLiteral("HDMI-1"));
        QCOMPARE(loaded.first().pinned, false);
        QCOMPARE(loaded.first().hidden, true);
        QCOMPARE(loaded.first().geometry, note.geometry);
        QCOMPARE(loaded.first().reminderAt, note.reminderAt);
        QCOMPARE(loaded.first().reminderFired, true);
        QCOMPARE(loaded.first().contentHtml, note.contentHtml);
        QCOMPARE(loaded.first().plainText, note.plainText);
        QCOMPARE(loaded.first().attachments, note.attachments);
        QCOMPARE(loaded.first().collapsedTodos, note.collapsedTodos);
        QCOMPARE(loaded.first().opacity, 0.7);
        QCOMPARE(loaded.first().fontPointSize, 16);
    }

    void migratesLegacyJsonToSqliteAndBacksUp()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());

        Note first;
        first.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        first.color = NoteColor::Mint;
        first.geometry = QRect(12, 34, 420, 520);
        first.contentHtml = QStringLiteral("<p>first</p>");
        first.plainText = QStringLiteral("first");
        first.attachments = {QStringLiteral("/tmp/first.png")};
        first.collapsedTodos = {QStringLiteral("0"), QStringLiteral("2")};
        first.fontPointSize = 14;
        first.layoutVersion = 2;

        Note second;
        second.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        second.color = NoteColor::Pink;
        second.contentHtml = QStringLiteral("<p>second</p>");
        second.plainText = QStringLiteral("second");
        second.layoutVersion = 2;

        writeLegacyNote(store.notesDir(), first.id + QStringLiteral(".json"), first);
        writeLegacyNote(store.notesDir(), second.id + QStringLiteral(".json"), second);
        {
            QFile corrupted(store.notesDir() + QStringLiteral("/corrupted.json"));
            QVERIFY(corrupted.open(QIODevice::WriteOnly));
            corrupted.write("{not-json");
            corrupted.close();
        }

        QString error;
        QList<Note> loaded = store.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        std::sort(loaded.begin(), loaded.end(), [](const Note &a, const Note &b) {
            return a.id < b.id;
        });
        const Note expectedFirst = first.id < second.id ? first : second;
        const Note expectedSecond = first.id < second.id ? second : first;
        QCOMPARE(loaded.at(0).id, expectedFirst.id);
        QCOMPARE(loaded.at(0).color, expectedFirst.color);
        QCOMPARE(loaded.at(0).geometry, expectedFirst.geometry);
        QCOMPARE(loaded.at(0).contentHtml, expectedFirst.contentHtml);
        QCOMPARE(loaded.at(0).plainText, expectedFirst.plainText);
        QCOMPARE(loaded.at(0).attachments, expectedFirst.attachments);
        QCOMPARE(loaded.at(0).collapsedTodos, expectedFirst.collapsedTodos);
        QCOMPARE(loaded.at(0).fontPointSize, expectedFirst.fontPointSize);
        QCOMPARE(loaded.at(0).layoutVersion, expectedFirst.layoutVersion);
        QCOMPARE(loaded.at(1).id, expectedSecond.id);
        QCOMPARE(loaded.at(1).contentHtml, expectedSecond.contentHtml);

        // Legacy JSON is moved into a private backup after a successful import.
        QVERIFY(!QDir(store.notesDir()).exists());
        const QDir backupRoot(directory.path() + QStringLiteral("/backup"));
        const QStringList backups = backupRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        QCOMPARE(backups.size(), 1);
        const QDir backup(backupRoot.filePath(backups.first()));
        QVERIFY(QFile::exists(backup.filePath(expectedFirst.id + QStringLiteral(".json"))));
        QVERIFY(QFile::exists(backup.filePath(QStringLiteral("corrupted.json"))));

        // Subsequent loads use SQLite and do not create another backup.
        loaded = store.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(backupRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
        QVERIFY(!QDir(store.notesDir()).exists());

        NoteStore reloaded(directory.path());
        QCOMPARE(reloaded.loadAll(&error).size(), 2);
        QVERIFY2(error.isEmpty(), qPrintable(error));

        // New writes and deletes go through SQLite, not the legacy directory.
        first.contentHtml = QStringLiteral("<p>updated</p>");
        first.plainText = QStringLiteral("updated");
        QVERIFY2(reloaded.save(first, &error), qPrintable(error));
        QVERIFY(!QDir(store.notesDir()).exists());
        const QList<Note> updated = reloaded.loadAll(&error);
        QCOMPARE(updated.size(), 2);
        bool foundUpdated = false;
        for (const Note &note : updated) {
            if (note.id == first.id) {
                foundUpdated = true;
                QCOMPARE(note.contentHtml, first.contentHtml);
                QCOMPARE(note.plainText, first.plainText);
            }
        }
        QVERIFY(foundUpdated);
        QVERIFY(reloaded.remove(second, &error));
        QCOMPARE(reloaded.loadAll(&error).size(), 1);
    }

    void migrationBackupFailureKeepsLegacyDataAndRetries()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>keep me</p>");
        note.plainText = QStringLiteral("keep me");
        writeLegacyNote(store.notesDir(), note.id + QStringLiteral(".json"), note);

        // A regular file at the backup root blocks creating the backup folder.
        const QString backupRoot = directory.path() + QStringLiteral("/backup");
        QFile blocker(backupRoot);
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.write("blocked");
        blocker.close();

        QString error;
        const QList<Note> migrated = store.loadAll(&error);
        QCOMPARE(migrated.size(), 1);
        QCOMPARE(migrated.first().contentHtml, note.contentHtml);
        QVERIFY(error.contains(QStringLiteral("备份")));
        QVERIFY(QFile::exists(store.notesDir() + QLatin1Char('/') + note.id
                              + QStringLiteral(".json")));
        QVERIFY(QFile::remove(backupRoot));

        // The committed database is usable immediately, and the pending
        // backup move is retried on the next open.
        NoteStore retry(directory.path());
        const QList<Note> loaded = retry.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().contentHtml, note.contentHtml);
        QVERIFY(!QDir(store.notesDir()).exists());
        const QDir backupDir(backupRoot);
        QVERIFY(backupDir.exists());
        QVERIFY(!backupDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
        const QList<Note> afterBackup = retry.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(afterBackup.size(), 1);
    }

    void corruptDatabaseReportsErrorWithoutTouchingLegacyNotes()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>legacy</p>");
        note.plainText = QStringLiteral("legacy");
        writeLegacyNote(store.notesDir(), note.id + QStringLiteral(".json"), note);

        // A directory in place of the database file makes the open fail.
        QVERIFY(QDir().mkpath(store.databasePath()));
        QString error;
        QVERIFY(store.loadAll(&error).isEmpty());
        QVERIFY(!error.isEmpty());
        QVERIFY(QFile::exists(store.notesDir() + QLatin1Char('/') + note.id + QStringLiteral(".json")));
        QVERIFY(!QDir(directory.path() + QStringLiteral("/backup")).exists());
    }

    void legacyFontPointSizeAndLayoutVersionMigrate()
    {
        QJsonObject legacy;
        legacy.insert(QStringLiteral("id"), QStringLiteral("legacy"));
        legacy.insert(QStringLiteral("fontPointSize"), 13);
        const Note migrated = Note::fromJson(legacy);
        QCOMPARE(migrated.layoutVersion, 1);
        QCOMPARE(migrated.fontPointSize, 11);

        Note current;
        current.id = QStringLiteral("current");
        current.fontPointSize = 13;
        current.layoutVersion = 2;
        const Note restored = Note::fromJson(current.toJson());
        QCOMPARE(restored.layoutVersion, 2);
        QCOMPARE(restored.fontPointSize, 13);
    }

    void badAppearanceFieldsAreDropped()
    {
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.customColor = QStringLiteral("not-a-color");
        note.fontFamily = QStringLiteral("Bad\nFont");

        const Note restored = Note::fromJson(note.toJson());
        QVERIFY(restored.customColor.isEmpty());
        QVERIFY(restored.fontFamily.isEmpty());
    }

    void attachmentLifecycle()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        QVERIFY(store.save(note));

        const QString source = directory.path() + QStringLiteral("/source.txt");
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("hello");
        file.close();

        QString error;
        const QString target = store.addAttachment(note.id, source, &error);
        QVERIFY2(!target.isEmpty(), qPrintable(error));
        QVERIFY(QFile::exists(target));

        QVERIFY(store.remove(note, &error));
        QVERIFY(!QFile::exists(target));
        QVERIFY(store.loadAll().isEmpty());
    }

    void rejectsInvalidId()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());

        Note invalid;
        invalid.id = QStringLiteral("..");
        QVERIFY(!store.save(invalid));
        QVERIFY(store.noteFilePath(QStringLiteral("..")).isEmpty());
        QVERIFY(store.attachmentDir(QStringLiteral("..")).isEmpty());

        const QString sentinel = store.rootPath() + QStringLiteral("/sentinel.txt");
        QFile sentinelFile(sentinel);
        QVERIFY(sentinelFile.open(QIODevice::WriteOnly));
        sentinelFile.write("keep");
        sentinelFile.close();

        QDir().mkpath(store.notesDir());
        QFile evil(store.notesDir() + QStringLiteral("/evil.json"));
        QVERIFY(evil.open(QIODevice::WriteOnly));
        evil.write("{\"id\":\"..\"}");
        evil.close();

        QVERIFY(store.loadAll().isEmpty());
        QVERIFY(!store.remove(invalid));
        QVERIFY(QFile::exists(sentinel));
    }

    // A copied legacy backup carries the same id under another file name.
    // Migration would create two entries with one id, and deleting the note
    // would leave the copy behind to reappear on the next start.
    void ignoresFileNameMismatch()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());

        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        writeLegacyNote(store.notesDir(), note.id + QStringLiteral(".json"), note);

        const QString copy = store.notesDir() + QStringLiteral("/copy.json");
        QVERIFY(QFile::copy(store.noteFilePath(note.id), copy));

        QCOMPARE(store.loadAll().size(), 1);
        QVERIFY(store.remove(note));
        QVERIFY(store.loadAll().isEmpty());
    }

    void removeAttachmentStaysInsideNoteDirectory()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);

        const QString source = directory.path() + QStringLiteral("/source.txt");
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("hello");
        file.close();

        QString error;
        const QString target = store.addAttachment(id, source, &error);
        QVERIFY2(!target.isEmpty(), qPrintable(error));
        QVERIFY(store.removeAttachment(id, target, &error));
        QVERIFY(!QFile::exists(target));

        // A path outside the note's own attachment directory must be refused.
        QVERIFY(!store.removeAttachment(id, source, &error));
        QVERIFY(QFile::exists(source));
    }

    // Attachment cleanup deletes every file the saved document no longer
    // points at, so a missed reference would silently destroy a live image.
    void referencedImagesCoversEveryLocalSource()
    {
        const QString html = QStringLiteral(
            "<p><img src=\"file:///tmp/a.png\" width=\"10\"><img src='file:///tmp/b%20c.png'></p>"
            "<p><img src=\"https://example.com/remote.png\"><img src=\"relative.png\"></p>"
            "<p><a href=\"file:///tmp/not-an-image.png\">link</a></p>");

        const QStringList referenced = NoteStore::referencedImages(html);
        QCOMPARE(referenced.size(), 2);
        QVERIFY(referenced.contains(QStringLiteral("/tmp/a.png")));
        QVERIFY(referenced.contains(QStringLiteral("/tmp/b c.png")));
    }

    void referencedImagesIgnoresTextThatOnlyLooksLikeAnImage()
    {
        QCOMPARE(NoteStore::referencedImages(QStringLiteral("<p>src=\"file:///tmp/a.png\"</p>")),
                 QStringList());
        QCOMPARE(NoteStore::referencedImages(QString()), QStringList());
    }
};

QTEST_MAIN(TestNoteStore)
#include "tst_notestore.moc"
