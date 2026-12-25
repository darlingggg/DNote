#include "sync/CloudSnapshotStore.h"

#include "model/MemoryFtsSchema.h"
#include "memory/MemoryQuery.h"
#include "memory/MemoryStore.h"
#include "model/NoteStore.h"
#include "model/SqliteConnection.h"
#include "sync/CloudSnapshotCodec.h"
#include "util/Paths.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <functional>

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

bool execSql(QSqlDatabase &db, const QString &sql, QString *error)
{
    QSqlQuery query(db);
    if (!query.exec(sql)) {
        setError(error, QStringLiteral("数据库操作失败：%1").arg(query.lastError().text()));
        return false;
    }
    return true;
}

QString compactArrayJson(const QJsonArray &array)
{
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

QString isoDate(const QDateTime &dateTime)
{
    return dateTime.isValid() ? dateTime.toString(Qt::ISODate) : QStringLiteral("");
}

bool cancellationRequested(const std::shared_ptr<std::atomic_bool> &cancel)
{
    return cancel && cancel->load();
}

bool openExistingDatabase(const NoteStore &store, QString *error)
{
    QString loadError;
    const QList<Note> loaded = store.loadAll(&loadError);
    if (loadError.isEmpty())
        return true;
    // Backward-compatible warning about a pending legacy JSON backup must not
    // block snapshot export or restore; verify the database is still readable.
    SqliteConnection connection(store.databasePath(), error);
    if (!connection.isOpen())
        return false;
    QSqlQuery countQuery(connection.db());
    if (!countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM notes")) || !countQuery.next()) {
        setError(error, QStringLiteral("本地数据库无法读取：%1").arg(countQuery.lastError().text()));
        return false;
    }
    if (countQuery.value(0).toInt() != loaded.size()) {
        setError(error, loadError);
        return false;
    }
    return true;
}

bool readFileBytes(const QString &path, QByteArray *bytes, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("无法读取附件 %1：%2").arg(path, file.errorString()));
        return false;
    }
    *bytes = file.readAll();
    if (file.error() != QFile::NoError) {
        setError(error, QStringLiteral("读取附件失败 %1：%2").arg(path, file.errorString()));
        return false;
    }
    return true;
}

bool writePrivateFile(const QString &path, const QByteArray &bytes, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setError(error, QStringLiteral("无法写入文件 %1：%2").arg(path, file.errorString()));
        return false;
    }
    if (file.write(bytes) != bytes.size() || !file.flush()) {
        setError(error, QStringLiteral("写入文件失败：%1").arg(path));
        return false;
    }
    file.close();
#ifndef Q_OS_WIN
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    return true;
}

bool pathIsInside(const QString &directory, const QString &filePath)
{
    const QString dirCanonical = CloudSnapshotCodec::pathKey(directory);
    const QString fileCanonical = CloudSnapshotCodec::pathKey(filePath);
    if (dirCanonical.isEmpty() || fileCanonical.isEmpty())
        return false;
    return QFileInfo(fileCanonical).absolutePath() == dirCanonical;
}

bool insertNoteRow(QSqlDatabase &db, const Note &note, QString *error)
{
    const QJsonObject object = note.toJson();
    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "INSERT INTO notes ("
        "id, color, custom_color, font_family, font_point_size, layout_version, "
        "pinned, hidden, in_library, dock_edge, dock_screen, x, y, width, height, "
        "created_at, updated_at, reminder_at, reminder_fired, content_html, plain_text, "
        "attachments_json, collapsed_todos_json, opacity, location, content_json) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(object.value(QStringLiteral("id")).toString());
    query.addBindValue(object.value(QStringLiteral("color")).toInt());
    query.addBindValue(object.value(QStringLiteral("customColor")).toString());
    query.addBindValue(object.value(QStringLiteral("fontFamily")).toString());
    query.addBindValue(object.value(QStringLiteral("fontPointSize")).toInt());
    query.addBindValue(object.value(QStringLiteral("layoutVersion")).toInt());
    query.addBindValue(object.value(QStringLiteral("pinned")).toBool() ? 1 : 0);
    query.addBindValue(object.value(QStringLiteral("hidden")).toBool() ? 1 : 0);
    query.addBindValue(object.value(QStringLiteral("inLibrary")).toBool() ? 1 : 0);
    query.addBindValue(object.value(QStringLiteral("dockEdge")).toString());
    query.addBindValue(object.value(QStringLiteral("dockScreen")).toString());
    query.addBindValue(object.value(QStringLiteral("x")).toInt());
    query.addBindValue(object.value(QStringLiteral("y")).toInt());
    query.addBindValue(object.value(QStringLiteral("width")).toInt());
    query.addBindValue(object.value(QStringLiteral("height")).toInt());
    query.addBindValue(object.value(QStringLiteral("createdAt")).toString());
    query.addBindValue(object.value(QStringLiteral("updatedAt")).toString());
    query.addBindValue(object.value(QStringLiteral("reminderAt")).toString());
    query.addBindValue(object.value(QStringLiteral("reminderFired")).toBool() ? 1 : 0);
    query.addBindValue(object.value(QStringLiteral("contentHtml")).toString());
    query.addBindValue(object.value(QStringLiteral("plainText")).toString());
    query.addBindValue(compactArrayJson(object.value(QStringLiteral("attachments")).toArray()));
    query.addBindValue(compactArrayJson(object.value(QStringLiteral("collapsedTodos")).toArray()));
    query.addBindValue(object.value(QStringLiteral("opacity")).toDouble());
    query.addBindValue(object.value(QStringLiteral("location")).toString());
    query.addBindValue(object.value(QStringLiteral("contentJson")).toString());
    if (!query.exec()) {
        setError(error, QStringLiteral("写入便签失败：%1").arg(query.lastError().text()));
        return false;
    }
    return true;
}

bool insertFtsRow(QSqlQuery &insert, const MemoryItem &item, const QString &location)
{
    QString keywordsText = item.keywords.join(QLatin1Char(' '));
    if (!location.trimmed().isEmpty())
        keywordsText += QLatin1Char(' ') + location.trimmed();
    insert.bindValue(0, item.id);
    insert.bindValue(1, item.noteId);
    insert.bindValue(2, memoryIndexTokenText(item.title));
    insert.bindValue(3, memoryIndexTokenText(item.content));
    insert.bindValue(4, memoryIndexTokenText(keywordsText));
    return insert.exec();
}

QString uniqueBackupDir(const QString &rootPath)
{
    const QString backupRoot = rootPath + QStringLiteral("/backup");
    if (!Paths::ensureDir(backupRoot))
        return QString();
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString target = backupRoot + QStringLiteral("/cloud-restore-") + stamp;
    int suffix = 1;
    while (QFileInfo::exists(target))
        target = backupRoot + QStringLiteral("/cloud-restore-") + stamp + QStringLiteral("-")
            + QString::number(++suffix);
    return target;
}

} // namespace

bool CloudSnapshotStore::exportSnapshot(const QString &rootPath, const QString &dnoteVersion,
                                        CloudExportData *data, QString *error,
                                        const std::shared_ptr<std::atomic_bool> &cancel)
{
    setError(error, QString());
    if (cancellationRequested(cancel)) {
        setError(error, QStringLiteral("操作已取消"));
        return false;
    }
    if (!data) {
        setError(error, QStringLiteral("导出结果指针为空"));
        return false;
    }
    NoteStore store(rootPath);
    QString loadError;
    const QList<Note> notes = store.loadAll(&loadError);
    if (!loadError.isEmpty()) {
        // loadAll may carry only a legacy backup warning; verify rows are readable.
        QString verifyError;
        SqliteConnection countConnection(store.databasePath(), &verifyError);
        if (!countConnection.isOpen()) {
            setError(error, verifyError);
            return false;
        }
        QSqlQuery countQuery(countConnection.db());
        if (!countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM notes")) || !countQuery.next()
            || countQuery.value(0).toInt() != notes.size()) {
            setError(error, loadError);
            return false;
        }
    }

    MemoryStore memoryStore(store.databasePath());
    QString memoryError;
    const QHash<QString, NoteProcessing> processingRows = memoryStore.processingRows(&memoryError);
    if (!memoryError.isEmpty()) {
        setError(error, memoryError);
        return false;
    }
    memoryError.clear();
    const QList<MemoryItem> memories = memoryStore.loadMemories(QString(), &memoryError);
    if (!memoryError.isEmpty()) {
        setError(error, memoryError);
        return false;
    }

    CloudSnapshot snapshot;
    snapshot.formatVersion = 1;
    snapshot.dnoteVersion = dnoteVersion;
    snapshot.exportedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    QList<CloudAttachment> attachments;
    QHash<QString, CloudBlobSource> blobBySha;
    QSet<QString> seenShas;

    for (const Note &original : notes) {
        if (cancellationRequested(cancel)) {
            setError(error, QStringLiteral("操作已取消"));
            return false;
        }
        if (!CloudSnapshotCodec::isValidUuid(original.id)) {
            setError(error, QStringLiteral("本地便签 ID 无效：%1").arg(original.id));
            return false;
        }
        const QString directory = store.attachmentDir(original.id);
        QHash<QString, QString> canonicalToFilename;
        QSet<QString> filenames;
        QStringList portableAttachments;
        for (const QString &path : original.attachments) {
            if (cancellationRequested(cancel)) {
                setError(error, QStringLiteral("操作已取消"));
                return false;
            }
            const QFileInfo info(path);
            if (!info.exists() || !info.isFile()) {
                setError(error, QStringLiteral("附件文件不存在：%1").arg(path));
                return false;
            }
            if (!pathIsInside(directory, info.absoluteFilePath())) {
                setError(error, QStringLiteral("附件不属于该便签：%1").arg(path));
                return false;
            }
            const QString filename = info.fileName();
            if (!CloudSnapshotCodec::isSafeFilename(filename)) {
                setError(error, QStringLiteral("附件文件名无效：%1").arg(filename));
                return false;
            }
            if (filenames.contains(filename))
                continue;
            if (info.size() > CloudMaxAttachmentBytes) {
                setError(error, QStringLiteral("附件超过大小上限：%1").arg(filename));
                return false;
            }
            QByteArray bytes;
            if (!readFileBytes(info.absoluteFilePath(), &bytes, error))
                return false;
            if (bytes.size() != info.size()) {
                setError(error, QStringLiteral("附件读取不完整：%1").arg(filename));
                return false;
            }
            const QString sha = CloudSnapshotCodec::sha256Hex(bytes);
            if (seenShas.contains(sha)) {
                const auto existing = blobBySha.constFind(sha);
                if (existing != blobBySha.constEnd() && existing->size != info.size()) {
                    setError(error, QStringLiteral("附件哈希大小不一致：%1").arg(filename));
                    return false;
                }
            } else {
                seenShas.insert(sha);
                CloudBlobSource blob;
                blob.sha256 = sha;
                blob.size = info.size();
                blob.filePath = info.absoluteFilePath();
                blobBySha.insert(sha, blob);
            }
            CloudAttachment attachment;
            attachment.noteId = original.id;
            attachment.filename = filename;
            attachment.sha256 = sha;
            attachment.size = info.size();
            attachments.append(attachment);
            canonicalToFilename.insert(CloudSnapshotCodec::pathKey(info.absoluteFilePath()),
                                       filename);
            filenames.insert(filename);
            portableAttachments.append(filename);
        }

        QString portableHtml;
        QString htmlError;
        if (!CloudSnapshotCodec::portableHtml(original.contentHtml, original.id,
                                              canonicalToFilename, &portableHtml, &htmlError)) {
            setError(error, htmlError);
            return false;
        }
        Note portable = original;
        portable.attachments = portableAttachments;
        portable.contentHtml = portableHtml;
        snapshot.notes.append(portable);
    }

    std::sort(attachments.begin(), attachments.end(),
              [](const CloudAttachment &a, const CloudAttachment &b) {
                  const QString left = a.noteId.toLower() + QLatin1Char('\n') + a.filename;
                  const QString right = b.noteId.toLower() + QLatin1Char('\n') + b.filename;
                  return left < right;
              });
    snapshot.attachments = attachments;

    QList<NoteProcessing> processing;
    for (auto it = processingRows.cbegin(); it != processingRows.cend(); ++it)
        processing.append(it.value());
    std::sort(processing.begin(), processing.end(),
              [](const NoteProcessing &a, const NoteProcessing &b) {
                  return a.noteId.toLower() < b.noteId.toLower();
              });
    snapshot.processing = processing;
    snapshot.memories = memories;

    QString serializeError;
    if (cancellationRequested(cancel)) {
        setError(error, QStringLiteral("操作已取消"));
        return false;
    }
    data->manifestJson = CloudSnapshotCodec::serializeManifest(snapshot, &serializeError);
    if (!serializeError.isEmpty() || data->manifestJson.isEmpty()) {
        setError(error, serializeError.isEmpty() ? QStringLiteral("快照序列化失败") : serializeError);
        return false;
    }
    data->manifestSha256 = CloudSnapshotCodec::sha256Hex(data->manifestJson);
    data->snapshot = snapshot;
    data->blobs.clear();
    for (const CloudBlobSource &blob : blobBySha) {
        data->blobs.append(blob);
    }
    std::sort(data->blobs.begin(), data->blobs.end(),
              [](const CloudBlobSource &a, const CloudBlobSource &b) {
                  return a.sha256 < b.sha256;
              });
    return true;
}

bool CloudSnapshotStore::restoreSnapshot(const QString &rootPath,
                                         const CloudSnapshot &portable,
                                         const QHash<QString, QString> &blobFiles,
                                         QString *backupPath, QString *error,
                                         const std::shared_ptr<std::atomic_bool> &cancel)
{
    setError(error, QString());
    if (backupPath)
        backupPath->clear();
    if (cancellationRequested(cancel)) {
        setError(error, QStringLiteral("操作已取消"));
        return false;
    }
    if (portable.formatVersion != 1) {
        setError(error, QStringLiteral("不支持的快照格式版本"));
        return false;
    }
    NoteStore store(rootPath);
    QString dbError;
    if (!openExistingDatabase(store, &dbError)) {
        setError(error, dbError);
        return false;
    }

    // Map manifest attachments and make sure every filename is covered exactly.
    QHash<QString, CloudAttachment> attachmentByKey;
    QHash<QString, QSet<QString>> manifestFilenamesByNote;
    QHash<QString, qint64> shaSizes;
    for (const CloudAttachment &rawAttachment : portable.attachments) {
        if (cancellationRequested(cancel)) {
            setError(error, QStringLiteral("操作已取消"));
            return false;
        }
        const CloudAttachment attachment = [&]() {
            CloudAttachment copy = rawAttachment;
            copy.noteId = rawAttachment.noteId.toLower();
            return copy;
        }();
        if (!CloudSnapshotCodec::isValidUuid(attachment.noteId)
            || !CloudSnapshotCodec::isSafeFilename(attachment.filename)
            || !CloudSnapshotCodec::isValidSha256(attachment.sha256) || attachment.size < 0
            || attachment.size > CloudMaxAttachmentBytes) {
            setError(error, QStringLiteral("附件条目无效"));
            return false;
        }
        const QString key = attachment.noteId + QLatin1Char('\n') + attachment.filename;
        if (attachmentByKey.contains(key)) {
            setError(error, QStringLiteral("附件条目重复：%1").arg(attachment.filename));
            return false;
        }
        attachmentByKey.insert(key, attachment);
        manifestFilenamesByNote[attachment.noteId].insert(attachment.filename);
        if (shaSizes.contains(attachment.sha256)) {
            if (shaSizes.value(attachment.sha256) != attachment.size) {
                setError(error, QStringLiteral("相同哈希附件大小不一致"));
                return false;
            }
        } else {
            shaSizes.insert(attachment.sha256, attachment.size);
        }
    }

    QList<Note> localNotes;
    QHash<QString, QString> locations;
    QSet<QString> seenNoteIds;
    for (const Note &portableNote : portable.notes) {
        if (cancellationRequested(cancel)) {
            setError(error, QStringLiteral("操作已取消"));
            return false;
        }
        if (!CloudSnapshotCodec::isValidUuid(portableNote.id)) {
            setError(error, QStringLiteral("快照包含无效便签 ID"));
            return false;
        }
        const QString noteKey = portableNote.id.toLower();
        if (seenNoteIds.contains(noteKey)) {
            setError(error, QStringLiteral("快照包含重复便签"));
            return false;
        }
        seenNoteIds.insert(noteKey);
        locations.insert(noteKey, portableNote.location);
        const QString directory = store.attachmentDir(noteKey);
        if (directory.isEmpty()) {
            setError(error, QStringLiteral("无法确定附件目录"));
            return false;
        }
        QHash<QString, QString> filenameToPath;
        QStringList localAttachments;
        QSet<QString> noteFiles;
        for (const QString &filename : portableNote.attachments) {
            if (!CloudSnapshotCodec::isSafeFilename(filename)
                || !attachmentByKey.contains(noteKey + QLatin1Char('\n') + filename)) {
                setError(error, QStringLiteral("快照附件条目缺失：%1").arg(filename));
                return false;
            }
            if (noteFiles.contains(filename)) {
                setError(error, QStringLiteral("便签包含重复附件：%1").arg(filename));
                return false;
            }
            noteFiles.insert(filename);
            const QString localPath = directory + QLatin1Char('/') + filename;
            filenameToPath.insert(filename, localPath);
            localAttachments.append(localPath);
        }
        if (noteFiles != manifestFilenamesByNote.value(noteKey)) {
            setError(error, QStringLiteral("快照包含未列出的附件"));
            return false;
        }
        QString localHtml;
        QString htmlError;
        if (!CloudSnapshotCodec::restoreHtml(portableNote.contentHtml, noteKey,
                                            filenameToPath, &localHtml, &htmlError)) {
            setError(error, htmlError);
            return false;
        }
        Note note = portableNote;
        note.id = noteKey;
        note.attachments = localAttachments;
        note.contentHtml = localHtml;
        localNotes.append(note);
    }
    for (const CloudAttachment &attachment : portable.attachments) {
        if (!seenNoteIds.contains(attachment.noteId.toLower())) {
            setError(error, QStringLiteral("附件引用了不存在的便签"));
            return false;
        }
    }

    QSet<QString> processingNoteIds;
    for (const NoteProcessing &entry : portable.processing) {
        if (cancellationRequested(cancel)) {
            setError(error, QStringLiteral("操作已取消"));
            return false;
        }
        const QString noteKey = entry.noteId.toLower();
        if (!CloudSnapshotCodec::isValidUuid(noteKey) || !seenNoteIds.contains(noteKey)
            || processingNoteIds.contains(noteKey)) {
            setError(error, QStringLiteral("记忆状态引用了无效或重复的便签"));
            return false;
        }
        processingNoteIds.insert(noteKey);
    }
    QSet<QString> memoryIds;
    for (const MemoryItem &item : portable.memories) {
        if (cancellationRequested(cancel)) {
            setError(error, QStringLiteral("操作已取消"));
            return false;
        }
        const QString memoryKey = item.id.toLower();
        const QString noteKey = item.noteId.toLower();
        if (!CloudSnapshotCodec::isValidUuid(item.id) || memoryKey.isEmpty()
            || memoryIds.contains(memoryKey) || !CloudSnapshotCodec::isValidUuid(noteKey)
            || !seenNoteIds.contains(noteKey)) {
            setError(error, QStringLiteral("记忆条目引用了无效便签或包含重复 ID"));
            return false;
        }
        memoryIds.insert(memoryKey);
    }

    // Stage attachments outside the live attachments directory, verifying
    // every blob hash and size before touching existing data.
    const QString staging = rootPath + QStringLiteral("/attachments.cloud-new-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!Paths::ensureDir(staging)) {
        setError(error, QStringLiteral("无法创建附件暂存目录"));
        return false;
    }
    auto cleanupStaging = [&staging]() {
        QDir dir(staging);
        if (dir.exists())
            dir.removeRecursively();
    };

    for (const CloudAttachment &attachment : portable.attachments) {
        if (cancellationRequested(cancel)) {
            setError(error, QStringLiteral("操作已取消"));
            cleanupStaging();
            return false;
        }
        const QString source = blobFiles.value(attachment.sha256);
        if (source.isEmpty() || !QFileInfo::exists(source)) {
            setError(error, QStringLiteral("缺少附件数据：%1").arg(attachment.filename));
            cleanupStaging();
            return false;
        }
        QByteArray bytes;
        QString readError;
        if (!readFileBytes(source, &bytes, &readError)) {
            setError(error, readError);
            cleanupStaging();
            return false;
        }
        if (bytes.size() != attachment.size
            || CloudSnapshotCodec::sha256Hex(bytes) != attachment.sha256) {
            setError(error, QStringLiteral("附件校验失败：%1").arg(attachment.filename));
            cleanupStaging();
            return false;
        }
        const QString noteDir = staging + QLatin1Char('/') + attachment.noteId.toLower();
        if (!Paths::ensureDir(noteDir)) {
            setError(error, QStringLiteral("无法创建附件目录"));
            cleanupStaging();
            return false;
        }
        const QString target = noteDir + QLatin1Char('/') + attachment.filename;
        QString writeError;
        if (!writePrivateFile(target, bytes, &writeError)) {
            setError(error, writeError);
            cleanupStaging();
            return false;
        }
    }

    const QString backupDir = uniqueBackupDir(rootPath);
    if (backupDir.isEmpty()) {
        cleanupStaging();
        setError(error, QStringLiteral("无法创建还原备份目录"));
        return false;
    }
    if (cancellationRequested(cancel)) {
        cleanupStaging();
        setError(error, QStringLiteral("操作已取消"));
        return false;
    }
    if (!Paths::ensureDir(backupDir)) {
        cleanupStaging();
        setError(error, QStringLiteral("无法创建还原备份目录"));
        return false;
    }
    {
        QString backupError;
        SqliteConnection backupConnection(store.databasePath(), &backupError);
        if (!backupConnection.isOpen()) {
            cleanupStaging();
            setError(error, backupError);
            return false;
        }
        const QString backupDb = backupDir + QStringLiteral("/dnote.db");
        QString escaped = backupDb;
        escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
        QSqlQuery vacuum(backupConnection.db());
        if (!vacuum.exec(QStringLiteral("VACUUM INTO '%1'").arg(escaped))) {
            cleanupStaging();
            setError(error, QStringLiteral("备份本地数据库失败：%1")
                               .arg(vacuum.lastError().text()));
            return false;
        }
    }

    if (cancellationRequested(cancel)) {
        cleanupStaging();
        setError(error, QStringLiteral("操作已取消"));
        return false;
    }

    QString txError;
    {
        SqliteConnection connection(store.databasePath(), &txError);
        if (!connection.isOpen()) {
            cleanupStaging();
            setError(error, txError);
            return false;
        }
        QSqlDatabase &db = connection.db();
        if (!db.transaction()) {
            cleanupStaging();
            setError(error, QStringLiteral("无法开始数据库还原事务：%1")
                               .arg(db.lastError().text()));
            return false;
        }
        auto rollback = [&db]() {
            db.rollback();
        };
        if (!execSql(db, QStringLiteral("DROP TRIGGER IF EXISTS memories_fts_delete"), &txError)
            || !execSql(db, QStringLiteral("DROP TABLE IF EXISTS memories_fts"), &txError)
            || !execSql(db, QStringLiteral("DELETE FROM memories"), &txError)
            || !execSql(db, QStringLiteral("DELETE FROM note_processing"), &txError)
            || !execSql(db, QStringLiteral("DELETE FROM notes"), &txError)) {
            rollback();
            cleanupStaging();
            setError(error, txError);
            return false;
        }
        for (const QString &ddl : memoryFtsSchemaStatements()) {
            if (!execSql(db, ddl, &txError)) {
                rollback();
                cleanupStaging();
                setError(error, txError);
                return false;
            }
        }
        for (const Note &note : localNotes) {
            if (cancellationRequested(cancel)) {
                rollback();
                cleanupStaging();
                setError(error, QStringLiteral("操作已取消"));
                return false;
            }
            if (!insertNoteRow(db, note, &txError)) {
                rollback();
                cleanupStaging();
                setError(error, txError);
                return false;
            }
        }
        for (const NoteProcessing &entry : portable.processing) {
            if (cancellationRequested(cancel)) {
                rollback();
                cleanupStaging();
                setError(error, QStringLiteral("操作已取消"));
                return false;
            }
            QSqlQuery query(db);
            query.prepare(QStringLiteral(
                "INSERT INTO note_processing (note_id, extracted_hash, extracted_at, "
                "extractor_version, last_error, last_attempt_at) "
                "VALUES (?, ?, ?, ?, ?, ?)"));
            query.addBindValue(entry.noteId.toLower());
            query.addBindValue(entry.extractedHash);
            query.addBindValue(isoDate(entry.extractedAt));
            query.addBindValue(entry.extractorVersion);
            query.addBindValue(entry.lastError);
            query.addBindValue(isoDate(entry.lastAttemptAt));
            if (!query.exec()) {
                rollback();
                cleanupStaging();
                setError(error, QStringLiteral("写入记忆状态失败：%1")
                                   .arg(query.lastError().text()));
                return false;
            }
        }
        QHash<QString, QString> locations;
        for (const Note &note : localNotes)
            locations.insert(note.id, note.location);
        QSqlQuery insertMemory(db);
        insertMemory.prepare(QStringLiteral(
            "INSERT INTO memories (id, note_id, kind, title, content, event_time, "
            "keywords_json, source_hash, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));
        QSqlQuery insertFts(db);
        insertFts.prepare(QStringLiteral(
            "INSERT INTO memories_fts (memory_id, note_id, title_tokens, content_tokens, "
            "keywords_tokens) VALUES (?, ?, ?, ?, ?)"));
        for (const MemoryItem &rawItem : portable.memories) {
            if (cancellationRequested(cancel)) {
                rollback();
                cleanupStaging();
                setError(error, QStringLiteral("操作已取消"));
                return false;
            }
            MemoryItem item = rawItem;
            item.noteId = rawItem.noteId.toLower();
            QJsonArray keywords;
            for (const QString &keyword : item.keywords)
                keywords.append(keyword);
            insertMemory.bindValue(0, item.id);
            insertMemory.bindValue(1, item.noteId);
            insertMemory.bindValue(2, memoryKindToKey(item.kind));
            insertMemory.bindValue(3, item.title.isNull() ? QString() : item.title);
            insertMemory.bindValue(4, item.content.isNull() ? QString() : item.content);
            insertMemory.bindValue(5, item.eventTime.isNull() ? QString() : item.eventTime);
            insertMemory.bindValue(6, compactArrayJson(keywords));
            insertMemory.bindValue(7, item.sourceHash.isNull() ? QString() : item.sourceHash);
            insertMemory.bindValue(8, isoDate(item.createdAt));
            if (!insertMemory.exec()) {
                rollback();
                cleanupStaging();
                setError(error, QStringLiteral("写入记忆失败：%1")
                                   .arg(insertMemory.lastError().text()));
                return false;
            }
            insertMemory.finish();
            if (!insertFtsRow(insertFts, item, locations.value(item.noteId))) {
                rollback();
                cleanupStaging();
                setError(error, QStringLiteral("写入记忆索引失败：%1")
                                   .arg(insertFts.lastError().text()));
                return false;
            }
            insertFts.finish();
        }
        QSqlQuery meta(db);
        meta.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO store_meta (key, value) VALUES (?, ?)"));
        meta.addBindValue(QStringLiteral("memory_fts_version"));
        meta.addBindValue(QString::fromLatin1(kMemoryFtsVersion));
        if (!meta.exec()) {
            rollback();
            cleanupStaging();
            setError(error, QStringLiteral("更新记忆索引版本失败：%1")
                               .arg(meta.lastError().text()));
            return false;
        }

        const QString attachmentsDir = store.attachmentsRoot();
        const QString oldBackupDir = backupDir + QStringLiteral("/attachments");
        const bool hadAttachments = QDir(attachmentsDir).exists();
        bool movedOld = false;
        auto restoreOldAttachments = [&]() {
            if (!movedOld)
                return;
            if (QDir(attachmentsDir).exists()) {
                const QString unexpected = backupDir + QStringLiteral("/attachments-unexpected-")
                    + QUuid::createUuid().toString(QUuid::WithoutBraces);
                QDir().rename(attachmentsDir, unexpected);
            }
            QDir().rename(oldBackupDir, attachmentsDir);
        };
        if (hadAttachments) {
            if (!QDir().rename(attachmentsDir, oldBackupDir)) {
                rollback();
                cleanupStaging();
                setError(error, QStringLiteral("无法备份原有附件目录"));
                return false;
            }
            movedOld = true;
        }
        if (QDir(attachmentsDir).exists()) {
            restoreOldAttachments();
            rollback();
            cleanupStaging();
            setError(error, QStringLiteral("附件目录被意外重建，已放弃还原"));
            return false;
        }
        if (!QDir().rename(staging, attachmentsDir)) {
            restoreOldAttachments();
            rollback();
            cleanupStaging();
            setError(error, QStringLiteral("无法启用还原后的附件目录"));
            return false;
        }
        if (cancellationRequested(cancel)) {
            QDir().rename(attachmentsDir, staging);
            restoreOldAttachments();
            rollback();
            cleanupStaging();
            setError(error, QStringLiteral("操作已取消"));
            return false;
        }
        if (!db.commit()) {
            QDir().rename(attachmentsDir, staging);
            restoreOldAttachments();
            db.rollback();
            cleanupStaging();
            setError(error, QStringLiteral("提交还原事务失败：%1").arg(db.lastError().text()));
            return false;
        }
        if (backupPath)
            *backupPath = backupDir;
    }
    return true;
}
