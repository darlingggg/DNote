#include "NoteStore.h"

#include "MemoryFtsSchema.h"
#include "SqliteConnection.h"
#include "util/Paths.h"

#include <QDateTime>
#include <QDir>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QUrl>
#include <QUuid>
#include <QVariant>

#include <memory>

namespace {

constexpr int SchemaVersion = 5;

bool isValidNoteId(const QString &id)
{
    const QUuid uuid = QUuid::fromString(id);
    return !uuid.isNull()
        && uuid.toString(QUuid::WithoutBraces).compare(id, Qt::CaseInsensitive) == 0;
}

bool isPathInside(const QString &root, const QString &target)
{
    const QString canonicalRoot =
        QDir::fromNativeSeparators(QDir::cleanPath(QFileInfo(root).canonicalFilePath()));
    const QString canonicalTarget =
        QDir::fromNativeSeparators(QDir::cleanPath(QFileInfo(target).canonicalFilePath()));
    if (canonicalRoot.isEmpty() || canonicalTarget.isEmpty())
        return false;
    const Qt::CaseSensitivity sensitivity =
#ifdef Q_OS_WIN
        Qt::CaseInsensitive;
#else
        Qt::CaseSensitive;
#endif
    const QString prefix = canonicalRoot.endsWith(QLatin1Char('/'))
        ? canonicalRoot
        : canonicalRoot + QLatin1Char('/');
    return canonicalTarget != canonicalRoot
        && canonicalTarget.startsWith(prefix, sensitivity);
}

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

QString schemaSql()
{
    return QStringLiteral(
        "CREATE TABLE IF NOT EXISTS notes ("
        "id TEXT PRIMARY KEY NOT NULL,"
        "color INTEGER NOT NULL,"
        "custom_color TEXT NOT NULL,"
        "font_family TEXT NOT NULL,"
        "font_point_size INTEGER NOT NULL,"
        "layout_version INTEGER NOT NULL,"
        "pinned INTEGER NOT NULL,"
        "hidden INTEGER NOT NULL,"
        "in_library INTEGER NOT NULL,"
        "dock_edge TEXT NOT NULL,"
        "dock_screen TEXT NOT NULL,"
        "x INTEGER NOT NULL,"
        "y INTEGER NOT NULL,"
        "width INTEGER NOT NULL,"
        "height INTEGER NOT NULL,"
        "created_at TEXT NOT NULL,"
        "updated_at TEXT NOT NULL,"
        "reminder_at TEXT NOT NULL,"
        "reminder_fired INTEGER NOT NULL,"
        "content_html TEXT NOT NULL,"
        "plain_text TEXT NOT NULL,"
        "attachments_json TEXT NOT NULL,"
        "collapsed_todos_json TEXT NOT NULL,"
        "opacity REAL NOT NULL,"
        "location TEXT NOT NULL DEFAULT '',"
        "content_json TEXT NOT NULL DEFAULT ''"
        ")");
}

QString metaSchemaSql()
{
    return QStringLiteral(
        "CREATE TABLE IF NOT EXISTS store_meta ("
        "key TEXT PRIMARY KEY NOT NULL,"
        "value TEXT NOT NULL"
        ")");
}

QStringList memorySchemaStatements()
{
    return {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS note_processing ("
            "note_id TEXT PRIMARY KEY NOT NULL,"
            "extracted_hash TEXT NOT NULL DEFAULT '',"
            "extracted_at TEXT NOT NULL DEFAULT '',"
            "extractor_version INTEGER NOT NULL DEFAULT 0,"
            "last_error TEXT NOT NULL DEFAULT '',"
            "last_attempt_at TEXT NOT NULL DEFAULT '',"
            "FOREIGN KEY(note_id) REFERENCES notes(id) ON DELETE CASCADE"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS memories ("
            "id TEXT PRIMARY KEY NOT NULL,"
            "note_id TEXT NOT NULL,"
            "kind TEXT NOT NULL,"
            "title TEXT NOT NULL,"
            "content TEXT NOT NULL,"
            "event_time TEXT NOT NULL DEFAULT '',"
            "keywords_json TEXT NOT NULL DEFAULT '[]',"
            "source_hash TEXT NOT NULL,"
            "created_at TEXT NOT NULL,"
            "FOREIGN KEY(note_id) REFERENCES notes(id) ON DELETE CASCADE"
            ")"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_memories_note_id ON memories(note_id)"),
    };
}

constexpr auto kLegacyBackupPendingKey = "legacy_backup_pending";

const QString kNoteColumns = QStringLiteral(
    "id, color, custom_color, font_family, font_point_size, layout_version, "
    "pinned, hidden, in_library, dock_edge, dock_screen, x, y, width, height, "
    "created_at, updated_at, reminder_at, reminder_fired, content_html, plain_text, "
    "attachments_json, collapsed_todos_json, opacity, location, content_json");

bool execute(QSqlDatabase &db, const QString &sql, const QString &context, QString *error)
{
    QSqlQuery query(db);
    if (!query.exec(sql)) {
        setError(error, QStringLiteral("%1: %2").arg(context, query.lastError().text()));
        return false;
    }
    return true;
}

bool ensureMemorySchema(QSqlDatabase &db, QString *error)
{
    for (const QString &sql : memorySchemaStatements()) {
        if (!execute(db, sql, QStringLiteral("无法创建记忆表"), error))
            return false;
    }
    return true;
}

bool tryEnsureMemoryFts(QSqlDatabase &db)
{
    for (const QString &sql : memoryFtsSchemaStatements()) {
        QSqlQuery query(db);
        if (!query.exec(sql))
            return false;
    }
    return true;
}

QJsonArray parseJsonArray(const QVariant &value)
{
    const QByteArray bytes = value.toString().toUtf8();
    if (bytes.isEmpty())
        return QJsonArray();
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        qWarning() << "DNote: ignoring malformed JSON column in note store"
                   << parseError.errorString();
        return QJsonArray();
    }
    return document.array();
}

QByteArray compactArrayJson(const QJsonValue &value)
{
    return QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact);
}

bool upsertNote(QSqlDatabase &db, const Note &note, QString *error)
{
    const QJsonObject object = note.toJson();
    QSqlQuery query(db);
    // Upsert in place so references from note_processing/memories keep their
    // foreign key target; INSERT OR REPLACE deletes the row and cascades.
    query.prepare(QStringLiteral(
        "INSERT INTO notes ("
        "id, color, custom_color, font_family, font_point_size, layout_version, "
        "pinned, hidden, in_library, dock_edge, dock_screen, x, y, width, height, "
        "created_at, updated_at, reminder_at, reminder_fired, content_html, plain_text, "
        "attachments_json, collapsed_todos_json, opacity, location, content_json"
        ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(id) DO UPDATE SET "
        "color = excluded.color, custom_color = excluded.custom_color, "
        "font_family = excluded.font_family, font_point_size = excluded.font_point_size, "
        "layout_version = excluded.layout_version, pinned = excluded.pinned, "
        "hidden = excluded.hidden, in_library = excluded.in_library, "
        "dock_edge = excluded.dock_edge, dock_screen = excluded.dock_screen, "
        "x = excluded.x, y = excluded.y, width = excluded.width, height = excluded.height, "
        "created_at = excluded.created_at, updated_at = excluded.updated_at, "
        "reminder_at = excluded.reminder_at, reminder_fired = excluded.reminder_fired, "
        "content_html = excluded.content_html, plain_text = excluded.plain_text, "
        "attachments_json = excluded.attachments_json, "
        "collapsed_todos_json = excluded.collapsed_todos_json, opacity = excluded.opacity, "
        "location = excluded.location, content_json = excluded.content_json"));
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
    query.addBindValue(QString::fromUtf8(compactArrayJson(object.value(QStringLiteral("attachments")))));
    query.addBindValue(QString::fromUtf8(compactArrayJson(object.value(QStringLiteral("collapsedTodos")))));
    query.addBindValue(object.value(QStringLiteral("opacity")).toDouble());
    query.addBindValue(object.value(QStringLiteral("location")).toString());
    query.addBindValue(object.value(QStringLiteral("contentJson")).toString());
    if (!query.exec()) {
        setError(error, QStringLiteral("保存便签失败: %1").arg(query.lastError().text()));
        return false;
    }
    return true;
}

bool readNoteRow(QSqlQuery &query, Note *note)
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), query.value(0).toString());
    object.insert(QStringLiteral("color"), query.value(1).toInt());
    object.insert(QStringLiteral("customColor"), query.value(2).toString());
    object.insert(QStringLiteral("fontFamily"), query.value(3).toString());
    object.insert(QStringLiteral("fontPointSize"), query.value(4).toInt());
    object.insert(QStringLiteral("layoutVersion"), query.value(5).toInt());
    object.insert(QStringLiteral("pinned"), query.value(6).toInt() != 0);
    object.insert(QStringLiteral("hidden"), query.value(7).toInt() != 0);
    object.insert(QStringLiteral("inLibrary"), query.value(8).toInt() != 0);
    object.insert(QStringLiteral("dockEdge"), query.value(9).toString());
    object.insert(QStringLiteral("dockScreen"), query.value(10).toString());
    object.insert(QStringLiteral("x"), query.value(11).toInt());
    object.insert(QStringLiteral("y"), query.value(12).toInt());
    object.insert(QStringLiteral("width"), query.value(13).toInt());
    object.insert(QStringLiteral("height"), query.value(14).toInt());
    object.insert(QStringLiteral("createdAt"), query.value(15).toString());
    object.insert(QStringLiteral("updatedAt"), query.value(16).toString());
    object.insert(QStringLiteral("reminderAt"), query.value(17).toString());
    object.insert(QStringLiteral("reminderFired"), query.value(18).toInt() != 0);
    object.insert(QStringLiteral("contentHtml"), query.value(19).toString());
    object.insert(QStringLiteral("plainText"), query.value(20).toString());
    object.insert(QStringLiteral("attachments"), parseJsonArray(query.value(21)));
    object.insert(QStringLiteral("collapsedTodos"), parseJsonArray(query.value(22)));
    object.insert(QStringLiteral("opacity"), query.value(23).toDouble());
    object.insert(QStringLiteral("location"), query.value(24).toString());
    object.insert(QStringLiteral("contentJson"), query.value(25).toString());
    *note = Note::fromJson(object);
    if (!isValidNoteId(note->id)) {
        qWarning() << "DNote: ignoring note with invalid id" << note->id;
        return false;
    }
    return true;
}

QList<Note> readLegacyNotes(const QString &notesDir)
{
    QList<Note> notes;
    const QDir dir(notesDir);
    if (!dir.exists())
        return notes;
    const QStringList files = dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QString &file : files) {
        QFile input(dir.filePath(file));
        if (!input.open(QIODevice::ReadOnly)) {
            qWarning() << "DNote: could not read legacy note" << file << input.errorString();
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(input.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            qWarning() << "DNote: ignoring corrupted legacy note" << file
                       << parseError.errorString();
            continue;
        }
        Note note = Note::fromJson(document.object());
        if (!isValidNoteId(note.id)) {
            qWarning() << "DNote: ignoring legacy note with invalid id" << note.id;
            continue;
        }
        if (file != note.id + QStringLiteral(".json")) {
            qWarning() << "DNote: ignoring legacy note file whose name does not match its id"
                       << file << note.id;
            continue;
        }
        notes.append(note);
    }
    return notes;
}

bool moveLegacyNotesToBackup(const QString &rootPath, const QString &notesDir,
                             QString *backupPath, QString *error)
{
    if (backupPath)
        backupPath->clear();
    if (!QDir(notesDir).exists())
        return true;
    const QString backupRoot = rootPath + QStringLiteral("/backup");
    if (!Paths::ensureDir(backupRoot)) {
        setError(error, QStringLiteral("无法创建笔记备份目录：%1").arg(backupRoot));
        return false;
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString target = backupRoot + QStringLiteral("/notes-") + stamp;
    int suffix = 1;
    while (QFileInfo::exists(target))
        target = backupRoot + QStringLiteral("/notes-") + stamp + QStringLiteral("-")
            + QString::number(++suffix);
    if (!QDir().rename(notesDir, target)) {
        setError(error, QStringLiteral("无法把旧便签文件移入备份目录 %1").arg(target));
        return false;
    }
    if (backupPath)
        *backupPath = target;
    return true;
}

bool finishPendingLegacyBackup(const NoteStore &store, QSqlDatabase &db, QString *warning)
{
    QSqlQuery pendingQuery(db);
    pendingQuery.prepare(QStringLiteral("SELECT value FROM store_meta WHERE key = ?"));
    pendingQuery.addBindValue(QString::fromLatin1(kLegacyBackupPendingKey));
    if (!pendingQuery.exec()) {
        setError(warning, QStringLiteral("无法读取旧便签备份状态: %1")
                              .arg(pendingQuery.lastError().text()));
        return false;
    }
    const bool pending = pendingQuery.next()
        && pendingQuery.value(0).toString() == QLatin1String("1");
    pendingQuery.finish();
    if (!pending)
        return true;

    QString moveError;
    if (!moveLegacyNotesToBackup(store.rootPath(), store.notesDir(), nullptr, &moveError)) {
        setError(warning, moveError);
        return false;
    }
    QSqlQuery clearQuery(db);
    clearQuery.prepare(QStringLiteral("DELETE FROM store_meta WHERE key = ?"));
    clearQuery.addBindValue(QString::fromLatin1(kLegacyBackupPendingKey));
    if (!clearQuery.exec()) {
        setError(warning, QStringLiteral("无法清除旧便签备份状态: %1")
                              .arg(clearQuery.lastError().text()));
        return false;
    }
    return true;
}

bool notesHasColumn(QSqlDatabase &db, const QString &column, bool *present, QString *error)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("PRAGMA table_info(notes)"))) {
        setError(error, QStringLiteral("无法读取便签表结构: %1").arg(query.lastError().text()));
        return false;
    }
    *present = false;
    while (query.next()) {
        if (query.value(1).toString() == column) {
            *present = true;
            break;
        }
    }
    return true;
}

bool migrateNotesToLibrarySchema(QSqlDatabase &db, QString *error)
{
    bool hasArchived = false;
    bool hasInLibrary = false;
    bool hasLocation = false;
    if (!notesHasColumn(db, QStringLiteral("archived"), &hasArchived, error)
        || !notesHasColumn(db, QStringLiteral("in_library"), &hasInLibrary, error)
        || !notesHasColumn(db, QStringLiteral("location"), &hasLocation, error))
        return false;
    if (!hasInLibrary) {
        if (!hasArchived) {
            setError(error, QStringLiteral("便签表缺少 archived/in_library 状态列"));
            return false;
        }
        if (!execute(db,
                     QStringLiteral("ALTER TABLE notes RENAME COLUMN archived TO in_library"),
                     QStringLiteral("无法迁移便签入库状态"), error))
            return false;
    }
    if (!hasLocation) {
        if (!execute(db,
                     QStringLiteral("ALTER TABLE notes ADD COLUMN location TEXT NOT NULL DEFAULT ''"),
                     QStringLiteral("无法添加便签位置列"), error))
            return false;
    }
    return true;
}

bool migrateNotesSchema(QSqlDatabase &db, int version, QString *error)
{
    if (version <= 3 && !migrateNotesToLibrarySchema(db, error))
        return false;
    bool hasContentJson = false;
    if (!notesHasColumn(db, QStringLiteral("content_json"), &hasContentJson, error))
        return false;
    if (!hasContentJson
        && !execute(db,
                    QStringLiteral("ALTER TABLE notes ADD COLUMN content_json TEXT NOT NULL DEFAULT ''"),
                    QStringLiteral("无法添加便签内容列"), error))
        return false;
    return true;
}

bool ensureSchema(const NoteStore &store, QSqlDatabase &db, QString *error)
{
    QSqlQuery versionQuery(db);
    if (!versionQuery.exec(QStringLiteral("PRAGMA user_version")) || !versionQuery.next()) {
        setError(error, QStringLiteral("无法读取数据库版本: %1")
                           .arg(versionQuery.lastError().text()));
        return false;
    }
    const int version = versionQuery.value(0).toInt();
    versionQuery.finish();
    if (version > SchemaVersion) {
        setError(error, QStringLiteral("数据库版本 %1 高于当前支持版本 %2")
                           .arg(version).arg(SchemaVersion));
        return false;
    }
    if (version == SchemaVersion) {
        QSqlQuery tableCheck(db);
        if (!tableCheck.exec(QStringLiteral(
                "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'notes'"))
            || !tableCheck.next()) {
            setError(error, QStringLiteral("数据库 schema 不完整: 缺少 notes 表"));
            return false;
        }
        tableCheck.finish();
        bool hasContentJson = false;
        if (!notesHasColumn(db, QStringLiteral("content_json"), &hasContentJson, error))
            return false;
        if (!hasContentJson) {
            setError(error, QStringLiteral("数据库 schema 不完整: 缺少 content_json 列"));
            return false;
        }
        QSqlQuery metaCheck(db);
        if (!metaCheck.exec(QStringLiteral(
                "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'store_meta'"))
            || !metaCheck.next()) {
            if (!execute(db, metaSchemaSql(), QStringLiteral("无法创建元数据表"), error))
                return false;
        }
        if (!ensureMemorySchema(db, error))
            return false;
        tryEnsureMemoryFts(db);
        return true;
    }
    if (version >= 1 && version < SchemaVersion) {
        QSqlQuery tableCheck(db);
        tableCheck.prepare(QStringLiteral(
            "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?"));
        tableCheck.addBindValue(QStringLiteral("notes"));
        if (!tableCheck.exec() || !tableCheck.next()) {
            setError(error, QStringLiteral("数据库 schema 不完整: 缺少 notes 表"));
            return false;
        }
        tableCheck.finish();
        QSqlQuery metaCheck(db);
        metaCheck.prepare(QStringLiteral(
            "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?"));
        metaCheck.addBindValue(QStringLiteral("store_meta"));
        const bool hasMeta = metaCheck.exec() && metaCheck.next();
        metaCheck.finish();
        if (!hasMeta && !execute(db, metaSchemaSql(), QStringLiteral("无法创建元数据表"), error))
            return false;
        if (!db.transaction()) {
            setError(error, QStringLiteral("无法开始数据库迁移事务: %1")
                               .arg(db.lastError().text()));
            return false;
        }
        if (!ensureMemorySchema(db, error)) {
            db.rollback();
            return false;
        }
        tryEnsureMemoryFts(db);
        if (!migrateNotesSchema(db, version, error)) {
            db.rollback();
            return false;
        }
        if (!execute(db, QStringLiteral("PRAGMA user_version = 5"),
                     QStringLiteral("无法写入数据库版本"), error)) {
            db.rollback();
            return false;
        }
        if (!db.commit()) {
            setError(error, QStringLiteral("无法提交数据库迁移事务: %1")
                               .arg(db.lastError().text()));
            db.rollback();
            return false;
        }
        return true;
    }
    if (version != 0) {
        setError(error, QStringLiteral("不支持的数据库版本: %1").arg(version));
        return false;
    }

    const bool hadLegacyDirectory = QDir(store.notesDir()).exists();
    const QList<Note> legacyNotes = readLegacyNotes(store.notesDir());
    if (!db.transaction()) {
        setError(error, QStringLiteral("无法开始数据库迁移事务: %1")
                           .arg(db.lastError().text()));
        return false;
    }
    if (!execute(db, schemaSql(), QStringLiteral("无法创建 notes 表"), error)
        || !execute(db, metaSchemaSql(), QStringLiteral("无法创建元数据表"), error)
        || !ensureMemorySchema(db, error)) {
        db.rollback();
        return false;
    }
    tryEnsureMemoryFts(db);
    for (const Note &note : legacyNotes) {
        if (!upsertNote(db, note, error)) {
            db.rollback();
            return false;
        }
    }
    if (hadLegacyDirectory) {
        QSqlQuery pendingQuery(db);
        pendingQuery.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO store_meta (key, value) VALUES (?, ?)"));
        pendingQuery.addBindValue(QString::fromLatin1(kLegacyBackupPendingKey));
        pendingQuery.addBindValue(QStringLiteral("1"));
        if (!pendingQuery.exec()) {
            setError(error, QStringLiteral("无法记录旧便签备份状态: %1")
                               .arg(pendingQuery.lastError().text()));
            db.rollback();
            return false;
        }
    }
    if (!execute(db, QStringLiteral("PRAGMA user_version = 5"),
                 QStringLiteral("无法写入数据库版本"), error)) {
        db.rollback();
        return false;
    }
    if (!db.commit()) {
        setError(error, QStringLiteral("无法提交数据库迁移事务: %1")
                           .arg(db.lastError().text()));
        db.rollback();
        return false;
    }
    return true;
}

std::unique_ptr<SqliteConnection> openStoreDatabase(const NoteStore &store, QString *error,
                                                    QString *warning = nullptr)
{
    Paths::ensureDir(store.rootPath());
    auto connection = std::make_unique<SqliteConnection>(store.databasePath(), error);
    if (!connection->isOpen())
        return nullptr;
    if (!ensureSchema(store, connection->db(), error))
        return nullptr;
    QString backupWarning;
    if (!finishPendingLegacyBackup(store, connection->db(), &backupWarning)
        && backupWarning.isEmpty()) {
        backupWarning = QStringLiteral("旧便签备份尚未完成");
    }
    if (!backupWarning.isEmpty() && warning)
        *warning = backupWarning;
    return connection;
}

} // namespace

NoteStore::NoteStore(QString rootPath)
    : m_rootPath(rootPath.isEmpty() ? Paths::dataRoot() : std::move(rootPath))
{
    ensureLayout();
}

QString NoteStore::databasePath() const
{
    return m_rootPath + QStringLiteral("/dnote.db");
}

QString NoteStore::notesDir() const
{
    return m_rootPath + QStringLiteral("/notes");
}

QString NoteStore::attachmentsRoot() const
{
    return m_rootPath + QStringLiteral("/attachments");
}

QString NoteStore::attachmentDir(const QString &noteId) const
{
    if (!isValidNoteId(noteId))
        return QString();
    return attachmentsRoot() + QLatin1Char('/') + noteId;
}

QString NoteStore::noteFilePath(const QString &noteId) const
{
    if (!isValidNoteId(noteId))
        return QString();
    return notesDir() + QLatin1Char('/') + noteId + QStringLiteral(".json");
}

void NoteStore::ensureLayout() const
{
    Paths::ensureDir(m_rootPath);
    Paths::ensureDir(attachmentsRoot());
}

QList<Note> NoteStore::loadAll(QString *error) const
{
    if (error)
        error->clear();
    ensureLayout();
    QString backupWarning;
    std::unique_ptr<SqliteConnection> connection =
        openStoreDatabase(*this, error, &backupWarning);
    if (!connection)
        return {};
    QSqlQuery query(connection->db());
    if (!query.exec(QStringLiteral("SELECT %1 FROM notes ORDER BY id").arg(kNoteColumns))) {
        setError(error, QStringLiteral("读取便签失败: %1").arg(query.lastError().text()));
        return {};
    }
    QList<Note> notes;
    while (query.next()) {
        Note note;
        if (readNoteRow(query, &note))
            notes.append(note);
    }
    if (error && error->isEmpty() && !backupWarning.isEmpty())
        *error = backupWarning;
    return notes;
}

bool NoteStore::save(const Note &note, QString *error) const
{
    if (error)
        error->clear();
    if (noteFilePath(note.id).isEmpty()) {
        setError(error, QStringLiteral("便签 ID 无效"));
        return false;
    }
    ensureLayout();
    std::unique_ptr<SqliteConnection> connection = openStoreDatabase(*this, error);
    if (!connection)
        return false;
    return upsertNote(connection->db(), note, error);
}

bool NoteStore::remove(const Note &note, QString *error) const
{
    if (error)
        error->clear();
    if (noteFilePath(note.id).isEmpty()) {
        setError(error, QStringLiteral("便签 ID 无效"));
        return false;
    }
    ensureLayout();
    std::unique_ptr<SqliteConnection> connection = openStoreDatabase(*this, error);
    if (!connection)
        return false;
    QSqlQuery query(connection->db());
    query.prepare(QStringLiteral("DELETE FROM notes WHERE id = ?"));
    query.addBindValue(note.id);
    if (!query.exec()) {
        setError(error, QStringLiteral("删除便签失败: %1").arg(query.lastError().text()));
        return false;
    }
    const QString attachmentDirectory = attachmentDir(note.id);
    if (!attachmentDirectory.isEmpty() && isPathInside(attachmentsRoot(), attachmentDirectory)) {
        QDir directory(attachmentDirectory);
        if (directory.exists() && !directory.removeRecursively())
            qWarning() << "DNote: could not remove attachment directory" << attachmentDirectory;
    }
    return true;
}

bool NoteStore::removeAttachment(const QString &noteId, const QString &path, QString *error) const
{
    const QString directory = attachmentDir(noteId);
    if (directory.isEmpty() || path.isEmpty()) {
        setError(error, QStringLiteral("便签 ID 无效"));
        return false;
    }
    if (!QFile::exists(path))
        return true;
    if (!isPathInside(directory, path)) {
        setError(error, QStringLiteral("附件不属于该便签: %1").arg(path));
        return false;
    }
    if (!QFile::remove(path)) {
        setError(error, QStringLiteral("无法删除附件 %1").arg(path));
        return false;
    }
    return true;
}

QString NoteStore::addAttachment(const QString &noteId, const QString &sourcePath, QString *error) const
{
    const QFileInfo source(sourcePath);
    if (!source.exists() || !source.isFile()) {
        setError(error, QStringLiteral("文件不存在: %1").arg(sourcePath));
        return QString();
    }
    if (source.size() > MaxAttachmentBytes) {
        setError(error, QStringLiteral("文件超过 10MB 上限: %1").arg(sourcePath));
        return QString();
    }
    const QString directory = attachmentDir(noteId);
    if (directory.isEmpty()) {
        setError(error, QStringLiteral("便签 ID 无效"));
        return QString();
    }
    if (!Paths::ensureDir(directory)) {
        setError(error, QStringLiteral("无法创建附件目录: %1").arg(directory));
        return QString();
    }
    QString suffix = source.suffix();
    if (suffix.isEmpty())
        suffix = QStringLiteral("bin");
    const QString target = directory + QLatin1Char('/')
        + QUuid::createUuid().toString(QUuid::WithoutBraces)
        + QLatin1Char('.') + suffix;
    if (!QFile::copy(source.absoluteFilePath(), target)) {
        setError(error, QStringLiteral("无法复制附件到 %1").arg(target));
        return QString();
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    return target;
}

QString NoteStore::addImageAttachment(const QString &noteId, const QImage &image, QString *error) const
{
    if (image.isNull()) {
        setError(error, QStringLiteral("图片为空"));
        return QString();
    }
    if (image.sizeInBytes() > MaxAttachmentBytes) {
        setError(error, QStringLiteral("图片超过 10MB 上限"));
        return QString();
    }
    const QString directory = attachmentDir(noteId);
    if (directory.isEmpty()) {
        setError(error, QStringLiteral("便签 ID 无效"));
        return QString();
    }
    if (!Paths::ensureDir(directory)) {
        setError(error, QStringLiteral("无法创建附件目录: %1").arg(directory));
        return QString();
    }
    const QString target = directory + QLatin1Char('/')
        + QUuid::createUuid().toString(QUuid::WithoutBraces)
        + QStringLiteral(".png");
    if (!image.save(target, "PNG")) {
        setError(error, QStringLiteral("无法保存图片到 %1").arg(target));
        return QString();
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    return target;
}

QStringList NoteStore::referencedImages(const QString &html)
{
    static const QRegularExpression sources(
        QStringLiteral("<img\\b[^>]*\\bsrc\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"),
        QRegularExpression::CaseInsensitiveOption);

    QStringList paths;
    auto matches = sources.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const QString value = match.captured(2).isEmpty() ? match.captured(3) : match.captured(2);
        const QUrl url(value);
        if (!url.isLocalFile())
            continue;
        const QString local = url.toLocalFile();
        if (!local.isEmpty() && !paths.contains(local))
            paths.append(local);
    }
    return paths;
}

QStringList NoteStore::referencedAttachmentPaths(const QString &html,
                                                 const QString &contentJson) const
{
    QStringList paths = referencedImages(html);
    auto appendMedia = [&](const QString &value) {
        const QUrl url(value);
        if (url.scheme() != QLatin1String("dnote") || url.host() != QLatin1String("media"))
            return;
        const QString path = url.path();
        if (!path.startsWith(QLatin1Char('/'))
            || path.contains(QStringLiteral("..")) || path.contains(QLatin1Char('\\')))
            return;
        const QStringList parts = path.mid(1).split(QLatin1Char('/'));
        if (parts.size() != 2 || parts.at(0).isEmpty() || parts.at(1).isEmpty()
            || parts.at(0) == QLatin1String(".") || parts.at(1) == QLatin1String("."))
            return;
        const QString target = attachmentsRoot() + QLatin1Char('/') + parts.at(0)
            + QLatin1Char('/') + parts.at(1);
        if (!paths.contains(target))
            paths.append(target);
    };
    static const QRegularExpression sources(
        QStringLiteral("<img\\b[^>]*\\bsrc\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"),
        QRegularExpression::CaseInsensitiveOption);

    auto matches = sources.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        appendMedia(match.captured(2).isEmpty() ? match.captured(3) : match.captured(2));
    }

    static const QRegularExpression jsonMedia(
        QStringLiteral("\"src\"\\s*:\\s*\"(dnote://media/[^\"]+)\""));
    auto jsonMatches = jsonMedia.globalMatch(contentJson);
    while (jsonMatches.hasNext())
        appendMedia(jsonMatches.next().captured(1));
    return paths;
}
