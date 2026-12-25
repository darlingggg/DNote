#include <QtTest>

#include "memory/MemoryQuery.h"
#include "memory/MemoryStore.h"
#include "model/Note.h"
#include "model/NoteStore.h"
#include "fakecloud.h"
#include "mockhttpserver.h"
#include "sync/CloudSnapshotCodec.h"
#include "sync/CloudSnapshotStore.h"
#include "sync/CloudSyncService.h"
#include "sync/CloudSyncState.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <QUuid>

#include <atomic>
#include <memory>

#include <functional>

namespace {

QString uuidString()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

void writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(bytes);
    file.close();
}

QByteArray tinyPng()
{
    return QByteArray("\x89PNG\r\n\x1a\nDNoteCloudTestAttachment", 37);
}

Note makeNote(const QString &id, const QString &text, const QString &location = QString())
{
    Note note;
    note.id = id;
    note.color = NoteColor::Mint;
    note.customColor = QStringLiteral("#112233");
    note.fontFamily = QStringLiteral("JetBrains Mono");
    note.fontPointSize = 13;
    note.layoutVersion = 2;
    note.pinned = true;
    note.hidden = false;
    note.inLibrary = true;
    note.location = location;
    note.dockEdge = DockEdge::Right;
    note.dockScreen = QStringLiteral("screen-1");
    note.geometry = QRect(10, 20, 360, 280);
    note.createdAt = QDateTime::fromString(QStringLiteral("2026-12-20T10:00:00.000Z"),
                                           Qt::ISODateWithMs);
    note.updatedAt = QDateTime::fromString(QStringLiteral("2026-12-21T11:30:00.000Z"),
                                           Qt::ISODateWithMs);
    note.reminderAt = QDateTime::fromString(QStringLiteral("2026-12-25T08:00:00.000Z"),
                                            Qt::ISODateWithMs);
    note.reminderFired = false;
    note.contentHtml = QStringLiteral("<h1>%1</h1><p>%2</p>").arg(text, text);
    note.plainText = text;
    note.opacity = 0.85;
    note.collapsedTodos = QStringList{QStringLiteral("0"), QStringLiteral("2")};
    return note;
}

void createAttachment(NoteStore &store, Note &note, const QByteArray &bytes,
                      const QString &suffix = QStringLiteral("png"))
{
    const QString source = store.rootPath() + QStringLiteral("/source-") + uuidString()
        + QLatin1Char('.') + suffix;
    writeFile(source, bytes);
    QString error;
    const QString stored = store.addAttachment(note.id, source, &error);
    QVERIFY2(!stored.isEmpty(), qPrintable(error));
    QFile::remove(source);
    note.attachments.append(stored);
}

NoteProcessing findProcessing(const QList<NoteProcessing> &rows, const QString &noteId)
{
    for (const NoteProcessing &row : rows) {
        if (row.noteId == noteId)
            return row;
    }
    return NoteProcessing();
}

MemoryItem findMemory(const QList<MemoryItem> &items, const QString &id)
{
    for (const MemoryItem &item : items) {
        if (item.id == id)
            return item;
    }
    return MemoryItem();
}

CloudSnapshot parseOk(const QByteArray &json)
{
    CloudSnapshot snapshot;
    QString error;
    const bool ok = CloudSnapshotCodec::parseManifest(json, &snapshot, &error);
    Q_ASSERT_X(ok, "parseOk", qPrintable(error));
    return snapshot;
}

QJsonObject manifestObject(const CloudSnapshot &snapshot)
{
    const QByteArray json = CloudSnapshotCodec::serializeManifest(snapshot);
    return QJsonDocument::fromJson(json).object();
}

QByteArray manifestBytes(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

struct AuthOutcome
{
    bool got = false;
    QString action;
    bool ok = false;
    CloudAuthSession session;
    CloudError error;
};

AuthOutcome waitAuth(CloudSyncService &service, const std::function<void()> &trigger,
                     int timeoutMs = 5000)
{
    AuthOutcome outcome;
    QEventLoop loop;
    QObject::connect(&service, &CloudSyncService::authFinished, &loop,
                     [&](const QString &action, bool ok, const CloudAuthSession &session,
                         const CloudError &error) {
                         outcome.got = true;
                         outcome.action = action;
                         outcome.ok = ok;
                         outcome.session = session;
                         outcome.error = error;
                         loop.quit();
                     });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    trigger();
    loop.exec();
    if (!outcome.got)
        outcome.error.code = QStringLiteral("test_timeout");
    return outcome;
}

struct LogoutOutcome
{
    bool got = false;
    bool ok = false;
    CloudError error;
};

LogoutOutcome waitLogout(CloudSyncService &service, const std::function<void()> &trigger,
                         int timeoutMs = 5000)
{
    LogoutOutcome outcome;
    QEventLoop loop;
    QObject::connect(&service, &CloudSyncService::logoutFinished, &loop,
                     [&](bool ok, const CloudError &error) {
                         outcome.got = true;
                         outcome.ok = ok;
                         outcome.error = error;
                         loop.quit();
                     });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    trigger();
    loop.exec();
    if (!outcome.got)
        outcome.error.code = QStringLiteral("test_timeout");
    return outcome;
}

struct UploadOutcome
{
    bool got = false;
    bool ok = false;
    CloudUploadResult result;
    CloudError error;
};

UploadOutcome waitUpload(CloudSyncService &service, const std::function<void()> &trigger,
                         int timeoutMs = 10000)
{
    UploadOutcome outcome;
    QEventLoop loop;
    QObject::connect(&service, &CloudSyncService::uploadFinished, &loop,
                     [&](bool ok, const CloudUploadResult &result, const CloudError &error) {
                         outcome.got = true;
                         outcome.ok = ok;
                         outcome.result = result;
                         outcome.error = error;
                         loop.quit();
                     });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    trigger();
    loop.exec();
    if (!outcome.got)
        outcome.error.code = QStringLiteral("test_timeout");
    return outcome;
}

struct RestoreOutcome
{
    bool got = false;
    bool ok = false;
    CloudRestoreResult result;
    CloudError error;
};

RestoreOutcome waitRestore(CloudSyncService &service, const std::function<void()> &trigger,
                           int timeoutMs = 10000)
{
    RestoreOutcome outcome;
    QEventLoop loop;
    QObject::connect(&service, &CloudSyncService::restoreFinished, &loop,
                     [&](bool ok, const CloudRestoreResult &result, const CloudError &error) {
                         outcome.got = true;
                         outcome.ok = ok;
                         outcome.result = result;
                         outcome.error = error;
                         loop.quit();
                     });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    trigger();
    loop.exec();
    if (!outcome.got)
        outcome.error.code = QStringLiteral("test_timeout");
    return outcome;
}

} // namespace

using namespace fakecloud;

class TestCloud : public QObject
{
    Q_OBJECT
private slots:
    void serverUrlValidation()
    {
        QString normalized;
        QString error;
        QVERIFY(CloudSyncService::normalizeServerUrl(QStringLiteral("https://8.141.113.19"),
                                                    &normalized, &error));
        QCOMPARE(normalized, QStringLiteral("https://8.141.113.19"));
        QVERIFY(CloudSyncService::normalizeServerUrl(QStringLiteral("https://EXAMPLE.com:8443/"),
                                                    &normalized, &error));
        QCOMPARE(normalized, QStringLiteral("https://example.com:8443"));
        QVERIFY(CloudSyncService::normalizeServerUrl(QStringLiteral("http://127.0.0.1:8080"),
                                                    &normalized, &error));
        QCOMPARE(normalized, QStringLiteral("http://127.0.0.1:8080"));
        QVERIFY(CloudSyncService::normalizeServerUrl(QStringLiteral("http://localhost:9000/"),
                                                    &normalized, &error));
        QVERIFY(!CloudSyncService::normalizeServerUrl(QStringLiteral("http://8.141.113.19"),
                                                     &normalized, &error));
        QVERIFY(error.contains(QStringLiteral("HTTPS")));
        QVERIFY(!CloudSyncService::normalizeServerUrl(QStringLiteral("http://192.168.1.2"),
                                                     &normalized, &error));
        QVERIFY(!CloudSyncService::normalizeServerUrl(QStringLiteral("ftp://example.com"),
                                                     &normalized, &error));
        QVERIFY(!CloudSyncService::normalizeServerUrl(QStringLiteral("https://example.com/path"),
                                                     &normalized, &error));
        QVERIFY(!CloudSyncService::normalizeServerUrl(QStringLiteral("https://u:p@example.com"),
                                                     &normalized, &error));
        QVERIFY(!CloudSyncService::normalizeServerUrl(QStringLiteral("https://example.com?x=1"),
                                                     &normalized, &error));
        QVERIFY(!CloudSyncService::normalizeServerUrl(QString(), &normalized, &error));
    }

    void manifestCodecRoundtripAndValidation()
    {
        CloudSnapshot snapshot;
        Note note = makeNote(uuidString(), QStringLiteral("便携快照"));
        note.attachments = QStringList{QStringLiteral("photo.png")};
        note.contentHtml = QStringLiteral(
            "<p>便携快照</p><img src=\"dnote-attachment://%1/photo.png\">").arg(note.id);
        note.contentJson = QStringLiteral(
            "{\"type\":\"doc\",\"content\":[{\"type\":\"image\",\"attrs\":"
            "{\"src\":\"dnote://media/%1/photo.png\"}}]}").arg(note.id);
        snapshot.notes.append(note);
        NoteProcessing processing;
        processing.noteId = note.id;
        processing.extractedHash = QStringLiteral("hash-value");
        processing.extractedAt = QDateTime::fromString(QStringLiteral("2026-12-22T01:02:03Z"),
                                                       Qt::ISODateWithMs);
        processing.extractorVersion = 2;
        processing.lastError = QStringLiteral("无");
        processing.lastAttemptAt = processing.extractedAt;
        snapshot.processing.append(processing);
        MemoryItem memory;
        memory.id = uuidString();
        memory.noteId = note.id;
        memory.kind = MemoryKind::Preference;
        memory.title = QStringLiteral("偏好");
        memory.content = QStringLiteral("喜欢乌龙茶");
        memory.eventTime = QStringLiteral("2026-12-22");
        memory.keywords = QStringList{QStringLiteral("乌龙茶"), QStringLiteral("饮品")};
        memory.sourceHash = QStringLiteral("hash-value");
        memory.createdAt = processing.extractedAt;
        snapshot.memories.append(memory);
        CloudAttachment attachment;
        attachment.noteId = note.id;
        attachment.filename = QStringLiteral("photo.png");
        attachment.sha256 = CloudSnapshotCodec::sha256Hex(tinyPng());
        attachment.size = tinyPng().size();
        snapshot.attachments.append(attachment);

        const QByteArray json = CloudSnapshotCodec::serializeManifest(snapshot);
        CloudSnapshot parsed;
        QString error;
        QVERIFY2(CloudSnapshotCodec::parseManifest(json, &parsed, &error), qPrintable(error));
        QCOMPARE(parsed.notes.size(), 1);
        QCOMPARE(parsed.notes.first().id, note.id);
        QCOMPARE(parsed.notes.first().attachments, QStringList{QStringLiteral("photo.png")});
        QCOMPARE(parsed.notes.first().contentJson, note.contentJson);
        QCOMPARE(parsed.processing.size(), 1);
        QCOMPARE(parsed.processing.first().noteId, note.id);
        QCOMPARE(parsed.processing.first().extractedHash, QStringLiteral("hash-value"));
        QCOMPARE(parsed.processing.first().extractorVersion, 2);
        QCOMPARE(parsed.memories.size(), 1);
        QCOMPARE(parsed.memories.first().kind, MemoryKind::Preference);
        QCOMPARE(parsed.memories.first().content, QStringLiteral("喜欢乌龙茶"));
        QCOMPARE(parsed.memories.first().keywords,
                 QStringList({QStringLiteral("乌龙茶"), QStringLiteral("饮品")}));
        QCOMPARE(parsed.attachments.size(), 1);
        QCOMPARE(parsed.attachments.first().filename, QStringLiteral("photo.png"));
        QCOMPARE(parsed.attachments.first().sha256, attachment.sha256);
        QCOMPARE(parsed.attachments.first().size, attachment.size);

        auto rejects = [](const QJsonObject &object) {
            CloudSnapshot tmp;
            QString parseError;
            return !CloudSnapshotCodec::parseManifest(manifestBytes(object), &tmp, &parseError);
        };
        QJsonObject badFormat = manifestObject(snapshot);
        badFormat.insert(QStringLiteral("formatVersion"), 2);
        QVERIFY(rejects(badFormat));
        QJsonObject fractionalFormat = manifestObject(snapshot);
        fractionalFormat.insert(QStringLiteral("formatVersion"), 1.5);
        QVERIFY(rejects(fractionalFormat));

        QJsonObject duplicateNote = manifestObject(snapshot);
        QJsonArray notes = duplicateNote.value(QStringLiteral("notes")).toArray();
        notes.append(notes.first());
        duplicateNote.insert(QStringLiteral("notes"), notes);
        QVERIFY(rejects(duplicateNote));

        QJsonObject unsafeFilename = manifestObject(snapshot);
        {
            QJsonArray notesArray = unsafeFilename.value(QStringLiteral("notes")).toArray();
            QJsonObject noteObject = notesArray.first().toObject();
            noteObject.insert(QStringLiteral("attachments"),
                              QJsonArray{QStringLiteral("../evil.png")});
            notesArray.replace(0, noteObject);
            unsafeFilename.insert(QStringLiteral("notes"), notesArray);
        }
        QVERIFY(rejects(unsafeFilename));

        QJsonObject missingAttachmentEntry = manifestObject(snapshot);
        {
            QJsonArray notesArray = missingAttachmentEntry.value(QStringLiteral("notes")).toArray();
            QJsonObject noteObject = notesArray.first().toObject();
            noteObject.insert(QStringLiteral("attachments"),
                              QJsonArray{QStringLiteral("extra.png")});
            notesArray.replace(0, noteObject);
            missingAttachmentEntry.insert(QStringLiteral("notes"), notesArray);
        }
        QVERIFY(rejects(missingAttachmentEntry));

        QJsonObject badSha = manifestObject(snapshot);
        {
            QJsonArray attachments = badSha.value(QStringLiteral("attachments")).toArray();
            QJsonObject item = attachments.first().toObject();
            item.insert(QStringLiteral("sha256"), QString(64, QLatin1Char('A')));
            attachments.replace(0, item);
            badSha.insert(QStringLiteral("attachments"), attachments);
        }
        QVERIFY(rejects(badSha));

        QJsonObject badSize = manifestObject(snapshot);
        {
            QJsonArray attachments = badSize.value(QStringLiteral("attachments")).toArray();
            QJsonObject item = attachments.first().toObject();
            item.insert(QStringLiteral("size"), static_cast<double>(CloudMaxAttachmentBytes + 1));
            attachments.replace(0, item);
            badSize.insert(QStringLiteral("attachments"), attachments);
        }
        QVERIFY(rejects(badSize));

        QJsonObject badKind = manifestObject(snapshot);
        {
            QJsonArray memories = badKind.value(QStringLiteral("memories")).toArray();
            QJsonObject item = memories.first().toObject();
            item.insert(QStringLiteral("kind"), QStringLiteral("unknown"));
            memories.replace(0, item);
            badKind.insert(QStringLiteral("memories"), memories);
        }
        QVERIFY(rejects(badKind));

        QJsonObject badReference = manifestObject(snapshot);
        {
            QJsonArray memories = badReference.value(QStringLiteral("memories")).toArray();
            QJsonObject item = memories.first().toObject();
            item.insert(QStringLiteral("noteId"), uuidString());
            memories.replace(0, item);
            badReference.insert(QStringLiteral("memories"), memories);
        }
        QVERIFY(rejects(badReference));

        QVERIFY(!CloudSnapshotCodec::parseManifest(QByteArrayLiteral("{bad"), &parsed, &error));
    }

    void htmlPortableAndRestoreRewrite()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString noteId = uuidString();
        const QString oldPath = dir.path() + QStringLiteral("/attachments/") + noteId
            + QStringLiteral("/photo.png");
        QDir().mkpath(QFileInfo(oldPath).absolutePath());
        writeFile(oldPath, tinyPng());
        QHash<QString, QString> canonicalToFilename;
        canonicalToFilename.insert(CloudSnapshotCodec::pathKey(oldPath),
                                   QStringLiteral("photo.png"));
        const QString html = QStringLiteral(
            "<p>图</p><img src=\"%1\"><img src='https://example.com/remote.png'>")
                                 .arg(QUrl::fromLocalFile(oldPath).toString());
        QString portable;
        QString error;
        QVERIFY2(CloudSnapshotCodec::portableHtml(html, noteId, canonicalToFilename, &portable,
                                                  &error),
                 qPrintable(error));
        const QString placeholder = CloudSnapshotCodec::attachmentPlaceholder(noteId,
                                                                              QStringLiteral("photo.png"));
        QVERIFY(portable.contains(placeholder));
        QVERIFY(portable.contains(QStringLiteral("https://example.com/remote.png")));
        QVERIFY(!portable.contains(QUrl::fromLocalFile(oldPath).toString()));

        const QString newPath = dir.path() + QStringLiteral("/new-attachments/") + noteId
            + QStringLiteral("/photo.png");
        QHash<QString, QString> filenameToPath;
        filenameToPath.insert(QStringLiteral("photo.png"), newPath);
        QString restored;
        QVERIFY2(CloudSnapshotCodec::restoreHtml(portable, noteId, filenameToPath, &restored,
                                                 &error),
                 qPrintable(error));
        QVERIFY(restored.contains(QUrl::fromLocalFile(newPath).toString()));
        QVERIFY(restored.contains(QStringLiteral("https://example.com/remote.png")));
        QVERIFY(!restored.contains(placeholder));

        QString unknownHtml = QStringLiteral(
            "<img src=\"%1\">").arg(CloudSnapshotCodec::attachmentPlaceholder(
                noteId, QStringLiteral("missing.png")));
        QVERIFY(!CloudSnapshotCodec::restoreHtml(unknownHtml, noteId, filenameToPath, &restored,
                                                 &error));
        QVERIFY(!error.isEmpty());

        QString wrongNote = QStringLiteral(
            "<img src=\"%1\">").arg(CloudSnapshotCodec::attachmentPlaceholder(
                uuidString(), QStringLiteral("photo.png")));
        QVERIFY(!CloudSnapshotCodec::restoreHtml(wrongNote, noteId, filenameToPath, &restored,
                                                 &error));
    }

    void syncStateRoundtripAndPermissions()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/config/cloud.json");
        CloudSyncState state(path);
        CloudSyncSettings loaded;
        QString error;
        QVERIFY2(state.load(&loaded, &error), qPrintable(error));
        QVERIFY(!loaded.hasToken());
        QVERIFY(loaded.serverUrl.isEmpty());

        CloudSyncSettings settings;
        settings.serverUrl = QStringLiteral("https://8.141.113.19");
        settings.username = QStringLiteral("alice");
        settings.token = QStringLiteral("secret-token-value");
        settings.expiresAt = QDateTime::fromString(QStringLiteral("2027-01-23T00:00:00Z"),
                                                   Qt::ISODateWithMs);
        settings.userId = uuidString();
        settings.lastRevision = 7;
        QVERIFY2(state.save(settings, &error), qPrintable(error));
        QVERIFY(QFileInfo::exists(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray payload = file.readAll();
        QVERIFY(!payload.contains("password"));
#ifndef Q_OS_WIN
        const QFile::Permissions permissions = QFile::permissions(path);
        QVERIFY(permissions.testFlag(QFileDevice::ReadOwner));
        QVERIFY(permissions.testFlag(QFileDevice::WriteOwner));
        QVERIFY(!permissions.testFlag(QFileDevice::ReadGroup));
        QVERIFY(!permissions.testFlag(QFileDevice::ReadOther));
#endif
        CloudSyncState reloaded(path);
        QVERIFY2(reloaded.load(&loaded, &error), qPrintable(error));
        QCOMPARE(loaded.serverUrl, settings.serverUrl);
        QCOMPARE(loaded.username, settings.username);
        QCOMPARE(loaded.token, settings.token);
        QCOMPARE(loaded.userId, settings.userId);
        QCOMPARE(loaded.lastRevision, settings.lastRevision);
        QVERIFY(loaded.expiresAt.isValid());

        loaded.clearSession();
        QVERIFY(!loaded.hasToken());
        QCOMPARE(loaded.username, settings.username);
        QVERIFY2(reloaded.save(loaded, &error), qPrintable(error));
        CloudSyncSettings loggedOut;
        QVERIFY(reloaded.load(&loggedOut, &error));
        QVERIFY(!loggedOut.hasToken());
        QCOMPARE(loggedOut.username, settings.username);

        QVERIFY2(reloaded.clear(&error), qPrintable(error));
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY(reloaded.load(&loggedOut, &error));
        QVERIFY(!loggedOut.hasToken());
    }

    void exportRejectsBadAttachments()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        NoteStore store(dir.path());
        const QString noteId = uuidString();
        Note note = makeNote(noteId, QStringLiteral("坏附件"));
        QString error;
        QVERIFY2(store.save(note, &error), qPrintable(error));

        const QString outside = dir.path() + QStringLiteral("/outside.txt");
        writeFile(outside, QByteArrayLiteral("outside"));
        note.attachments = QStringList{outside};
        QVERIFY2(store.save(note, &error), qPrintable(error));
        CloudExportData data;
        QVERIFY(!CloudSnapshotStore::exportSnapshot(dir.path(), QStringLiteral("test"), &data,
                                                    &error));
        QVERIFY(!error.isEmpty());

        note.attachments = QStringList{store.attachmentDir(noteId)
                                       + QStringLiteral("/missing.png")};
        QVERIFY2(store.save(note, &error), qPrintable(error));
        QVERIFY(!CloudSnapshotStore::exportSnapshot(dir.path(), QStringLiteral("test"), &data,
                                                    &error));
        QVERIFY(!error.isEmpty());
    }

    void mixedCaseUuidManifestRestores()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString noteId = uuidString();
        Note note = makeNote(noteId, QStringLiteral("大小写 ID"));
        note.attachments = QStringList{QStringLiteral("photo.png")};
        note.contentHtml = QStringLiteral("<p>大小写 ID</p><img src=\"%1\">")
                               .arg(CloudSnapshotCodec::attachmentPlaceholder(
                                   noteId, QStringLiteral("photo.png")));
        CloudSnapshot portable;
        portable.notes.append(note);
        NoteProcessing processing;
        processing.noteId = noteId.toUpper();
        processing.extractedHash = QStringLiteral("hash");
        processing.extractedAt = QDateTime::currentDateTimeUtc();
        processing.extractorVersion = 2;
        portable.processing.append(processing);
        MemoryItem memory;
        memory.id = uuidString().toUpper();
        memory.noteId = noteId.toUpper();
        memory.kind = MemoryKind::Fact;
        memory.title = QStringLiteral("大小写");
        memory.content = QStringLiteral("大小写记忆");
        memory.sourceHash = QStringLiteral("hash");
        memory.createdAt = QDateTime::currentDateTimeUtc();
        portable.memories.append(memory);
        CloudAttachment attachment;
        attachment.noteId = noteId.toUpper();
        attachment.filename = QStringLiteral("photo.png");
        attachment.sha256 = CloudSnapshotCodec::sha256Hex(tinyPng());
        attachment.size = tinyPng().size();
        portable.attachments.append(attachment);

        const QByteArray json = CloudSnapshotCodec::serializeManifest(portable);
        CloudSnapshot parsed;
        QString error;
        QVERIFY2(CloudSnapshotCodec::parseManifest(json, &parsed, &error), qPrintable(error));
        QCOMPARE(parsed.notes.first().id, noteId);
        QCOMPARE(parsed.processing.first().noteId, noteId);
        QCOMPARE(parsed.memories.first().noteId, noteId);
        QCOMPARE(parsed.attachments.first().noteId, noteId);

        QTemporaryDir blobDir;
        QVERIFY(blobDir.isValid());
        const QString blobPath = blobDir.path() + QStringLiteral("/photo");
        writeFile(blobPath, tinyPng());
        QHash<QString, QString> blobFiles;
        blobFiles.insert(attachment.sha256, blobPath);
        QString backupPath;
        QVERIFY2(CloudSnapshotStore::restoreSnapshot(directory.path(), parsed, blobFiles,
                                                     &backupPath, &error),
                 qPrintable(error));
        NoteStore store(directory.path());
        const QList<Note> restored = store.loadAll();
        QCOMPARE(restored.size(), 1);
        QCOMPARE(restored.first().id, noteId);
        QCOMPARE(restored.first().attachments.size(), 1);
        QVERIFY(restored.first().attachments.first().startsWith(
            store.attachmentDir(noteId) + QLatin1Char('/')));
        QVERIFY(QFileInfo::exists(restored.first().attachments.first()));
        MemoryStore memoryStore(store.databasePath());
        QCOMPARE(memoryStore.loadMemories().size(), 1);
        QCOMPARE(memoryStore.processingRows().value(noteId).extractedHash,
                 QStringLiteral("hash"));
    }

    void cancellationStopsLocalExportAndRestore()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        QString error;
        QVERIFY2(store.save(makeNote(uuidString(), QStringLiteral("取消测试"))), qPrintable(error));
        auto cancel = std::make_shared<std::atomic_bool>(true);
        CloudExportData data;
        QVERIFY(!CloudSnapshotStore::exportSnapshot(directory.path(), QStringLiteral("test"),
                                                    &data, &error, cancel));
        QCOMPARE(error, QStringLiteral("操作已取消"));

        QTemporaryDir restoreDir;
        QVERIFY(restoreDir.isValid());
        NoteStore warm(restoreDir.path());
        warm.loadAll(&error);
        CloudSnapshot snapshot;
        QString backupPath;
        QVERIFY(!CloudSnapshotStore::restoreSnapshot(restoreDir.path(), snapshot,
                                                     QHash<QString, QString>(), &backupPath,
                                                     &error, cancel));
        QCOMPARE(error, QStringLiteral("操作已取消"));
        QCOMPARE(NoteStore(restoreDir.path()).loadAll().size(), 0);
    }

    void exportAndRestoreRoundtrip()
    {
        QTemporaryDir rootA;
        QTemporaryDir rootB;
        QVERIFY(rootA.isValid() && rootB.isValid());
        NoteStore storeA(rootA.path());
        QString error;
        Note note1 = makeNote(uuidString(), QStringLiteral("第一张便签"),
                              QStringLiteral("工作/项目"));
        QVERIFY2(storeA.save(note1, &error), qPrintable(error));
        createAttachment(storeA, note1, tinyPng());
        note1.contentHtml = QStringLiteral("<h1>第一张便签</h1><p>正文</p><img src=\"%1\">")
                                .arg(QUrl::fromLocalFile(note1.attachments.first()).toString());
        note1.contentJson = QStringLiteral(
            "{\"type\":\"doc\",\"content\":[{\"type\":\"image\",\"attrs\":{\"src\":"
            "\"dnote://media/%1/%2\"}}]}")
            .arg(note1.id, QFileInfo(note1.attachments.first()).fileName());
        QVERIFY2(storeA.save(note1, &error), qPrintable(error));

        Note note2 = makeNote(uuidString(), QStringLiteral("第二张便签"),
                              QStringLiteral("生活"));
        note2.inLibrary = false;
        note2.hidden = true;
        note2.dockEdge = DockEdge::Left;
        QVERIFY2(storeA.save(note2, &error), qPrintable(error));

        MemoryStore memoryA(storeA.databasePath());
        const QDateTime extractedAt = QDateTime::fromString(
            QStringLiteral("2026-12-23T09:08:07Z"), Qt::ISODateWithMs);
        MemoryItem memory;
        memory.id = uuidString();
        memory.noteId = note1.id;
        memory.kind = MemoryKind::Preference;
        memory.title = QStringLiteral("饮品偏好");
        memory.content = QStringLiteral("用户喜欢喝乌龙茶");
        memory.eventTime = QStringLiteral("2026-12-23");
        memory.keywords = QStringList{QStringLiteral("乌龙茶"), QStringLiteral("饮品")};
        memory.sourceHash = MemoryStore::contentHash(note1.plainText);
        memory.createdAt = extractedAt;
        QVERIFY2(memoryA.replaceNoteMemories(note1.id, MemoryStore::contentHash(note1.plainText),
                                             {memory}, extractedAt, kMemoryExtractorVersion,
                                             &error),
                 qPrintable(error));
        QVERIFY2(memoryA.recordFailure(note2.id, QStringLiteral("模拟失败"), extractedAt, &error),
                 qPrintable(error));

        CloudExportData data;
        QVERIFY2(CloudSnapshotStore::exportSnapshot(rootA.path(), QStringLiteral("0.6.53"), &data,
                                                    &error),
                 qPrintable(error));
        QCOMPARE(data.snapshot.notes.size(), 2);
        QCOMPARE(data.snapshot.processing.size(), 2);
        QCOMPARE(data.snapshot.memories.size(), 1);
        QCOMPARE(data.snapshot.attachments.size(), 1);
        QCOMPARE(data.blobs.size(), 1);
        QCOMPARE(data.blobs.first().size, tinyPng().size());
        QCOMPARE(data.manifestSha256, CloudSnapshotCodec::sha256Hex(data.manifestJson));
        QVERIFY(!data.snapshot.notes.first().contentHtml.contains(QUrl::fromLocalFile(
            note1.attachments.first()).toString()));

        CloudSnapshot parsed;
        QVERIFY2(CloudSnapshotCodec::parseManifest(data.manifestJson, &parsed, &error),
                 qPrintable(error));
        QHash<QString, QString> blobFiles;
        for (const CloudBlobSource &blob : data.blobs)
            blobFiles.insert(blob.sha256, blob.filePath);

        NoteStore storeB(rootB.path());
        Note existing = makeNote(uuidString(), QStringLiteral("旧本地便签"));
        QVERIFY2(storeB.save(existing, &error), qPrintable(error));
        const QString existingBackupDb = rootB.path() + QStringLiteral("/existing-marker");
        writeFile(existingBackupDb, QByteArrayLiteral("keep"));

        // Missing blob must fail before altering existing local data.
        QHash<QString, QString> missingBlobs = blobFiles;
        missingBlobs.clear();
        QString backupPath;
        QVERIFY(!CloudSnapshotStore::restoreSnapshot(rootB.path(), parsed, missingBlobs,
                                                     &backupPath, &error));
        QCOMPARE(storeB.loadAll().size(), 1);
        QCOMPARE(storeB.loadAll().first().id, existing.id);

        // Corrupted blob must fail before altering existing local data.
        QTemporaryDir corruptDir;
        QVERIFY(corruptDir.isValid());
        const QString corruptPath = corruptDir.path() + QStringLiteral("/corrupt");
        writeFile(corruptPath, QByteArrayLiteral("corrupt"));
        QHash<QString, QString> corruptBlobs;
        for (auto it = blobFiles.cbegin(); it != blobFiles.cend(); ++it)
            corruptBlobs.insert(it.key(), corruptPath);
        QVERIFY(!CloudSnapshotStore::restoreSnapshot(rootB.path(), parsed, corruptBlobs,
                                                     &backupPath, &error));
        QCOMPARE(storeB.loadAll().size(), 1);

        QVERIFY2(CloudSnapshotStore::restoreSnapshot(rootB.path(), parsed, blobFiles,
                                                     &backupPath, &error),
                 qPrintable(error));
        QVERIFY(QFileInfo(backupPath).isDir());
        QVERIFY(QFileInfo(backupPath + QStringLiteral("/dnote.db")).exists());
        {
            NoteStore backupStore(backupPath);
            const QList<Note> oldNotes = backupStore.loadAll();
            QCOMPARE(oldNotes.size(), 1);
            QCOMPARE(oldNotes.first().id, existing.id);
        }

        NoteStore restoredStore(rootB.path());
        const QList<Note> restored = restoredStore.loadAll();
        QCOMPARE(restored.size(), 2);
        bool found1 = false;
        bool found2 = false;
        for (const Note &note : restored) {
            if (note.id == note1.id) {
                found1 = true;
                QCOMPARE(note.plainText, note1.plainText);
                QCOMPARE(note.location, note1.location);
                QCOMPARE(note.color, note1.color);
                QCOMPARE(note.customColor, note1.customColor);
                QCOMPARE(note.geometry, note1.geometry);
                QCOMPARE(note.collapsedTodos, note1.collapsedTodos);
                QCOMPARE(note.attachments.size(), 1);
                QVERIFY(note.attachments.first().startsWith(rootB.path()
                                                           + QStringLiteral("/attachments/")));
                QVERIFY(QFileInfo::exists(note.attachments.first()));
                QVERIFY(note.contentHtml.contains(
                    QUrl::fromLocalFile(note.attachments.first()).toString()));
                QVERIFY(!note.contentHtml.contains(QStringLiteral("dnote-attachment://")));
                QCOMPARE(note.contentJson, note1.contentJson);
                QCOMPARE(note.createdAt.toMSecsSinceEpoch(), note1.createdAt.toMSecsSinceEpoch());
                QCOMPARE(note.updatedAt.toMSecsSinceEpoch(), note1.updatedAt.toMSecsSinceEpoch());
            } else if (note.id == note2.id) {
                found2 = true;
                QCOMPARE(note.inLibrary, false);
                QCOMPARE(note.hidden, true);
                QCOMPARE(note.dockEdge, DockEdge::Left);
                QCOMPARE(note.dockScreen, QStringLiteral("screen-1"));
                QVERIFY(note.attachments.isEmpty());
            }
        }
        QVERIFY(found1 && found2);
        QFile restoredAttachment(restoredStore.attachmentDir(note1.id)
                                 + QLatin1Char('/') + parsed.attachments.first().filename);
        QVERIFY(restoredAttachment.open(QIODevice::ReadOnly));
        QCOMPARE(restoredAttachment.readAll(), tinyPng());
        restoredAttachment.close();

        MemoryStore memoryB(restoredStore.databasePath());
        const QList<MemoryItem> restoredMemories = memoryB.loadMemories(QString(), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(restoredMemories.size(), 1);
        const MemoryItem restoredMemory = findMemory(restoredMemories, memory.id);
        QCOMPARE(restoredMemory.noteId, note1.id);
        QCOMPARE(restoredMemory.kind, MemoryKind::Preference);
        QCOMPARE(restoredMemory.title, memory.title);
        QCOMPARE(restoredMemory.content, memory.content);
        QCOMPARE(restoredMemory.keywords, memory.keywords);
        QCOMPARE(restoredMemory.sourceHash, memory.sourceHash);
        const QHash<QString, NoteProcessing> processing = memoryB.processingRows(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(processing.size(), 2);
        QCOMPARE(processing.value(note1.id).extractedHash, memory.sourceHash);
        QCOMPARE(processing.value(note1.id).extractorVersion, kMemoryExtractorVersion);
        QCOMPARE(processing.value(note2.id).lastError, QStringLiteral("模拟失败"));

        const MemoryQuery query = parseMemoryQuery(QStringLiteral("乌龙茶"), QDate::currentDate());
        const QList<MemorySearchHit> hits = memoryB.searchMemories(query, 10);
        QVERIFY(!hits.isEmpty());
        bool foundMemory = false;
        for (const MemorySearchHit &hit : hits) {
            if (hit.memory.id == memory.id) {
                foundMemory = true;
                QCOMPARE(hit.noteLocation, note1.location);
            }
        }
        QVERIFY(foundMemory);
    }

    void serviceAuthAndSyncWorkflow()
    {
        FakeCloud cloud;
        MockHttpServer server;
        server.responder = [&](const QByteArray &body) { return cloud.handle(server, body); };
        QVERIFY(server.listen());
        const QString url = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

        CloudSyncService service;
        AuthOutcome registered = waitAuth(service, [&] {
            service.registerAccount(url, QStringLiteral("Alice"), QStringLiteral("secret-pass-1"));
        });
        QVERIFY(registered.got);
        QVERIFY2(registered.ok, qPrintable(registered.error.message));
        QCOMPARE(registered.action, QStringLiteral("register"));
        QVERIFY(registered.session.isValid());
        QCOMPARE(registered.session.username, QStringLiteral("alice"));
        QVERIFY(cloud.passwords.contains(QStringLiteral("alice")));
        QCOMPARE(cloud.tokens.size(), 1);

        AuthOutcome duplicate = waitAuth(service, [&] {
            service.registerAccount(url, QStringLiteral("alice"), QStringLiteral("secret-pass-1"));
        });
        QVERIFY(duplicate.got);
        QVERIFY(!duplicate.ok);
        QCOMPARE(duplicate.error.code, QStringLiteral("username_taken"));

        AuthOutcome weak = waitAuth(service, [&] {
            service.login(url, QStringLiteral("alice"), QStringLiteral("short"));
        });
        QVERIFY(weak.got);
        QVERIFY(!weak.ok);
        QCOMPARE(weak.error.code, QStringLiteral("invalid_credentials"));

        LogoutOutcome logout = waitLogout(service, [&] {
            service.logout(registered.session.serverUrl, registered.session.token);
        });
        QVERIFY(logout.got);
        QVERIFY2(logout.ok, qPrintable(logout.error.message));
        QVERIFY(cloud.tokens.isEmpty());

        AuthOutcome loggedIn = waitAuth(service, [&] {
            service.login(url, QStringLiteral("alice"), QStringLiteral("secret-pass-1"));
        });
        QVERIFY(loggedIn.got);
        QVERIFY2(loggedIn.ok, qPrintable(loggedIn.error.message));
        QCOMPARE(loggedIn.action, QStringLiteral("login"));
        QVERIFY(loggedIn.session.isValid());

        AuthOutcome redirected = waitAuth(service, [&] {
            service.login(url, QStringLiteral("redir"), QStringLiteral("secret-pass-1"));
        });
        QVERIFY(redirected.got);
        QVERIFY(!redirected.ok);
        QCOMPARE(redirected.error.code, QStringLiteral("redirect"));

        QTemporaryDir rootA;
        QTemporaryDir rootB;
        QTemporaryDir rootC;
        QVERIFY(rootA.isValid() && rootB.isValid() && rootC.isValid());
        NoteStore storeA(rootA.path());
        QString error;
        Note note1 = makeNote(uuidString(), QStringLiteral("云同步一"));
        QVERIFY2(storeA.save(note1, &error), qPrintable(error));
        createAttachment(storeA, note1, tinyPng());
        note1.contentHtml = QStringLiteral("<p>云同步一</p><img src=\"%1\">")
                                .arg(QUrl::fromLocalFile(note1.attachments.first()).toString());
        QVERIFY2(storeA.save(note1, &error), qPrintable(error));
        MemoryStore memoryA(storeA.databasePath());
        MemoryItem memory;
        memory.id = uuidString();
        memory.noteId = note1.id;
        memory.kind = MemoryKind::Fact;
        memory.title = QStringLiteral("事实");
        memory.content = QStringLiteral("云端测试记忆");
        memory.keywords = QStringList{QStringLiteral("云端")};
        memory.sourceHash = MemoryStore::contentHash(note1.plainText);
        memory.createdAt = QDateTime::currentDateTimeUtc();
        QVERIFY2(memoryA.replaceNoteMemories(note1.id, MemoryStore::contentHash(note1.plainText),
                                             {memory}, memory.createdAt, kMemoryExtractorVersion,
                                             &error),
                 qPrintable(error));

        UploadOutcome firstUpload = waitUpload(service, [&] {
            service.uploadSnapshot(loggedIn.session.serverUrl, loggedIn.session.token,
                                   rootA.path(), 0, false);
        });
        QVERIFY(firstUpload.got);
        QVERIFY2(firstUpload.ok, qPrintable(firstUpload.error.message));
        QCOMPARE(firstUpload.result.revision, 1);
        QCOMPARE(firstUpload.result.notes, 1);
        QCOMPARE(firstUpload.result.memories, 1);
        QCOMPARE(firstUpload.result.attachments, 1);
        QVERIFY(cloud.snapshots.contains(QStringLiteral("alice")));
        QCOMPARE(cloud.blobs.value(QStringLiteral("alice")).size(), 1);

        UploadOutcome conflict = waitUpload(service, [&] {
            service.uploadSnapshot(loggedIn.session.serverUrl, loggedIn.session.token,
                                   rootA.path(), 0, false);
        });
        QVERIFY(conflict.got);
        QVERIFY(!conflict.ok);
        QCOMPARE(conflict.error.code, QStringLiteral("revision_conflict"));
        QCOMPARE(conflict.error.currentRevision, 1);

        Note note2 = makeNote(uuidString(), QStringLiteral("云同步二"),
                              QStringLiteral("文件夹"));
        note2.inLibrary = false;
        QVERIFY2(storeA.save(note2, &error), qPrintable(error));
        UploadOutcome secondUpload = waitUpload(service, [&] {
            service.uploadSnapshot(loggedIn.session.serverUrl, loggedIn.session.token,
                                   rootA.path(), 1, false);
        });
        QVERIFY(secondUpload.got);
        QVERIFY2(secondUpload.ok, qPrintable(secondUpload.error.message));
        QCOMPARE(secondUpload.result.revision, 2);
        QCOMPARE(secondUpload.result.notes, 2);

        UploadOutcome overwriteUpload = waitUpload(service, [&] {
            service.uploadSnapshot(loggedIn.session.serverUrl, loggedIn.session.token,
                                   rootA.path(), 0, true);
        });
        QVERIFY(overwriteUpload.got);
        QVERIFY2(overwriteUpload.ok, qPrintable(overwriteUpload.error.message));
        QCOMPARE(overwriteUpload.result.revision, 3);

        NoteStore warmB(rootB.path());
        warmB.loadAll(&error);
        QSignalSpy cancelSpy(&service, &CloudSyncService::cancelEnabledChanged);
        RestoreOutcome restored = waitRestore(service, [&] {
            service.restoreSnapshot(loggedIn.session.serverUrl, loggedIn.session.token,
                                    rootB.path());
        });
        QVERIFY(restored.got);
        QVERIFY2(restored.ok, qPrintable(restored.error.message));
        QVERIFY(cancelSpy.count() >= 2);
        QCOMPARE(cancelSpy.at(0).at(0).toBool(), false);
        QCOMPARE(cancelSpy.at(cancelSpy.count() - 1).at(0).toBool(), true);
        QCOMPARE(restored.result.revision, 3);
        QCOMPARE(restored.result.notes, 2);
        QCOMPARE(restored.result.attachments, 1);
        QVERIFY(QFileInfo(restored.result.backupPath).isDir());
        NoteStore storeB(rootB.path());
        const QList<Note> restoredNotes = storeB.loadAll();
        QCOMPARE(restoredNotes.size(), 2);
        bool foundAttachment = false;
        for (const Note &note : restoredNotes) {
            if (note.id == note1.id) {
                QCOMPARE(note.attachments.size(), 1);
                QVERIFY(QFileInfo::exists(note.attachments.first()));
                QVERIFY(note.contentHtml.contains(
                    QUrl::fromLocalFile(note.attachments.first()).toString()));
                foundAttachment = true;
            }
        }
        QVERIFY(foundAttachment);
        MemoryStore memoryB(storeB.databasePath());
        QCOMPARE(memoryB.loadMemories().size(), 1);

        UploadOutcome badToken = waitUpload(service, [&] {
            service.uploadSnapshot(loggedIn.session.serverUrl, QStringLiteral("bad-token"),
                                   rootA.path(), 3, false);
        });
        QVERIFY(badToken.got);
        QVERIFY(!badToken.ok);
        QCOMPARE(badToken.error.code, QStringLiteral("unauthorized"));

        AuthOutcome bob = waitAuth(service, [&] {
            service.registerAccount(url, QStringLiteral("bob"), QStringLiteral("secret-pass-2"));
        });
        QVERIFY(bob.got);
        QVERIFY2(bob.ok, qPrintable(bob.error.message));
        NoteStore warmC(rootC.path());
        warmC.loadAll(&error);
        RestoreOutcome noSnapshot = waitRestore(service, [&] {
            service.restoreSnapshot(bob.session.serverUrl, bob.session.token, rootC.path());
        });
        QVERIFY(noSnapshot.got);
        QVERIFY(!noSnapshot.ok);
        QCOMPARE(noSnapshot.error.code, QStringLiteral("no_snapshot"));

        cloud.delayedStatusMs = 1200;
        QElapsedTimer elapsed;
        elapsed.start();
        UploadOutcome cancelled = waitUpload(service, [&] {
            service.uploadSnapshot(loggedIn.session.serverUrl, loggedIn.session.token,
                                   rootA.path(), 3, false);
            QTimer::singleShot(120, &service, [&] { service.cancel(); });
        });
        QVERIFY(cancelled.got);
        QVERIFY(!cancelled.ok);
        QCOMPARE(cancelled.error.code, QStringLiteral("cancelled"));
        QVERIFY(elapsed.elapsed() < 900);
        cloud.delayedStatusMs = 0;
    }

    void serviceReportsNetworkFailure()
    {
        CloudSyncService service;
        AuthOutcome outcome = waitAuth(service, [&] {
            service.login(QStringLiteral("http://127.0.0.1:1"), QStringLiteral("alice"),
                          QStringLiteral("secret-pass-1"));
        });
        QVERIFY(outcome.got);
        QVERIFY(!outcome.ok);
        QCOMPARE(outcome.error.code, QStringLiteral("network"));
    }

    void exportConfiguredStore()
    {
        const QString root = qEnvironmentVariable("DNOTE_EXPORT_STORE");
        if (root.isEmpty())
            QSKIP("DNOTE_EXPORT_STORE 未设置，跳过真实数据只读导出检查");
        QElapsedTimer elapsed;
        elapsed.start();
        CloudExportData data;
        QString error;
        QVERIFY2(CloudSnapshotStore::exportSnapshot(root, QStringLiteral("export-check"), &data,
                                                    &error),
                 qPrintable(error));
        CloudSnapshot snapshot;
        QVERIFY2(CloudSnapshotCodec::parseManifest(data.manifestJson, &snapshot, &error),
                 qPrintable(error));
        qInfo() << "exported notes" << snapshot.notes.size() << "memories"
                << snapshot.memories.size() << "attachments" << snapshot.attachments.size()
                << "blobs" << data.blobs.size() << "manifestBytes" << data.manifestJson.size()
                << "elapsedMs" << elapsed.elapsed();
        QVERIFY(!snapshot.notes.isEmpty());
        QCOMPARE(snapshot.attachments.size(), data.snapshot.attachments.size());
        QVERIFY(data.manifestJson.size() < CloudMaxSnapshotBytes);
    }

    void liveServerEndToEnd()
    {
        const QString serverUrl = qEnvironmentVariable("DNOTE_LIVE_SERVER");
        if (serverUrl.isEmpty())
            QSKIP("DNOTE_LIVE_SERVER 未设置，跳过真实 NoteServer 端到端测试");
        QTemporaryDir rootA;
        QTemporaryDir rootB;
        QVERIFY(rootA.isValid() && rootB.isValid());
        NoteStore storeA(rootA.path());
        QString error;
        Note note = makeNote(uuidString(), QStringLiteral("真实服务端到端测试"));
        QVERIFY2(storeA.save(note, &error), qPrintable(error));
        createAttachment(storeA, note, tinyPng());
        note.contentHtml = QStringLiteral("<p>真实服务端端到端</p><img src=\"%1\">")
                                .arg(QUrl::fromLocalFile(note.attachments.first()).toString());
        QVERIFY2(storeA.save(note, &error), qPrintable(error));
        MemoryStore memoryA(storeA.databasePath());
        MemoryItem memory;
        memory.id = uuidString();
        memory.noteId = note.id;
        memory.kind = MemoryKind::Preference;
        memory.title = QStringLiteral("端到端记忆");
        memory.content = QStringLiteral("真实服务端记忆内容");
        memory.keywords = QStringList{QStringLiteral("端到端")};
        memory.sourceHash = MemoryStore::contentHash(note.plainText);
        memory.createdAt = QDateTime::currentDateTimeUtc();
        QVERIFY2(memoryA.replaceNoteMemories(note.id, memory.sourceHash, {memory},
                                             memory.createdAt, kMemoryExtractorVersion, &error),
                 qPrintable(error));

        const QString username = QStringLiteral("dnote_e2e_%1")
                                     .arg(QDateTime::currentMSecsSinceEpoch());
        const QString password = QStringLiteral("dnote-e2e-pass-2026");
        CloudSyncService service;
        AuthOutcome registered = waitAuth(service, [&] {
            service.registerAccount(serverUrl, username, password);
        }, 15000);
        QVERIFY(registered.got);
        QVERIFY2(registered.ok, qPrintable(registered.error.message));
        QVERIFY(registered.session.isValid());

        UploadOutcome uploaded = waitUpload(service, [&] {
            service.uploadSnapshot(registered.session.serverUrl, registered.session.token,
                                   rootA.path(), 0, false);
        }, 30000);
        QVERIFY(uploaded.got);
        QVERIFY2(uploaded.ok, qPrintable(uploaded.error.message));
        QCOMPARE(uploaded.result.revision, 1);
        QCOMPARE(uploaded.result.notes, 1);
        QCOMPARE(uploaded.result.memories, 1);
        QCOMPARE(uploaded.result.attachments, 1);

        UploadOutcome conflict = waitUpload(service, [&] {
            service.uploadSnapshot(registered.session.serverUrl, registered.session.token,
                                   rootA.path(), 0, false);
        }, 30000);
        QVERIFY(conflict.got);
        QVERIFY(!conflict.ok);
        QCOMPARE(conflict.error.code, QStringLiteral("revision_conflict"));
        QCOMPARE(conflict.error.currentRevision, 1);

        NoteStore warmB(rootB.path());
        warmB.loadAll(&error);
        RestoreOutcome restored = waitRestore(service, [&] {
            service.restoreSnapshot(registered.session.serverUrl, registered.session.token,
                                    rootB.path());
        }, 30000);
        QVERIFY(restored.got);
        QVERIFY2(restored.ok, qPrintable(restored.error.message));
        QCOMPARE(restored.result.revision, 1);
        QCOMPARE(restored.result.notes, 1);
        QCOMPARE(restored.result.memories, 1);
        QCOMPARE(restored.result.attachments, 1);
        NoteStore storeB(rootB.path());
        const QList<Note> restoredNotes = storeB.loadAll();
        QCOMPARE(restoredNotes.size(), 1);
        QCOMPARE(restoredNotes.first().id, note.id);
        QCOMPARE(restoredNotes.first().plainText, note.plainText);
        QCOMPARE(restoredNotes.first().attachments.size(), 1);
        QVERIFY(QFileInfo::exists(restoredNotes.first().attachments.first()));
        QVERIFY(restoredNotes.first().contentHtml.contains(
            QUrl::fromLocalFile(restoredNotes.first().attachments.first()).toString()));
        MemoryStore memoryB(storeB.databasePath());
        QCOMPARE(memoryB.loadMemories().size(), 1);

        LogoutOutcome loggedOut = waitLogout(service, [&] {
            service.logout(registered.session.serverUrl, registered.session.token);
        }, 15000);
        QVERIFY(loggedOut.got);
        QVERIFY2(loggedOut.ok, qPrintable(loggedOut.error.message));

        UploadOutcome revoked = waitUpload(service, [&] {
            service.uploadSnapshot(registered.session.serverUrl, registered.session.token,
                                   rootA.path(), 1, false);
        }, 15000);
        QVERIFY(revoked.got);
        QVERIFY(!revoked.ok);
        QCOMPARE(revoked.error.code, QStringLiteral("unauthorized"));
    }
};

QTEST_GUILESS_MAIN(TestCloud)
#include "tst_cloud.moc"
