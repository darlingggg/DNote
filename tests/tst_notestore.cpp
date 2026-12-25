#include <QtTest>

#include "NoteStore.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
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
        note.contentJson = QStringLiteral(
            "{\"type\":\"doc\",\"content\":[{\"type\":\"paragraph\","
            "\"content\":[{\"type\":\"text\",\"text\":\"你好\"}]}]}");
        note.plainText = QStringLiteral("你好");
        note.attachments = {QDir(directory.path()).filePath(QStringLiteral("a.png"))};
        note.collapsedTodos = {QStringLiteral("0")};
        note.opacity = 0.7;
        note.fontPointSize = 16;

        QString error;
        QVERIFY2(store.save(note, &error), qPrintable(error));
        QVERIFY(QFile::exists(store.databasePath()));
#ifndef Q_OS_WIN
        QVERIFY2((QFileInfo(store.databasePath()).permissions()
                  & (QFileDevice::ReadGroup | QFileDevice::WriteGroup
                     | QFileDevice::ReadOther | QFileDevice::WriteOther)) == 0,
                 "database should not be group/world readable");
#endif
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
        QCOMPARE(loaded.first().contentJson, note.contentJson);
        QCOMPARE(loaded.first().plainText, note.plainText);
        QCOMPARE(loaded.first().attachments, note.attachments);
        QCOMPARE(loaded.first().collapsedTodos, note.collapsedTodos);
        QCOMPARE(loaded.first().opacity, 0.7);
        QCOMPARE(loaded.first().fontPointSize, 16);
        note.inLibrary = true;
        note.location = QStringLiteral("学习日记/算法");
        QVERIFY2(store.save(note, &error), qPrintable(error));
        const QList<Note> withLibrary = store.loadAll(&error);
        QVERIFY2(withLibrary.size() == 1, qPrintable(error));
        QCOMPARE(withLibrary.first().inLibrary, true);
        QCOMPARE(withLibrary.first().location, QStringLiteral("学习日记/算法"));
    }

    void legacyJsonMapsArchivedAndNormalizesLocation()
    {
        QJsonObject legacy;
        legacy.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces));
        legacy.insert(QStringLiteral("archived"), true);
        legacy.insert(QStringLiteral("location"),
                      QStringLiteral(" 学习日记\\算法//./  "));
        const Note restored = Note::fromJson(legacy);
        QCOMPARE(restored.inLibrary, true);
        QCOMPARE(restored.location, QStringLiteral("学习日记/算法"));
        QCOMPARE(restored.contentJson, QString());
        QJsonObject nonStringContent;
        nonStringContent.insert(QStringLiteral("id"), QStringLiteral("x"));
        nonStringContent.insert(QStringLiteral("contentJson"), 42);
        QCOMPARE(Note::fromJson(nonStringContent).contentJson, QString());

        Note invalid;
        invalid.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        invalid.inLibrary = true;
        invalid.location = QStringLiteral("学习日记/../算法");
        QCOMPARE(Note::fromJson(invalid.toJson()).location, QString());
        QCOMPARE(Note::fromJson(invalid.toJson()).inLibrary, true);
        const QJsonObject serialized = invalid.toJson();
        QVERIFY(serialized.contains(QStringLiteral("inLibrary")));
        QVERIFY(!serialized.contains(QStringLiteral("archived")));
        QVERIFY(serialized.contains(QStringLiteral("location")));
        QCOMPARE(normalizeNoteLocation(QStringLiteral("a/./b/")), QStringLiteral("a/b"));
        QCOMPARE(normalizeNoteLocation(QStringLiteral("/a//b")), QStringLiteral("a/b"));
    }

    void migratesVersion3DatabaseToLibrarySchema()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        const QString activeId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString archivedId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString connectionName = QStringLiteral("dnote_test_v3_migration");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(store.databasePath());
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY2(query.exec(QStringLiteral(
                         "CREATE TABLE notes ("
                         "id TEXT PRIMARY KEY NOT NULL, color INTEGER NOT NULL, "
                         "custom_color TEXT NOT NULL, font_family TEXT NOT NULL, "
                         "font_point_size INTEGER NOT NULL, layout_version INTEGER NOT NULL, "
                         "pinned INTEGER NOT NULL, hidden INTEGER NOT NULL, "
                         "archived INTEGER NOT NULL, dock_edge TEXT NOT NULL, "
                         "dock_screen TEXT NOT NULL, x INTEGER NOT NULL, y INTEGER NOT NULL, "
                         "width INTEGER NOT NULL, height INTEGER NOT NULL, "
                         "created_at TEXT NOT NULL, updated_at TEXT NOT NULL, "
                         "reminder_at TEXT NOT NULL, reminder_fired INTEGER NOT NULL, "
                         "content_html TEXT NOT NULL, plain_text TEXT NOT NULL, "
                         "attachments_json TEXT NOT NULL, collapsed_todos_json TEXT NOT NULL, "
                         "opacity REAL NOT NULL)")),
                     qPrintable(query.lastError().text()));
            for (const auto &row : {qMakePair(activeId, 0), qMakePair(archivedId, 1)}) {
                QSqlQuery insert(db);
                insert.prepare(QStringLiteral(
                    "INSERT INTO notes VALUES (?, 0, '', '', 11, 2, 1, 0, ?, '', '', "
                    "0, 0, 0, 0, '2026-12-22T00:00:00.000', '2026-12-22T00:00:00.000', "
                    "'', 0, '<p>x</p>', ?, '[]', '[]', 1.0)"));
                insert.addBindValue(row.first);
                insert.addBindValue(row.second);
                insert.addBindValue(row.second == 1 ? QStringLiteral("旧归档") : QStringLiteral("活跃"));
                QVERIFY2(insert.exec(), qPrintable(insert.lastError().text()));
            }
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version = 3")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);

        NoteStore upgraded(directory.path());
        QString error;
        const QList<Note> loaded = upgraded.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        for (const Note &note : loaded) {
            QCOMPARE(note.location, QString());
            QCOMPARE(note.inLibrary, note.id == archivedId);
        }
        const QList<Note> reloaded = upgraded.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(reloaded.size(), 2);
        for (const Note &note : reloaded) {
            QCOMPARE(note.location, QString());
            QCOMPARE(note.inLibrary, note.id == archivedId);
        }
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(upgraded.databasePath());
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version")));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toInt(), 5);
            query.finish();
            QVERIFY(query.exec(QStringLiteral("PRAGMA table_info(notes)")));
            QStringList columns;
            while (query.next())
                columns.append(query.value(1).toString());
            QVERIFY(columns.contains(QStringLiteral("in_library")));
            QVERIFY(columns.contains(QStringLiteral("location")));
            QVERIFY(columns.contains(QStringLiteral("content_json")));
            QVERIFY(!columns.contains(QStringLiteral("archived")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);
    }

    void migratesVersion4DatabaseToContentJsonSchema()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString connectionName = QStringLiteral("dnote_test_v4_migration");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(store.databasePath());
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY2(query.exec(QStringLiteral(
                         "CREATE TABLE notes ("
                         "id TEXT PRIMARY KEY NOT NULL, color INTEGER NOT NULL, "
                         "custom_color TEXT NOT NULL, font_family TEXT NOT NULL, "
                         "font_point_size INTEGER NOT NULL, layout_version INTEGER NOT NULL, "
                         "pinned INTEGER NOT NULL, hidden INTEGER NOT NULL, "
                         "in_library INTEGER NOT NULL, dock_edge TEXT NOT NULL, "
                         "dock_screen TEXT NOT NULL, x INTEGER NOT NULL, y INTEGER NOT NULL, "
                         "width INTEGER NOT NULL, height INTEGER NOT NULL, "
                         "created_at TEXT NOT NULL, updated_at TEXT NOT NULL, "
                         "reminder_at TEXT NOT NULL, reminder_fired INTEGER NOT NULL, "
                         "content_html TEXT NOT NULL, plain_text TEXT NOT NULL, "
                         "attachments_json TEXT NOT NULL, collapsed_todos_json TEXT NOT NULL, "
                         "opacity REAL NOT NULL, location TEXT NOT NULL DEFAULT '')")),
                     qPrintable(query.lastError().text()));
            QSqlQuery insert(db);
            insert.prepare(QStringLiteral(
                "INSERT INTO notes VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
                "?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
            insert.addBindValue(noteId);
            insert.addBindValue(2);
            insert.addBindValue(QStringLiteral("#3E4254"));
            insert.addBindValue(QStringLiteral("Noto Sans CJK SC"));
            insert.addBindValue(16);
            insert.addBindValue(2);
            insert.addBindValue(0);
            insert.addBindValue(1);
            insert.addBindValue(1);
            insert.addBindValue(QStringLiteral("right"));
            insert.addBindValue(QStringLiteral("HDMI-1"));
            insert.addBindValue(10);
            insert.addBindValue(20);
            insert.addBindValue(400);
            insert.addBindValue(500);
            insert.addBindValue(QStringLiteral("2026-12-24T01:02:03.000"));
            insert.addBindValue(QStringLiteral("2026-12-24T04:05:06.000"));
            insert.addBindValue(QStringLiteral("2026-12-25T00:00:00.000"));
            insert.addBindValue(1);
            insert.addBindValue(QStringLiteral("<p>v4 content</p>"));
            insert.addBindValue(QStringLiteral("v4 content"));
            insert.addBindValue(QStringLiteral("[\"/tmp/a.png\"]"));
            insert.addBindValue(QStringLiteral("[\"0\"]"));
            insert.addBindValue(0.7);
            insert.addBindValue(QStringLiteral("学习日记/算法"));
            QVERIFY2(insert.exec(), qPrintable(insert.lastError().text()));
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version = 4")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);

        NoteStore upgraded(directory.path());
        QString error;
        const QList<Note> loaded = upgraded.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.size(), 1);
        const Note &note = loaded.first();
        QCOMPARE(note.id, noteId);
        QCOMPARE(note.color, NoteColor::Blue);
        QCOMPARE(note.customColor, QStringLiteral("#3E4254"));
        QCOMPARE(note.fontFamily, QStringLiteral("Noto Sans CJK SC"));
        QCOMPARE(note.fontPointSize, 16);
        QCOMPARE(note.layoutVersion, 2);
        QCOMPARE(note.pinned, false);
        QCOMPARE(note.hidden, true);
        QCOMPARE(note.inLibrary, true);
        QCOMPARE(note.location, QStringLiteral("学习日记/算法"));
        QCOMPARE(note.dockEdge, DockEdge::Right);
        QCOMPARE(note.dockScreen, QStringLiteral("HDMI-1"));
        QCOMPARE(note.geometry, QRect(10, 20, 400, 500));
        QCOMPARE(note.createdAt,
                 QDateTime::fromString(QStringLiteral("2026-12-24T01:02:03.000"),
                                       Qt::ISODateWithMs));
        QCOMPARE(note.updatedAt,
                 QDateTime::fromString(QStringLiteral("2026-12-24T04:05:06.000"),
                                       Qt::ISODateWithMs));
        QCOMPARE(note.reminderAt,
                 QDateTime::fromString(QStringLiteral("2026-12-25T00:00:00.000"),
                                       Qt::ISODateWithMs));
        QCOMPARE(note.reminderFired, true);
        QCOMPARE(note.contentHtml, QStringLiteral("<p>v4 content</p>"));
        QVERIFY(note.contentJson.isEmpty());
        QCOMPARE(note.plainText, QStringLiteral("v4 content"));
        QCOMPARE(note.attachments, QStringList{QStringLiteral("/tmp/a.png")});
        QCOMPARE(note.collapsedTodos, QStringList{QStringLiteral("0")});
        QCOMPARE(note.opacity, 0.7);

        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(upgraded.databasePath());
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version")));
            QVERIFY(query.next());
            QCOMPARE(query.value(0).toInt(), 5);
            query.finish();
            QVERIFY(query.exec(QStringLiteral("PRAGMA table_info(notes)")));
            QStringList columns;
            while (query.next())
                columns.append(query.value(1).toString());
            QVERIFY(columns.contains(QStringLiteral("content_json")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);

        Note updated = note;
        updated.contentJson = QStringLiteral("{\"type\":\"doc\",\"content\":[]}");
        QVERIFY2(upgraded.save(updated, &error), qPrintable(error));
        const QList<Note> reloaded = upgraded.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(reloaded.size(), 1);
        QCOMPARE(reloaded.first().contentJson, updated.contentJson);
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
        first.attachments = {QDir(directory.path()).filePath(QStringLiteral("first.png"))};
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
        // /tmp/... here are file:// URL literals for parser tests, not
        // filesystem paths that are created or accessed.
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
        // file:// URL literal for parser tests; not a filesystem path.
        QCOMPARE(NoteStore::referencedImages(QStringLiteral("<p>src=\"file:///tmp/a.png\"</p>")),
                 QStringList());
        QCOMPARE(NoteStore::referencedImages(QString()), QStringList());
    }

    void referencedAttachmentPathsResolvesLegacyAndMediaUrls()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        // /tmp/... is a file:// URL literal for parser tests, never written.
        const QString html = QStringLiteral(
            "<p><img src=\"file:///tmp/legacy.png\">"
            "<img src='dnote://media/%1/pasted.png'>"
            "<img src=\"dnote://media/%1/pasted.png\">"
            "<img src=\"dnote://media/%1/../outside.png\">"
            "<img src=\"dnote://media/%1/sub/nested.png\">"
            "<img src=\"dnote://media/%1/\">"
            "<img src=\"https://example.com/remote.png\"></p>").arg(noteId);

        const QStringList referenced = store.referencedAttachmentPaths(html);
        QCOMPARE(referenced.size(), 2);
        QVERIFY(referenced.contains(QStringLiteral("/tmp/legacy.png")));
        QVERIFY(referenced.contains(store.attachmentsRoot() + QLatin1Char('/') + noteId
                                    + QStringLiteral("/pasted.png")));
    }

    void referencedAttachmentPathsScansContentJsonAndDeduplicates()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString contentJson = QStringLiteral(
            "{\"type\":\"doc\",\"content\":["
            "{\"type\":\"image\",\"attrs\":{\"src\":\"dnote://media/%1/json-only.png\"}},"
            "{\"type\":\"image\",\"attrs\":{\"src\":\"dnote://media/%1/shared.png\"}},"
            "{\"type\":\"image\",\"attrs\":{\"src\":\"dnote://media/%1/../outside.png\"}},"
            "{\"type\":\"image\",\"attrs\":{\"src\":\"dnote://media/%1/sub/nested.png\"}},"
            "{\"type\":\"text\",\"text\":\"dnote://media/%1/plain-text.png\"}]}").arg(noteId);
        // /tmp/... is a file:// URL literal for parser tests, never written.
        const QString html = QStringLiteral(
            "<p><img src=\"file:///tmp/legacy.png\">"
            "<img src=\"dnote://media/%1/shared.png\"></p>").arg(noteId);

        const QString mediaRoot = store.attachmentsRoot() + QLatin1Char('/') + noteId
            + QLatin1Char('/');
        const QStringList referenced = store.referencedAttachmentPaths(html, contentJson);
        QCOMPARE(referenced.size(), 3);
        QVERIFY(referenced.contains(QStringLiteral("/tmp/legacy.png")));
        QVERIFY(referenced.contains(mediaRoot + QStringLiteral("shared.png")));
        QVERIFY(referenced.contains(mediaRoot + QStringLiteral("json-only.png")));

        const QStringList jsonOnly = store.referencedAttachmentPaths(QString(), contentJson);
        QCOMPARE(jsonOnly.size(), 2);
        QVERIFY(jsonOnly.contains(mediaRoot + QStringLiteral("shared.png")));
        QVERIFY(jsonOnly.contains(mediaRoot + QStringLiteral("json-only.png")));

        QCOMPARE(store.referencedAttachmentPaths(html).size(), 2);
    }
};

QTEST_MAIN(TestNoteStore)
#include "tst_notestore.moc"
