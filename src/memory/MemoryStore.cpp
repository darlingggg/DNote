#include "memory/MemoryStore.h"

#include "model/SqliteConnection.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include <memory>

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

QString isoDateTime(const QDateTime &dateTime)
{
    return dateTime.isValid() ? dateTime.toString(Qt::ISODate) : QStringLiteral("");
}

QDateTime parseDateTime(const QString &value)
{
    if (value.isEmpty())
        return QDateTime();
    return QDateTime::fromString(value, Qt::ISODate);
}

QString keywordsJson(const QStringList &keywords)
{
    QJsonArray array;
    for (const QString &keyword : keywords)
        array.append(keyword);
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

QStringList parseKeywords(const QString &json)
{
    QStringList keywords;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isArray())
        return keywords;
    for (const QJsonValue &value : document.array()) {
        if (value.isString() && !value.toString().isEmpty())
            keywords.append(value.toString());
    }
    return keywords;
}

std::unique_ptr<SqliteConnection> openDatabase(const QString &databasePath, QString *error)
{
    return std::make_unique<SqliteConnection>(databasePath, error);
}

} // namespace

QString memoryKindToKey(MemoryKind kind)
{
    switch (kind) {
    case MemoryKind::Episode:
        return QStringLiteral("episode");
    case MemoryKind::Fact:
        return QStringLiteral("fact");
    case MemoryKind::Preference:
        return QStringLiteral("preference");
    case MemoryKind::Entity:
        return QStringLiteral("entity");
    }
    return QStringLiteral("fact");
}

MemoryKind memoryKindFromKey(const QString &key)
{
    if (key == QLatin1String("episode"))
        return MemoryKind::Episode;
    if (key == QLatin1String("preference"))
        return MemoryKind::Preference;
    if (key == QLatin1String("entity"))
        return MemoryKind::Entity;
    return MemoryKind::Fact;
}

MemoryStore::MemoryStore(QString databasePath)
    : m_databasePath(std::move(databasePath))
{
}

QString MemoryStore::contentHash(const QString &plainText)
{
    const QByteArray digest =
        QCryptographicHash::hash(plainText.toUtf8(), QCryptographicHash::Sha256);
    return QString::fromLatin1(digest.toHex());
}

bool MemoryStore::isNotePending(const Note &note) const
{
    QString error;
    const QHash<QString, NoteProcessing> rows = processingRows(&error);
    if (!error.isEmpty())
        return true;
    const auto it = rows.constFind(note.id);
    if (it == rows.constEnd())
        return true;
    return it->extractedHash != contentHash(note.plainText)
        || it->extractorVersion < kMemoryExtractorVersion;
}

QList<Note> MemoryStore::pendingNotes(const QList<Note> &notes) const
{
    const QHash<QString, NoteProcessing> rows = processingRows();
    QList<Note> pending;
    for (const Note &note : notes) {
        const auto it = rows.constFind(note.id);
        if (it == rows.constEnd()
            || it->extractedHash != contentHash(note.plainText)
            || it->extractorVersion < kMemoryExtractorVersion) {
            pending.append(note);
        }
    }
    return pending;
}

bool MemoryStore::loadPendingNote(const QString &noteId, Note *note, QString *hash,
                                  QString *error) const
{
    if (error)
        error->clear();
    if (hash)
        hash->clear();
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, error);
    if (!connection || !connection->isOpen())
        return false;
    QSqlQuery noteQuery(connection->db());
    noteQuery.prepare(QStringLiteral(
        "SELECT id, plain_text, created_at, updated_at FROM notes WHERE id = ?"));
    noteQuery.addBindValue(noteId);
    if (!noteQuery.exec()) {
        setError(error, QStringLiteral("读取便签失败: %1").arg(noteQuery.lastError().text()));
        return false;
    }
    if (!noteQuery.next())
        return false;
    Note loaded;
    loaded.id = noteQuery.value(0).toString();
    loaded.plainText = noteQuery.value(1).toString();
    loaded.createdAt = parseDateTime(noteQuery.value(2).toString());
    loaded.updatedAt = parseDateTime(noteQuery.value(3).toString());
    const QString currentHash = contentHash(loaded.plainText);

    QSqlQuery processingQuery(connection->db());
    processingQuery.prepare(QStringLiteral(
        "SELECT extracted_hash, extractor_version FROM note_processing WHERE note_id = ?"));
    processingQuery.addBindValue(noteId);
    if (!processingQuery.exec()) {
        setError(error, QStringLiteral("读取记忆状态失败: %1")
                           .arg(processingQuery.lastError().text()));
        return false;
    }
    if (processingQuery.next()
        && processingQuery.value(0).toString() == currentHash
        && processingQuery.value(1).toInt() >= kMemoryExtractorVersion) {
        return false;
    }
    if (note)
        *note = loaded;
    if (hash)
        *hash = currentHash;
    return true;
}

bool MemoryStore::currentNoteHash(const QString &noteId, QString *hash) const
{
    if (hash)
        hash->clear();
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, nullptr);
    if (!connection || !connection->isOpen())
        return false;
    QSqlQuery query(connection->db());
    query.prepare(QStringLiteral("SELECT plain_text FROM notes WHERE id = ?"));
    query.addBindValue(noteId);
    if (!query.exec() || !query.next())
        return false;
    if (hash)
        *hash = contentHash(query.value(0).toString());
    return true;
}

QHash<QString, NoteProcessing> MemoryStore::processingRows(QString *error) const
{
    if (error)
        error->clear();
    QHash<QString, NoteProcessing> rows;
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, error);
    if (!connection || !connection->isOpen())
        return rows;
    QSqlQuery query(connection->db());
    if (!query.exec(QStringLiteral(
            "SELECT note_id, extracted_hash, extracted_at, extractor_version, "
            "last_error, last_attempt_at FROM note_processing"))) {
        setError(error, QStringLiteral("读取记忆状态失败: %1").arg(query.lastError().text()));
        return rows;
    }
    while (query.next()) {
        NoteProcessing row;
        row.noteId = query.value(0).toString();
        row.extractedHash = query.value(1).toString();
        row.extractedAt = parseDateTime(query.value(2).toString());
        row.extractorVersion = query.value(3).toInt();
        row.lastError = query.value(4).toString();
        row.lastAttemptAt = parseDateTime(query.value(5).toString());
        rows.insert(row.noteId, row);
    }
    return rows;
}

bool MemoryStore::replaceNoteMemories(const QString &noteId, const QString &sourceHash,
                                      const QList<MemoryItem> &memories,
                                      const QDateTime &extractedAt, int extractorVersion,
                                      QString *error)
{
    if (error)
        error->clear();
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, error);
    if (!connection || !connection->isOpen())
        return false;
    QSqlDatabase &db = connection->db();
    if (!db.transaction()) {
        setError(error, QStringLiteral("无法开始记忆写入事务: %1").arg(db.lastError().text()));
        return false;
    }
    QSqlQuery exists(db);
    exists.prepare(QStringLiteral("SELECT plain_text FROM notes WHERE id = ?"));
    exists.addBindValue(noteId);
    if (!exists.exec()) {
        setError(error, QStringLiteral("读取来源便签失败: %1").arg(exists.lastError().text()));
        db.rollback();
        return false;
    }
    if (!exists.next()) {
        setError(error, QStringLiteral("来源便签不存在"));
        db.rollback();
        return false;
    }
    const QString currentHash = contentHash(exists.value(0).toString());
    exists.finish();
    if (currentHash != sourceHash) {
        setError(error, QStringLiteral("来源便签内容已变化"));
        db.rollback();
        return false;
    }

    QSqlQuery remove(db);
    remove.prepare(QStringLiteral("DELETE FROM memories WHERE note_id = ?"));
    remove.addBindValue(noteId);
    if (!remove.exec()) {
        setError(error, QStringLiteral("清理旧记忆失败: %1").arg(remove.lastError().text()));
        db.rollback();
        return false;
    }

    const QString timestamp = isoDateTime(extractedAt);
    for (MemoryItem item : memories) {
        if (item.id.trimmed().isEmpty())
            item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString source = item.sourceHash.isEmpty() ? sourceHash : item.sourceHash;
        QSqlQuery insert(db);
        insert.prepare(QStringLiteral(
            "INSERT INTO memories (id, note_id, kind, title, content, event_time, "
            "keywords_json, source_hash, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));
        insert.addBindValue(item.id);
        insert.addBindValue(noteId);
        insert.addBindValue(memoryKindToKey(item.kind));
        insert.addBindValue(item.title.isNull() ? QStringLiteral("") : item.title);
        insert.addBindValue(item.content.isNull() ? QStringLiteral("") : item.content);
        insert.addBindValue(item.eventTime.isNull() ? QStringLiteral("") : item.eventTime);
        insert.addBindValue(keywordsJson(item.keywords));
        insert.addBindValue(source.isNull() ? QStringLiteral("") : source);
        insert.addBindValue(timestamp);
        if (!insert.exec()) {
            setError(error, QStringLiteral("写入记忆失败: %1").arg(insert.lastError().text()));
            db.rollback();
            return false;
        }
    }

    QSqlQuery processing(db);
    processing.prepare(QStringLiteral(
        "INSERT INTO note_processing (note_id, extracted_hash, extracted_at, "
        "extractor_version, last_error, last_attempt_at) VALUES (?, ?, ?, ?, '', ?) "
        "ON CONFLICT(note_id) DO UPDATE SET extracted_hash = excluded.extracted_hash, "
        "extracted_at = excluded.extracted_at, extractor_version = excluded.extractor_version, "
        "last_error = '', last_attempt_at = excluded.last_attempt_at"));
    processing.addBindValue(noteId);
    processing.addBindValue(sourceHash);
    processing.addBindValue(timestamp);
    processing.addBindValue(extractorVersion);
    processing.addBindValue(timestamp);
    if (!processing.exec()) {
        setError(error, QStringLiteral("更新记忆状态失败: %1")
                           .arg(processing.lastError().text()));
        db.rollback();
        return false;
    }
    if (!db.commit()) {
        setError(error, QStringLiteral("提交记忆失败: %1").arg(db.lastError().text()));
        db.rollback();
        return false;
    }
    return true;
}

bool MemoryStore::recordFailure(const QString &noteId, const QString &message,
                                const QDateTime &attemptedAt, QString *error)
{
    return recordFailures({noteId}, message, attemptedAt, error);
}

bool MemoryStore::recordFailures(const QStringList &noteIds, const QString &message,
                                 const QDateTime &attemptedAt, QString *error)
{
    if (error)
        error->clear();
    if (noteIds.isEmpty())
        return true;
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, error);
    if (!connection || !connection->isOpen())
        return false;
    QSqlDatabase &db = connection->db();
    if (!db.transaction()) {
        setError(error, QStringLiteral("无法开始记录失败事务: %1").arg(db.lastError().text()));
        return false;
    }
    QString text = message.trimmed();
    if (text.size() > 500)
        text = text.left(500) + QStringLiteral("…");
    const QString timestamp = isoDateTime(attemptedAt);
    QSqlQuery exists(db);
    exists.prepare(QStringLiteral("SELECT 1 FROM notes WHERE id = ?"));
    QSqlQuery upsert(db);
    upsert.prepare(QStringLiteral(
        "INSERT INTO note_processing (note_id, extracted_hash, extracted_at, "
        "extractor_version, last_error, last_attempt_at) VALUES (?, '', '', 0, ?, ?) "
        "ON CONFLICT(note_id) DO UPDATE SET last_error = excluded.last_error, "
        "last_attempt_at = excluded.last_attempt_at"));
    QStringList seen;
    for (const QString &noteId : noteIds) {
        if (noteId.isEmpty() || seen.contains(noteId))
            continue;
        seen.append(noteId);
        exists.bindValue(0, noteId);
        if (!exists.exec() || !exists.next()) {
            exists.finish();
            continue;
        }
        exists.finish();
        upsert.bindValue(0, noteId);
        upsert.bindValue(1, text);
        upsert.bindValue(2, timestamp);
        if (!upsert.exec()) {
            setError(error, QStringLiteral("记录记忆失败原因失败: %1")
                               .arg(upsert.lastError().text()));
            db.rollback();
            return false;
        }
    }
    if (!db.commit()) {
        setError(error, QStringLiteral("提交记忆失败原因失败: %1").arg(db.lastError().text()));
        db.rollback();
        return false;
    }
    return true;
}

QList<MemoryItem> MemoryStore::loadMemories(const QString &noteId, QString *error) const
{
    if (error)
        error->clear();
    QList<MemoryItem> items;
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, error);
    if (!connection || !connection->isOpen())
        return items;
    QSqlQuery query(connection->db());
    if (noteId.isEmpty()) {
        query.prepare(QStringLiteral(
            "SELECT id, note_id, kind, title, content, event_time, keywords_json, "
            "source_hash, created_at FROM memories ORDER BY rowid"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT id, note_id, kind, title, content, event_time, keywords_json, "
            "source_hash, created_at FROM memories WHERE note_id = ? "
            "ORDER BY rowid"));
        query.addBindValue(noteId);
    }
    if (!query.exec()) {
        setError(error, QStringLiteral("读取记忆失败: %1").arg(query.lastError().text()));
        return items;
    }
    while (query.next()) {
        MemoryItem item;
        item.id = query.value(0).toString();
        item.noteId = query.value(1).toString();
        item.kind = memoryKindFromKey(query.value(2).toString());
        item.title = query.value(3).toString();
        item.content = query.value(4).toString();
        item.eventTime = query.value(5).toString();
        item.keywords = parseKeywords(query.value(6).toString());
        item.sourceHash = query.value(7).toString();
        item.createdAt = parseDateTime(query.value(8).toString());
        items.append(item);
    }
    return items;
}

MemoryStats MemoryStore::stats(const QList<Note> &notes) const
{
    MemoryStats result;
    result.totalNotes = notes.size();
    const QHash<QString, NoteProcessing> rows = processingRows();
    QString newestAttempt;
    QString newestError;
    for (const Note &note : notes) {
        const auto it = rows.constFind(note.id);
        const bool current = it != rows.constEnd()
            && it->extractedHash == contentHash(note.plainText)
            && it->extractorVersion >= kMemoryExtractorVersion;
        if (current) {
            ++result.extractedNotes;
            continue;
        }
        ++result.pendingNotes;
        if (it != rows.constEnd() && !it->lastError.isEmpty()) {
            const QString attempt = isoDateTime(it->lastAttemptAt);
            if (newestError.isEmpty() || attempt >= newestAttempt) {
                newestAttempt = attempt;
                newestError = it->lastError;
            }
        }
    }
    result.lastError = newestError;

    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, nullptr);
    if (connection && connection->isOpen()) {
        QSqlQuery query(connection->db());
        if (query.exec(QStringLiteral("SELECT COUNT(*) FROM memories")) && query.next())
            result.memoryCount = query.value(0).toInt();
    }
    return result;
}
