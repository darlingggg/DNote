#include <QtTest>

#include "NoteStore.h"

#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QUuid>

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
        note.opacity = 0.7;
        note.fontPointSize = 16;

        QString error;
        QVERIFY2(store.save(note, &error), qPrintable(error));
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
        QCOMPARE(loaded.first().opacity, 0.7);
        QCOMPARE(loaded.first().fontPointSize, 16);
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

    // A copied backup carries the same id under another file name. Loading it
    // would create two entries with one id, and deleting the note would leave
    // the copy behind to reappear on the next start.
    void ignoresFileNameMismatch()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());

        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        QVERIFY(store.save(note));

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
