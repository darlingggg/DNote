#include "memory/MemoryStore.h"

#include "model/MemoryFtsSchema.h"
#include "model/SqliteConnection.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include <algorithm>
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

constexpr auto kFtsMetaKey = "memory_fts_version";
constexpr auto kFtsVersion = "4";

QString safeLeftText(const QString &text, int limit)
{
    if (text.size() <= limit)
        return text;
    int end = limit;
    if (end > 0 && text.at(end - 1).isHighSurrogate())
        --end;
    return text.left(end);
}

QString noteTitleFromPlainText(const QString &plainText)
{
    const QStringList lines = plainText.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty())
            continue;
        if (trimmed.size() > 80)
            return safeLeftText(trimmed, 80) + QStringLiteral("…");
        return trimmed;
    }
    return QStringLiteral("空白便签");
}

bool ftsTableExists(QSqlDatabase &db)
{
    QSqlQuery query(db);
    return query.exec(QStringLiteral(
               "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'memories_fts'"))
        && query.next();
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

bool ensureFtsIndex(QSqlDatabase &db)
{
    if (!ftsTableExists(db))
        return false;
    bool needsRebuild = true;
    QSqlQuery meta(db);
    meta.prepare(QStringLiteral("SELECT value FROM store_meta WHERE key = ?"));
    meta.addBindValue(QString::fromLatin1(kFtsMetaKey));
    if (meta.exec() && meta.next())
        needsRebuild = meta.value(0).toString() != QLatin1String(kFtsVersion);
    meta.finish();
    if (!needsRebuild) {
        QSqlQuery ftsCountQuery(db);
        QSqlQuery memoryCountQuery(db);
        if (ftsCountQuery.exec(QStringLiteral("SELECT COUNT(*) FROM memories_fts"))
            && ftsCountQuery.next()
            && memoryCountQuery.exec(QStringLiteral("SELECT COUNT(*) FROM memories"))
            && memoryCountQuery.next()) {
            needsRebuild =
                ftsCountQuery.value(0).toInt() != memoryCountQuery.value(0).toInt();
        }
    }
    if (!needsRebuild)
        return true;
    if (!db.transaction())
        return false;
    // Version mismatches may also carry an older tokenizer configuration, so
    // replace the virtual table definition instead of only re-inserting rows.
    const QStringList drops{
        QStringLiteral("DROP TRIGGER IF EXISTS memories_fts_delete"),
        QStringLiteral("DROP TABLE IF EXISTS memories_fts"),
    };
    for (const QString &sql : drops) {
        QSqlQuery drop(db);
        if (!drop.exec(sql)) {
            db.rollback();
            return false;
        }
    }
    for (const QString &sql : memoryFtsSchemaStatements()) {
        QSqlQuery ddl(db);
        if (!ddl.exec(sql)) {
            db.rollback();
            return false;
        }
    }
    QSqlQuery select(db);
    if (!select.exec(QStringLiteral(
            "SELECT m.id, m.note_id, m.title, m.content, m.keywords_json, n.location "
            "FROM memories m LEFT JOIN notes n ON n.id = m.note_id"))) {
        db.rollback();
        return false;
    }
    QSqlQuery insert(db);
    insert.prepare(QStringLiteral(
        "INSERT INTO memories_fts (memory_id, note_id, title_tokens, content_tokens, "
        "keywords_tokens) VALUES (?, ?, ?, ?, ?)"));
    while (select.next()) {
        MemoryItem item;
        item.id = select.value(0).toString();
        item.noteId = select.value(1).toString();
        item.title = select.value(2).toString();
        item.content = select.value(3).toString();
        item.keywords = parseKeywords(select.value(4).toString());
        if (!insertFtsRow(insert, item, select.value(5).toString())) {
            db.rollback();
            return false;
        }
    }
    QSqlQuery updateMeta(db);
    updateMeta.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO store_meta (key, value) VALUES (?, ?)"));
    updateMeta.addBindValue(QString::fromLatin1(kFtsMetaKey));
    updateMeta.addBindValue(QString::fromLatin1(kFtsVersion));
    if (!updateMeta.exec() || !db.commit()) {
        db.rollback();
        return false;
    }
    return true;
}

MemoryItem memoryFromQuery(const QSqlQuery &query, int offset)
{
    MemoryItem item;
    item.id = query.value(offset + 0).toString();
    item.noteId = query.value(offset + 1).toString();
    item.kind = memoryKindFromKey(query.value(offset + 2).toString());
    item.title = query.value(offset + 3).toString();
    item.content = query.value(offset + 4).toString();
    item.eventTime = query.value(offset + 5).toString();
    item.keywords = parseKeywords(query.value(offset + 6).toString());
    item.sourceHash = query.value(offset + 7).toString();
    item.createdAt = parseDateTime(query.value(offset + 8).toString());
    return item;
}

QString memoryDateExpression()
{
    return QStringLiteral(
        "COALESCE(NULLIF(substr(m.event_time, 1, 10), ''), substr(n.created_at, 1, 10))");
}

QList<MemorySearchHit> scanMemoriesFallback(QSqlDatabase &db, const MemoryQuery &query,
                                            const QStringList &tokens, int limit)
{
    QStringList columns{
        QStringLiteral("m.id"), QStringLiteral("m.note_id"), QStringLiteral("m.kind"),
        QStringLiteral("m.title"), QStringLiteral("m.content"), QStringLiteral("m.event_time"),
        QStringLiteral("m.keywords_json"), QStringLiteral("m.source_hash"),
        QStringLiteral("m.created_at"), QStringLiteral("n.plain_text"),
        QStringLiteral("n.created_at"), QStringLiteral("n.location")};
    QString sql = QStringLiteral("SELECT %1 FROM memories m JOIN notes n ON n.id = m.note_id")
                      .arg(columns.join(QStringLiteral(", ")));
    if (query.hasDate()) {
        sql += QStringLiteral(" WHERE %1 BETWEEN ? AND ?").arg(memoryDateExpression());
    }
    QSqlQuery rows(db);
    rows.prepare(sql);
    if (query.hasDate()) {
        rows.addBindValue(query.from.toString(Qt::ISODate));
        rows.addBindValue(query.to.toString(Qt::ISODate));
    }
    QList<MemorySearchHit> hits;
    if (!rows.exec())
        return hits;
    while (rows.next()) {
        MemorySearchHit hit;
        hit.memory = memoryFromQuery(rows, 0);
        hit.notePlainText = rows.value(9).toString();
        hit.noteCreatedAt = parseDateTime(rows.value(10).toString());
        hit.noteLocation = rows.value(11).toString();
        hit.noteTitle = noteTitleFromPlainText(hit.notePlainText);
        int matched = 0;
        if (!tokens.isEmpty()) {
            const QString haystack = (hit.memory.title + QLatin1Char(' ') + hit.memory.content
                                      + QLatin1Char(' ') + hit.memory.keywords.join(QLatin1Char(' '))
                                      + QLatin1Char(' ') + hit.noteLocation
                                      + QLatin1Char(' ') + hit.notePlainText)
                                         .toLower();
            for (const QString &token : tokens) {
                if (haystack.contains(token))
                    ++matched;
            }
            if (matched == 0)
                continue;
            hit.score = static_cast<double>(matched) / static_cast<double>(tokens.size());
        }
        hits.append(hit);
    }
    std::sort(hits.begin(), hits.end(), [](const MemorySearchHit &a, const MemorySearchHit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        const QString aDate = a.memory.eventTime.isEmpty()
            ? a.noteCreatedAt.toString(Qt::ISODate)
            : a.memory.eventTime;
        const QString bDate = b.memory.eventTime.isEmpty()
            ? b.noteCreatedAt.toString(Qt::ISODate)
            : b.memory.eventTime;
        return aDate > bDate;
    });
    if (hits.size() > limit)
        hits = hits.mid(0, limit);
    return hits;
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
        "SELECT id, plain_text, created_at, updated_at, location FROM notes WHERE id = ?"));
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
    loaded.location = noteQuery.value(4).toString();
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
    exists.prepare(QStringLiteral("SELECT plain_text, location FROM notes WHERE id = ?"));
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
    const QString noteLocation = exists.value(1).toString();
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

    const bool hasFts = ftsTableExists(db);
    QSqlQuery removeFts(db);
    if (hasFts) {
        removeFts.prepare(QStringLiteral("DELETE FROM memories_fts WHERE note_id = ?"));
        removeFts.addBindValue(noteId);
        if (!removeFts.exec()) {
            setError(error, QStringLiteral("清理旧记忆索引失败: %1")
                               .arg(removeFts.lastError().text()));
            db.rollback();
            return false;
        }
    }
    QSqlQuery ftsInsert(db);
    if (hasFts) {
        ftsInsert.prepare(QStringLiteral(
            "INSERT INTO memories_fts (memory_id, note_id, title_tokens, content_tokens, "
            "keywords_tokens) VALUES (?, ?, ?, ?, ?)"));
    }

    const QString timestamp = isoDateTime(extractedAt);
    for (MemoryItem item : memories) {
        if (item.id.trimmed().isEmpty())
            item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        item.noteId = noteId;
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
        if (hasFts && !insertFtsRow(ftsInsert, item, noteLocation)) {
            setError(error, QStringLiteral("写入记忆索引失败: %1")
                               .arg(ftsInsert.lastError().text()));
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
    while (query.next())
        items.append(memoryFromQuery(query, 0));
    return items;
}

int MemoryStore::memoryCount() const
{
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, nullptr);
    if (!connection || !connection->isOpen())
        return 0;
    QSqlQuery query(connection->db());
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM memories")) || !query.next())
        return 0;
    return query.value(0).toInt();
}

QList<MemorySearchHit> MemoryStore::searchMemories(const MemoryQuery &query, int limit) const
{
    QList<MemorySearchHit> hits;
    if (limit <= 0)
        return hits;
    const QStringList tokens = memorySearchTokens(query.searchText);
    const bool keywordIntent = !query.searchText.trimmed().isEmpty();
    if (tokens.isEmpty() && keywordIntent)
        return hits;
    if (tokens.isEmpty() && !query.hasDate())
        return hits;
    std::unique_ptr<SqliteConnection> connection = openDatabase(m_databasePath, nullptr);
    if (!connection || !connection->isOpen())
        return hits;
    QSqlDatabase &db = connection->db();
    const bool hasFts = ensureFtsIndex(db);

    if (!tokens.isEmpty() && hasFts) {
        QStringList quoted;
        for (const QString &token : tokens) {
            QString escaped = token;
            escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
            quoted.append(QLatin1Char('"') + escaped + QLatin1Char('"'));
        }
        QString sql = QStringLiteral(
            "SELECT m.id, m.note_id, m.kind, m.title, m.content, m.event_time, "
            "m.keywords_json, m.source_hash, m.created_at, n.plain_text, n.created_at, "
            "n.location, bm25(memories_fts, 0.0, 0.0, 3.0, 1.0, 2.0) AS rank "
            "FROM memories_fts JOIN memories m ON m.id = memories_fts.memory_id "
            "JOIN notes n ON n.id = m.note_id WHERE memories_fts MATCH ?");
        if (query.hasDate())
            sql += QStringLiteral(" AND %1 BETWEEN ? AND ?").arg(memoryDateExpression());
        sql += QStringLiteral(" ORDER BY rank LIMIT ?");
        QSqlQuery ftsQuery(db);
        ftsQuery.prepare(sql);
        ftsQuery.addBindValue(quoted.join(QStringLiteral(" OR ")));
        if (query.hasDate()) {
            ftsQuery.addBindValue(query.from.toString(Qt::ISODate));
            ftsQuery.addBindValue(query.to.toString(Qt::ISODate));
        }
        ftsQuery.addBindValue(limit);
        if (ftsQuery.exec()) {
            while (ftsQuery.next()) {
                MemorySearchHit hit;
                hit.memory = memoryFromQuery(ftsQuery, 0);
                hit.notePlainText = ftsQuery.value(9).toString();
                hit.noteCreatedAt = parseDateTime(ftsQuery.value(10).toString());
                hit.noteLocation = ftsQuery.value(11).toString();
                hit.noteTitle = noteTitleFromPlainText(hit.notePlainText);
                hit.score = -ftsQuery.value(12).toDouble();
                hits.append(hit);
            }
            if (!hits.isEmpty())
                return hits;
        } else {
            qWarning() << "DNote: memory FTS query failed:" << ftsQuery.lastError().text();
        }
    } else if (tokens.isEmpty() && !keywordIntent && query.hasDate()) {
        QSqlQuery dateQuery(db);
        dateQuery.prepare(QStringLiteral(
            "SELECT m.id, m.note_id, m.kind, m.title, m.content, m.event_time, "
            "m.keywords_json, m.source_hash, m.created_at, n.plain_text, n.created_at, "
            "n.location FROM memories m JOIN notes n ON n.id = m.note_id "
            "WHERE %1 BETWEEN ? AND ? ORDER BY %1 DESC, m.created_at DESC LIMIT ?")
                                .arg(memoryDateExpression()));
        dateQuery.addBindValue(query.from.toString(Qt::ISODate));
        dateQuery.addBindValue(query.to.toString(Qt::ISODate));
        dateQuery.addBindValue(limit);
        if (dateQuery.exec()) {
            while (dateQuery.next()) {
                MemorySearchHit hit;
                hit.memory = memoryFromQuery(dateQuery, 0);
                hit.notePlainText = dateQuery.value(9).toString();
                hit.noteCreatedAt = parseDateTime(dateQuery.value(10).toString());
                hit.noteLocation = dateQuery.value(11).toString();
                hit.noteTitle = noteTitleFromPlainText(hit.notePlainText);
                hits.append(hit);
            }
        }
        return hits;
    }

    // FTS unavailable or returned nothing: scan locally (including the source
    // note text) so keywords that only appear in the original article still hit.
    if (!tokens.isEmpty())
        return scanMemoriesFallback(db, query, tokens, limit);
    return hits;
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
