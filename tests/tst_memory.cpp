#include <QtTest>

#include "ai/AiSelectionStore.h"
#include "memory/MemoryExtractor.h"
#include "memory/MemoryPrompts.h"
#include "memory/MemoryStore.h"
#include "model/Note.h"
#include "NoteStore.h"
#include "mockhttpserver.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QTimer>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUuid>

namespace {

void writeTextFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
    file.close();
}

void writeProviderConfig(const QString &path, quint16 port)
{
    QJsonObject options;
    options.insert(QStringLiteral("baseURL"),
                   QStringLiteral("http://127.0.0.1:%1/v1").arg(port));
    options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
    QJsonObject provider;
    provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
    provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
    provider.insert(QStringLiteral("options"), options);
    QJsonObject models;
    models.insert(QStringLiteral("model-a"), QJsonObject());
    provider.insert(QStringLiteral("models"), models);
    QJsonObject providers;
    providers.insert(QStringLiteral("good"), provider);
    QJsonObject root;
    root.insert(QStringLiteral("provider"), providers);
    writeTextFile(path, QJsonDocument(root).toJson(QJsonDocument::Compact));
}

void writeSelection(const QString &path, const QString &provider = QStringLiteral("good"),
                    const QString &model = QStringLiteral("model-a"))
{
    AiSelection selection;
    selection.provider = provider;
    selection.model = model;
    QString error;
    QVERIFY2(AiSelectionStore(path).save(selection, &error), qPrintable(error));
}

Note makeNote(const QString &text)
{
    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.createdAt = QDateTime::fromString(QStringLiteral("2026-12-21T10:00:00"),
                                           Qt::ISODate);
    note.updatedAt = note.createdAt;
    note.contentHtml = QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped());
    note.plainText = text;
    return note;
}

QString successForContent(const QString &content)
{
    return QString::fromUtf8(
        QJsonDocument(QJsonObject{{QStringLiteral("choices"),
                                   QJsonArray{QJsonObject{
                                       {QStringLiteral("message"),
                                        QJsonObject{{QStringLiteral("role"),
                                                     QStringLiteral("assistant")},
                                                    {QStringLiteral("content"), content}}}}}}})
            .toJson(QJsonDocument::Compact));
}

QString memoryResponseForRequestBody(const QByteArray &requestBody)
{
    const QJsonObject request = QJsonDocument::fromJson(requestBody).object();
    const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
    const QString userContent = messages.size() > 1
        ? messages.at(1).toObject().value(QStringLiteral("content")).toString()
        : QString();
    const QJsonObject payload = QJsonDocument::fromJson(userContent.toUtf8()).object();
    const QJsonArray notes = payload.value(QStringLiteral("notes")).toArray();
    QJsonArray results;
    for (const QJsonValue &value : notes) {
        const QJsonObject note = value.toObject();
        const QString key = note.value(QStringLiteral("note_id")).toString();
        const QString text = note.value(QStringLiteral("text")).toString();
        QJsonObject memory;
        memory.insert(QStringLiteral("kind"), QStringLiteral("fact"));
        memory.insert(QStringLiteral("title"), QStringLiteral("事实"));
        memory.insert(QStringLiteral("content"),
                      QStringLiteral("内容:") + key + QLatin1Char(':') + text.left(16));
        QJsonArray memories;
        memories.append(memory);
        QJsonObject entry;
        entry.insert(QStringLiteral("note_id"), key);
        entry.insert(QStringLiteral("summary"),
                     QStringLiteral("摘要:") + key + QLatin1Char(':') + text.left(8));
        entry.insert(QStringLiteral("event_time"), QStringLiteral("2026-12-21"));
        entry.insert(QStringLiteral("keywords"), QJsonArray{QStringLiteral("关键词")});
        entry.insert(QStringLiteral("memories"), memories);
        results.append(entry);
    }
    const QJsonObject root{{QStringLiteral("notes"), results}};
    const QString content = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return successForContent(content);
}

QStringList requestNoteKeys(const QByteArray &rawRequest)
{
    const int headerEnd = rawRequest.indexOf("\r\n\r\n");
    const QByteArray body =
        headerEnd >= 0 ? rawRequest.mid(headerEnd + 4) : rawRequest;
    const QJsonObject request = QJsonDocument::fromJson(body).object();
    const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
    if (messages.size() < 2)
        return {};
    const QString user = messages.at(1).toObject().value(QStringLiteral("content")).toString();
    const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
    QStringList keys;
    for (const QJsonValue &value : payload.value(QStringLiteral("notes")).toArray())
        keys.append(value.toObject().value(QStringLiteral("note_id")).toString());
    return keys;
}

} // namespace

class TestMemory : public QObject
{
    Q_OBJECT
private slots:
    void schemaMigrationPreservesNotesAndCreatesMemoryTables()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Note note = makeNote(QStringLiteral("迁移前的便签"));
        QVERIFY(store.save(note));

        // Simulate a version-1 database produced before memory tables existed.
        const QString connectionName = QStringLiteral("dnote_test_v1");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(store.databasePath());
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY2(query.exec(QStringLiteral("DROP TABLE memories")),
                     qPrintable(query.lastError().text()));
            QVERIFY2(query.exec(QStringLiteral("DROP TABLE note_processing")),
                     qPrintable(query.lastError().text()));
            QVERIFY2(query.exec(QStringLiteral("DROP TRIGGER IF EXISTS memories_fts_delete")),
                     qPrintable(query.lastError().text()));
            QVERIFY2(query.exec(QStringLiteral("DROP TABLE memories_fts")),
                     qPrintable(query.lastError().text()));
            QVERIFY2(query.exec(QStringLiteral("PRAGMA user_version = 1")),
                     qPrintable(query.lastError().text()));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);

        NoteStore upgraded(directory.path());
        QString error;
        const QList<Note> loaded = upgraded.loadAll(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().plainText, note.plainText);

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
            QVERIFY(query.exec(QStringLiteral(
                "SELECT name FROM sqlite_master WHERE type='table' "
                "AND name IN ('note_processing', 'memories', 'memories_fts') ORDER BY name")));
            QStringList tables;
            while (query.next())
                tables.append(query.value(0).toString());
            QCOMPARE(tables, (QStringList{QStringLiteral("memories"),
                                          QStringLiteral("memories_fts"),
                                          QStringLiteral("note_processing")}));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);
    }

    void storeTracksHashesReplacesMemoriesAndCascadesDeletes()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore notes(directory.path());
        Note note = makeNote(QStringLiteral("第一版内容"));
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());

        QCOMPARE(store.pendingNotes({note}).size(), 1);
        QVERIFY(store.isNotePending(note));
        const QString firstHash = MemoryStore::contentHash(note.plainText);

        MemoryItem episode;
        episode.kind = MemoryKind::Episode;
        episode.title = QStringLiteral("摘要");
        episode.content = QStringLiteral("第一版摘要");
        episode.eventTime = QStringLiteral("2026-12-21");
        episode.keywords = {QStringLiteral("测试"), QStringLiteral("记忆")};
        MemoryItem fact;
        fact.kind = MemoryKind::Fact;
        fact.title = QStringLiteral("事实");
        fact.content = QStringLiteral("第一版事实");
        const QDateTime now = QDateTime::currentDateTime();
        QString error;
        QVERIFY2(store.replaceNoteMemories(note.id, firstHash, {episode, fact}, now,
                                            kMemoryExtractorVersion, &error),
                 qPrintable(error));
        QVERIFY(!store.isNotePending(note));
        QVERIFY(store.pendingNotes({note}).isEmpty());
        const QList<MemoryItem> loaded = store.loadMemories(note.id, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(0).kind, MemoryKind::Episode);
        QCOMPARE(loaded.at(0).content, QStringLiteral("第一版摘要"));
        QCOMPARE(loaded.at(0).eventTime, QStringLiteral("2026-12-21"));
        QCOMPARE(loaded.at(0).keywords, (QStringList{QStringLiteral("测试"),
                                                     QStringLiteral("记忆")}));
        QCOMPARE(loaded.at(0).sourceHash, firstHash);
        QCOMPARE(loaded.at(1).kind, MemoryKind::Fact);

        const MemoryQuery query = parseMemoryQuery(QStringLiteral("2026年12月21日 摘要"),
                                                   QDate(2026, 12, 22));
        QCOMPARE(store.searchMemories(query).size(), 1);
        QCOMPARE(store.searchMemories(query).first().memory.id, store.loadMemories(note.id).first().id);

        // Edit the note -> dirty again; replacing memories removes old derived rows.
        note.plainText = QStringLiteral("第二版内容");
        QVERIFY(notes.save(note));
        QVERIFY(store.isNotePending(note));
        MemoryItem updated;
        updated.kind = MemoryKind::Preference;
        updated.title = QStringLiteral("新偏好");
        updated.content = QStringLiteral("第二版内容");
        const QString secondHash = MemoryStore::contentHash(note.plainText);
        QVERIFY(store.replaceNoteMemories(note.id, secondHash, {updated}, now,
                                          kMemoryExtractorVersion, &error));
        const QList<MemoryItem> replaced = store.loadMemories(note.id);
        QCOMPARE(replaced.size(), 1);
        QCOMPARE(replaced.first().kind, MemoryKind::Preference);
        QVERIFY(store.searchMemories(parseMemoryQuery(QStringLiteral("第一版"),
                                                      QDate(2026, 12, 22)))
                    .isEmpty());
        QCOMPARE(store.searchMemories(parseMemoryQuery(QStringLiteral("第二版内容"),
                                                       QDate(2026, 12, 22)))
                     .size(),
                 1);

        // A stale commit (DB text no longer matches sourceHash) is rejected.
        QString staleError;
        QVERIFY(!store.replaceNoteMemories(note.id, firstHash, {updated}, now,
                                           kMemoryExtractorVersion, &staleError));
        QVERIFY(staleError.contains(QStringLiteral("变化")));
        QCOMPARE(store.loadMemories(note.id).size(), 1);

        MemoryStats stats = store.stats({note});
        QCOMPARE(stats.totalNotes, 1);
        QCOMPARE(stats.extractedNotes, 1);
        QCOMPARE(stats.pendingNotes, 0);
        QCOMPARE(stats.memoryCount, 1);
        QVERIFY(stats.lastError.isEmpty());

        // A failure keeps the old hash and records the latest error.
        note.plainText = QStringLiteral("第三版内容");
        QVERIFY(notes.save(note));
        QVERIFY(store.recordFailure(note.id, QStringLiteral("网络不可用"), now, &error));
        QVERIFY(store.isNotePending(note));
        stats = store.stats({note});
        QCOMPARE(stats.pendingNotes, 1);
        QCOMPARE(stats.extractedNotes, 0);
        QCOMPARE(stats.lastError, QStringLiteral("网络不可用"));
        const QHash<QString, NoteProcessing> rows = store.processingRows(&error);
        QCOMPARE(rows.value(note.id).extractedHash, secondHash);
        QCOMPARE(rows.value(note.id).lastError, QStringLiteral("网络不可用"));

        // Deleting the note cascades its processing state, memories and FTS rows.
        QVERIFY(notes.remove(note, &error));
        QVERIFY(store.loadMemories(note.id).isEmpty());
        QVERIFY(store.processingRows().isEmpty());
        QCOMPARE(store.stats({}).memoryCount, 0);
        QVERIFY(store.searchMemories(parseMemoryQuery(QStringLiteral("第二版内容"),
                                                      QDate(2026, 12, 22)))
                    .isEmpty());
    }

    void migratesV2ToV3BackfillsFtsAndFallsBackWhenFtsMissing()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore notes(directory.path());
        Note note = makeNote(QStringLiteral("讨论 SQLite 存储迁移方案"));
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());
        MemoryItem memory;
        memory.kind = MemoryKind::Episode;
        memory.title = QStringLiteral("SQLite 存储迁移");
        memory.content = QStringLiteral("讨论了 SQLite 存储迁移方案");
        memory.eventTime = QStringLiteral("2026-12-21");
        memory.keywords = {QStringLiteral("SQLite"), QStringLiteral("存储迁移")};
        const QDateTime now = QDateTime::currentDateTime();
        QString error;
        QVERIFY2(store.replaceNoteMemories(note.id, MemoryStore::contentHash(note.plainText),
                                            {memory}, now, kMemoryExtractorVersion, &error),
                 qPrintable(error));

        const QString connectionName = QStringLiteral("dnote_test_v2_downgrade");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(notes.databasePath());
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec(QStringLiteral("DROP TRIGGER memories_fts_delete")));
            QVERIFY(query.exec(QStringLiteral("DROP TABLE memories_fts")));
            QVERIFY(query.exec(QStringLiteral(
                "DELETE FROM store_meta WHERE key = 'memory_fts_version'")));
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version = 2")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);

        NoteStore upgraded(directory.path());
        QVERIFY(upgraded.loadAll(&error).size() == 1);
        QVERIFY2(error.isEmpty(), qPrintable(error));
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
            QVERIFY(query.exec(QStringLiteral(
                "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'memories_fts'")));
            QVERIFY(query.next());
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);

        MemoryStore migrated(upgraded.databasePath());
        const MemoryQuery query =
            parseMemoryQuery(QStringLiteral("2026年12月21日 SQLite 存储迁移"),
                             QDate(2026, 12, 22));
        const QList<MemorySearchHit> hits = migrated.searchMemories(query);
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, note.id);
        QCOMPARE(hits.first().noteTitle, QStringLiteral("讨论 SQLite 存储迁移方案"));

        // If FTS5 is unavailable/missing, local keyword scan still works.
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(upgraded.databasePath());
            QVERIFY(db.open());
            QSqlQuery sql(db);
            QVERIFY(sql.exec(QStringLiteral("DROP TRIGGER memories_fts_delete")));
            QVERIFY(sql.exec(QStringLiteral("DROP TABLE memories_fts")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);
        QCOMPARE(migrated.searchMemories(query).size(), 1);
    }

    void migratesOldFtsTokenizerOnVersionMismatch()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore notes(directory.path());
        Note cpp = makeNote(QStringLiteral("C++ 模板笔记"));
        Note csharp = makeNote(QStringLiteral("C# 异步编程"));
        QVERIFY(notes.save(cpp));
        QVERIFY(notes.save(csharp));
        MemoryStore store(notes.databasePath());
        MemoryItem cppMemory;
        cppMemory.kind = MemoryKind::Episode;
        cppMemory.title = QStringLiteral("C++ 摘要");
        cppMemory.content = QStringLiteral("记录 C++ 模板");
        cppMemory.eventTime = QStringLiteral("2026-12-21");
        MemoryItem csharpMemory;
        csharpMemory.kind = MemoryKind::Episode;
        csharpMemory.title = QStringLiteral("C# 摘要");
        csharpMemory.content = QStringLiteral("记录 C# 异步");
        csharpMemory.eventTime = QStringLiteral("2026-12-20");
        QString error;
        QVERIFY2(store.replaceNoteMemories(cpp.id, MemoryStore::contentHash(cpp.plainText),
                                            {cppMemory}, QDateTime::currentDateTime(),
                                            kMemoryExtractorVersion, &error),
                 qPrintable(error));
        QVERIFY2(store.replaceNoteMemories(csharp.id,
                                            MemoryStore::contentHash(csharp.plainText),
                                            {csharpMemory}, QDateTime::currentDateTime(),
                                            kMemoryExtractorVersion, &error),
                 qPrintable(error));

        // Simulate a database created by an older build whose FTS table used
        // plain unicode61 and whose stored index version is older.
        const QString connectionName = QStringLiteral("dnote_test_old_fts");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(notes.databasePath());
            QVERIFY(db.open());
            QSqlQuery sql(db);
            QVERIFY(sql.exec(QStringLiteral("DROP TRIGGER memories_fts_delete")));
            QVERIFY(sql.exec(QStringLiteral("DROP TABLE memories_fts")));
            QVERIFY(sql.exec(QStringLiteral(
                "CREATE VIRTUAL TABLE memories_fts USING fts5("
                "memory_id UNINDEXED, note_id UNINDEXED, title_tokens, content_tokens, "
                "keywords_tokens, tokenize='unicode61')")));
            QVERIFY(sql.exec(QStringLiteral(
                "INSERT OR REPLACE INTO store_meta (key, value) "
                "VALUES ('memory_fts_version', '2')")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);

        MemoryStore migrated(notes.databasePath());
        const QDate today(2026, 12, 22);
        QList<MemorySearchHit> hits =
            migrated.searchMemories(parseMemoryQuery(QStringLiteral("C++"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, cpp.id);
        hits = migrated.searchMemories(parseMemoryQuery(QStringLiteral("C#"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, csharp.id);

        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        connectionName);
            db.setDatabaseName(notes.databasePath());
            QVERIFY(db.open());
            QSqlQuery sql(db);
            QVERIFY(sql.exec(QStringLiteral(
                "SELECT sql FROM sqlite_master WHERE type = 'table' AND name = 'memories_fts'")));
            QVERIFY(sql.next());
            QVERIFY(sql.value(0).toString().contains(QStringLiteral("tokenchars")));
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);
    }

    void promptsAndParserValidateModelOutput()
    {
        const QString prompt = memoryExtractionSystemPrompt();
        QVERIFY(prompt.contains(QStringLiteral("note_id")));
        QVERIFY(prompt.contains(QStringLiteral("summary")));
        QVERIFY(prompt.contains(QStringLiteral("event_time")));
        QVERIFY(prompt.contains(QStringLiteral("JSON")));
        QVERIFY(prompt.contains(QStringLiteral("location")));
        QVERIFY(prompt.contains(QStringLiteral("分类")));
        QVERIFY(prompt.contains(QStringLiteral("短文")));

        MemoryExtractionInput input;
        input.key = QStringLiteral("note-1#1");
        input.title = QStringLiteral("标题");
        input.location = QStringLiteral("英语");
        input.text = QStringLiteral("今天的会议\n讨论了记忆系统");
        input.createdAt = QDateTime::fromString(QStringLiteral("2026-12-21T10:00:00"),
                                                Qt::ISODate);
        input.chunkIndex = 0;
        input.chunkCount = 2;
        const QJsonObject payload =
            QJsonDocument::fromJson(memoryExtractionUserPayload({input}).toUtf8()).object();
        const QJsonArray notes = payload.value(QStringLiteral("notes")).toArray();
        QCOMPARE(notes.size(), 1);
        QCOMPARE(notes.at(0).toObject().value(QStringLiteral("note_id")).toString(),
                 QStringLiteral("note-1#1"));
        QCOMPARE(notes.at(0).toObject().value(QStringLiteral("location")).toString(),
                 QStringLiteral("英语"));
        QCOMPARE(notes.at(0).toObject().value(QStringLiteral("part")).toString(),
                 QStringLiteral("1/2"));

        const QString valid = QStringLiteral(
            "```json\n{\"notes\":[{\"note_id\":\"a\",\"summary\":\"摘要\","
            "\"event_time\":\"2026-12-21\",\"keywords\":[\"k1\",\"k1\",1],"
            "\"memories\":[{\"kind\":\"fact\",\"title\":\"事实\",\"content\":\"内容\"},"
            "{\"kind\":\"bad\",\"content\":\"应忽略\"},{\"kind\":\"preference\","
            "\"title\":\"偏好\",\"content\":\"喜欢简洁\"}]},"
            "{\"note_id\":\"unknown\",\"summary\":\"忽略\"}]}\n```");
        const MemoryParseResult parsed = parseMemoryExtractionResponse(
            valid, {QStringLiteral("a"), QStringLiteral("b")});
        QVERIFY2(parsed.ok, qPrintable(parsed.error));
        QVERIFY(parsed.entries.contains(QStringLiteral("a")));
        QVERIFY(!parsed.entries.contains(QStringLiteral("unknown")));
        const ParsedMemoryEntry entry = parsed.entries.value(QStringLiteral("a"));
        QCOMPARE(entry.summary, QStringLiteral("摘要"));
        QCOMPARE(entry.keywords, (QStringList{QStringLiteral("k1")}));
        QCOMPARE(entry.memories.size(), 2);
        QCOMPARE(entry.memories.at(0).kind, MemoryKind::Fact);
        QCOMPARE(entry.memories.at(1).kind, MemoryKind::Preference);

        const MemoryParseResult missingSummary =
            parseMemoryExtractionResponse(QStringLiteral("{\"notes\":[{\"note_id\":\"a\"}]}"),
                                          {QStringLiteral("a")});
        QVERIFY(missingSummary.ok);
        QVERIFY(!missingSummary.entries.contains(QStringLiteral("a")));

        const MemoryParseResult arrayResult = parseMemoryExtractionResponse(
            QStringLiteral("[{\"note_id\":\"a\",\"summary\":\"数组摘要\","
                           "\"keywords\":[],\"memories\":[]}]"),
            {QStringLiteral("a")});
        QVERIFY2(arrayResult.ok, qPrintable(arrayResult.error));
        QCOMPARE(arrayResult.entries.value(QStringLiteral("a")).summary,
                 QStringLiteral("数组摘要"));

        const MemoryParseResult malformed =
            parseMemoryExtractionResponse(QStringLiteral("not json"), {QStringLiteral("a")});
        QVERIFY(!malformed.ok);
        QVERIFY(!malformed.error.isEmpty());
    }

    void extractorSendsLocationAndReextractsVersionOneNotes()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note note = makeNote(QStringLiteral(
            "The sixth passage-What I choose.\n在数学考试中碰到很难的题，我们可以选择先跳过。"));
        note.location = QStringLiteral("英语");
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());
        MemoryItem oldMemory;
        oldMemory.kind = MemoryKind::Episode;
        oldMemory.title = QStringLiteral("旧摘要");
        oldMemory.content = QStringLiteral("数学考试相关内容");
        QString error;
        QVERIFY2(store.replaceNoteMemories(note.id, MemoryStore::contentHash(note.plainText),
                                            {oldMemory}, QDateTime::currentDateTime(), 1, &error),
                 qPrintable(error));
        // Extractor version 2 invalidates old derived memories so the note is
        // picked up automatically on the next organize trigger.
        QCOMPARE(kMemoryExtractorVersion, 2);
        QVERIFY(store.isNotePending(note));
        QCOMPARE(store.pendingNotes({note}).size(), 1);

        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({note});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 1);
        const QJsonObject request = requestJson(server);
        const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
        QVERIFY(messages.size() == 2);
        const QString systemPrompt =
            messages.at(0).toObject().value(QStringLiteral("content")).toString();
        QVERIFY(systemPrompt.contains(QStringLiteral("location")));
        QVERIFY(systemPrompt.contains(QStringLiteral("分类")));
        const QString user = messages.at(1).toObject()
                                 .value(QStringLiteral("content")).toString();
        const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
        const QJsonArray inputs = payload.value(QStringLiteral("notes")).toArray();
        QCOMPARE(inputs.size(), 1);
        const QJsonObject input = inputs.first().toObject();
        QCOMPARE(input.value(QStringLiteral("note_id")).toString(), note.id);
        QCOMPARE(input.value(QStringLiteral("location")).toString(), QStringLiteral("英语"));
        QCOMPARE(input.value(QStringLiteral("title")).toString(),
                 QStringLiteral("The sixth passage-What I choose."));

        QVERIFY(!store.isNotePending(note));
        const QList<MemoryItem> memories = store.loadMemories(note.id);
        QVERIFY(!memories.isEmpty());
        QVERIFY(!memories.first().content.contains(QStringLiteral("数学考试相关内容")));
        QVERIFY(memories.first().content.contains(QStringLiteral("摘要:")));
    }

    void extractorBatchesSkipsUnchangedAndReplacesOnEdit()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note first = makeNote(QStringLiteral("今天和导师讨论 SQLite 存储迁移"));
        Note second = makeNote(QStringLiteral("明天要带伞，天气预报有雨"));
        QVERIFY(notes.save(first));
        QVERIFY(notes.save(second));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);

        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 1);
        const QJsonObject request = requestJson(server);
        const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
        QVERIFY(messages.size() == 2);
        QCOMPARE(messages.at(0).toObject().value(QStringLiteral("role")).toString(),
                 QStringLiteral("system"));
        QVERIFY(messages.at(0).toObject().value(QStringLiteral("content")).toString()
                    .contains(QStringLiteral("个人记忆")));
        QVERIFY(store.pendingNotes({first, second}).isEmpty());
        QCOMPARE(store.stats({first, second}).extractedNotes, 2);
        QCOMPARE(store.loadMemories(first.id).size(), 2);
        QCOMPARE(store.loadMemories(second.id).size(), 2);
        QVERIFY(store.loadMemories(first.id).first().content.contains(first.id));

        // Unchanged notes are skipped without another request.
        server.requests.clear();
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 2, 1000);
        QCOMPARE(server.requests.size(), 0);

        // Editing one note extracts only that note and replaces its old memories.
        first.plainText = QStringLiteral("修改后的第一篇便签");
        QVERIFY(notes.save(first));
        server.requests.clear();
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 3, 3000);
        QCOMPARE(server.requests.size(), 1);
        QCOMPARE(store.loadMemories(first.id).size(), 2);
        QVERIFY(store.loadMemories(first.id).first().content.contains(first.id));
        QVERIFY(store.loadMemories(first.id).first().content.contains(QStringLiteral("修改后")));
        QVERIFY(store.pendingNotes({first, second}).isEmpty());
    }

    void extractorHandlesPartialFailureLongNotesAndRetry()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note first = makeNote(QStringLiteral("第一篇"));
        Note second = makeNote(QStringLiteral("第二篇"));
        QVERIFY(notes.save(first));
        QVERIFY(notes.save(second));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);

        int calls = 0;
        server.responder = [&](const QByteArray &body) {
            ++calls;
            const QJsonObject request = QJsonDocument::fromJson(body).object();
            const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
            const QString user = messages.at(1).toObject().value(QStringLiteral("content")).toString();
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            const QJsonArray inputNotes = payload.value(QStringLiteral("notes")).toArray();
            QJsonArray results;
            if (calls <= MemoryExtractor::kMaxAutoRetryRounds + 1) {
                // Initial attempt and every automatic retry omit the second note.
                bool foundFirst = false;
                for (const QJsonValue &value : inputNotes) {
                    const QString noteKey =
                        value.toObject().value(QStringLiteral("note_id")).toString();
                    if (noteKey == first.id) {
                        foundFirst = true;
                        break;
                    }
                }
                if (foundFirst) {
                    results.append(QJsonObject{
                        {QStringLiteral("note_id"), first.id},
                        {QStringLiteral("summary"), QStringLiteral("摘要") + first.id},
                        {QStringLiteral("event_time"), QJsonValue()},
                        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("测试")}},
                        {QStringLiteral("memories"), QJsonArray()}});
                }
            } else {
                for (const QJsonValue &value : inputNotes) {
                    const QString noteKey =
                        value.toObject().value(QStringLiteral("note_id")).toString();
                    results.append(QJsonObject{
                        {QStringLiteral("note_id"), noteKey},
                        {QStringLiteral("summary"), QStringLiteral("摘要") + noteKey},
                        {QStringLiteral("event_time"), QJsonValue()},
                        {QStringLiteral("keywords"), QJsonArray{QStringLiteral("测试")}},
                        {QStringLiteral("memories"), QJsonArray()}});
                }
            }
            const QString content = QString::fromUtf8(
                QJsonDocument(QJsonObject{{QStringLiteral("notes"), results}})
                    .toJson(QJsonDocument::Compact));
            return MockResponse{200, successForContent(content).toUtf8(), QByteArray(), 0};
        };

        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(),
                 MemoryExtractor::kMaxAutoRetryRounds + 1);
        QVERIFY(!store.isNotePending(first));
        QVERIFY(store.isNotePending(second));
        QVERIFY(store.processingRows().value(second.id).lastError.contains(QStringLiteral("有效")));
        QCOMPARE(store.loadMemories(second.id).size(), 0);

        // A manual retry after exhausting automatic retries picks up only the
        // failed note and clears its error on success.
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 2, 3000);
        QCOMPARE(server.requests.size(), MemoryExtractor::kMaxAutoRetryRounds + 2);
        QVERIFY(store.pendingNotes({first, second}).isEmpty());
        QCOMPARE(store.loadMemories(first.id).size(), 1);
        QCOMPARE(store.loadMemories(second.id).size(), 1);
        MemoryStats stats = store.stats({first, second});
        QCOMPARE(stats.pendingNotes, 0);
        QVERIFY(stats.lastError.isEmpty());

        // A long note is split into chunks and each chunk is summarized.
        const QString emoji = QStringLiteral("😀");
        QString longText = QString(9999, QLatin1Char('a')) + emoji
            + QString(15000, QLatin1Char('b'));
        Note longNote = makeNote(longText);
        QVERIFY(notes.save(longNote));
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        server.requests.clear();
        QSignalSpy longFinished(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({longNote});
        QTRY_COMPARE_WITH_TIMEOUT(longFinished.count(), 1, 8000);
        QVERIFY(!store.isNotePending(longNote));
        // Chunks 2 and 3 fit in the second request, so the long note splits
        // across two serial batches while preserving chunk order.
        QCOMPARE(server.requests.size(), 2);
        QList<int> batchSizes;
        for (const QByteArray &request : server.requests) {
            QVERIFY(!request.contains("\xef\xbf\xbd"));
            const int headerEnd = request.indexOf("\r\n\r\n");
            const QByteArray bodyBytes =
                headerEnd >= 0 ? request.mid(headerEnd + 4) : request;
            const QJsonObject body = QJsonDocument::fromJson(bodyBytes).object();
            const QJsonArray messages = body.value(QStringLiteral("messages")).toArray();
            const QString user = messages.at(1).toObject()
                                     .value(QStringLiteral("content")).toString();
            QVERIFY(user.size() <= 18000);
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            batchSizes.append(payload.value(QStringLiteral("notes")).toArray().size());
        }
        QCOMPARE(batchSizes, (QList<int>{1, 2}));
        const QList<MemoryItem> longMemories = store.loadMemories(longNote.id);
        QVERIFY(longMemories.size() >= 6);
        bool hasChunkTitle = false;
        for (const MemoryItem &item : longMemories) {
            if (item.title.contains(QStringLiteral("/3")))
                hasChunkTitle = true;
        }
        QVERIFY(hasChunkTitle);

        // More than eight pieces in one pass are sent as multiple serial batches.
        QList<Note> many;
        for (int i = 0; i < 9; ++i) {
            Note note = makeNote(QStringLiteral("批量便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        server.requests.clear();
        const int beforeMany = longFinished.count();
        extractor.extractNotes(many);
        QTRY_COMPARE_WITH_TIMEOUT(longFinished.count(), beforeMany + 1, 5000);
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(store.pendingNotes(many).isEmpty());
        QCOMPARE(store.loadMemories(many.first().id).size(), 2);
    }

    void extractorUsesDatabaseTruthAndDropsDeletedOrStaleNotes()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note disk = makeNote(QStringLiteral("磁盘中的内容"));
        QVERIFY(notes.save(disk));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        // A queued snapshot that was not persisted must not be sent; DB wins.
        Note unsaved = disk;
        unsaved.plainText = QStringLiteral("未保存的内容");
        extractor.extractNotes({unsaved});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 1);
        const QString requestBody = QString::fromUtf8(server.lastRequestBody);
        QVERIFY(requestBody.contains(QStringLiteral("磁盘中的内容")));
        QVERIFY(!requestBody.contains(QStringLiteral("未保存的内容")));
        QVERIFY(store.loadMemories(disk.id).first().content.contains(QStringLiteral("磁盘")));
        QVERIFY(!store.isNotePending(disk));

        // Changing the note while a request is in flight rejects the stale
        // commit and processes the newer snapshot queued during the request.
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 250};
        };
        Note v1 = makeNote(QStringLiteral("版本一的内容"));
        QVERIFY(notes.save(v1));
        server.requests.clear();
        const int beforeV1 = finishedSpy.count();
        extractor.extractNotes({v1});
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 2000);
        Note v2 = v1;
        v2.plainText = QStringLiteral("版本二的内容");
        QVERIFY(notes.save(v2));
        extractor.extractNotes({v2});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), beforeV1 + 1, 4000);
        QCOMPARE(server.requests.size(), 2);
        const QList<MemoryItem> v2Memories = store.loadMemories(v1.id);
        QVERIFY(!v2Memories.isEmpty());
        QCOMPARE(v2Memories.first().sourceHash, MemoryStore::contentHash(v2.plainText));
        QVERIFY(v2Memories.first().content.contains(QStringLiteral("版本二")));
        QVERIFY(!store.isNotePending(v2));

        // A note deleted while waiting in the queue is never sent.
        QList<Note> many;
        for (int i = 0; i < 9; ++i) {
            Note note = makeNote(QStringLiteral("队列便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        server.requests.clear();
        const int beforeDeleted = finishedSpy.count();
        extractor.extractNotes(many);
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 2000);
        QVERIFY(notes.remove(many.constLast()));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), beforeDeleted + 1, 4000);
        QCOMPARE(server.requests.size(), 1);
        QVERIFY(store.loadMemories(many.constLast().id).isEmpty());
        QVERIFY(!store.isNotePending(many.first()));
    }

    void extractorCancelAndDestructorAbortSilently()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 250};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);
        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note note = makeNote(QStringLiteral("取消抽取测试"));
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());

        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({note});
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 2000);
        extractor.cancelAll();
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 1000);
        QVERIFY(store.isNotePending(note));
        QVERIFY(store.loadMemories(note.id).isEmpty());
        QTest::qWait(320);
        QVERIFY(store.loadMemories(note.id).isEmpty());
        QCOMPARE(server.requests.size(), 1);

        // Destroying an extractor with an in-flight request is also safe.
        {
            MemoryExtractor scoped(&store);
            scoped.setOpenCodeConfigPath(configPath);
            scoped.setSelectionStorePath(selectionPath);
            scoped.extractNotes({note});
            QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 2, 2000);
        }
        QTest::qWait(320);
        QVERIFY(store.isNotePending(note));
        QVERIFY(store.loadMemories(note.id).isEmpty());

        Note forgotten = makeNote(QStringLiteral("忘记的便签"));
        QVERIFY(notes.save(forgotten));
        server.requests.clear();
        QSignalSpy forgottenSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({forgotten});
        extractor.forgetNote(forgotten.id);
        QTRY_COMPARE_WITH_TIMEOUT(forgottenSpy.count(), 1, 1000);
        QCOMPARE(server.requests.size(), 0);
        QVERIFY(store.isNotePending(forgotten));
        QVERIFY(store.loadMemories(forgotten.id).isEmpty());
    }

    void extractorHandlesFatalErrorsEmptyNotesAndMissingConfigSilently()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note first = makeNote(QStringLiteral("第一篇"));
        Note second = makeNote(QStringLiteral("第二篇"));
        Note empty = makeNote(QStringLiteral("   "));
        QVERIFY(notes.save(first));
        QVERIFY(notes.save(second));
        QVERIFY(notes.save(empty));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);

        // HTTP 500 aborts each attempt, triggers bounded automatic retries and
        // leaves notes pending with the recorded error after the budget.
        server.response = MockResponse{500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"),
                                       QByteArray(), 0};
        QSignalSpy failedSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 3000);
        QVERIFY(store.isNotePending(first));
        QVERIFY(store.isNotePending(second));
        QVERIFY(!store.processingRows().value(first.id).lastError.isEmpty());
        QCOMPARE(server.requests.size(), MemoryExtractor::kMaxAutoRetryRounds + 1);

        // Manual retry with a valid model response succeeds for both.
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 2, 3000);
        QCOMPARE(server.requests.size(), MemoryExtractor::kMaxAutoRetryRounds + 2);
        QVERIFY(store.pendingNotes({first, second}).isEmpty());

        // Empty notes are marked processed locally without a request.
        server.requests.clear();
        extractor.extractNotes({empty});
        QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 3, 1000);
        QCOMPARE(server.requests.size(), 0);
        QVERIFY(!store.isNotePending(empty));
        QVERIFY(store.loadMemories(empty.id).isEmpty());

        // Missing OpenCode selection is silent: no request, pending notes get
        // last_error while already extracted notes are not polluted.
        Note third = makeNote(QStringLiteral("未配置时保留待整理"));
        Note fourth = makeNote(QStringLiteral("未配置时第二篇待整理"));
        QVERIFY(notes.save(third));
        QVERIFY(notes.save(fourth));
        MemoryExtractor unconfigured(&store);
        unconfigured.setOpenCodeConfigPath(directory.path() + QStringLiteral("/missing.json"));
        unconfigured.setSelectionStorePath(directory.path() + QStringLiteral("/missing.json"));
        QSignalSpy unconfiguredSpy(&unconfigured, &MemoryExtractor::finished);
        unconfigured.extractNotes({first, second, third, fourth});
        QTRY_COMPARE_WITH_TIMEOUT(unconfiguredSpy.count(), 1, 1000);
        QVERIFY(store.isNotePending(third));
        QVERIFY(store.isNotePending(fourth));
        QCOMPARE(server.requests.size(), 0);
        QVERIFY(store.processingRows().value(third.id).lastError
                    .contains(QStringLiteral("选择")));
        QVERIFY(store.processingRows().value(fourth.id).lastError
                    .contains(QStringLiteral("选择")));
        QVERIFY(store.processingRows().value(first.id).lastError.isEmpty());
        QVERIFY(store.processingRows().value(second.id).lastError.isEmpty());
        QVERIFY(store.stats({third, fourth}).lastError.contains(QStringLiteral("选择")));
    }

    void extractorAutoRetriesRetryableErrorUntilSuccess()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        int calls = 0;
        server.responder = [&](const QByteArray &body) {
            ++calls;
            if (calls == 1) {
                return MockResponse{500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"),
                                    QByteArray(), 0};
            }
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note first = makeNote(QStringLiteral("自动重试第一篇"));
        Note second = makeNote(QStringLiteral("自动重试第二篇"));
        QVERIFY(notes.save(first));
        QVERIFY(notes.save(second));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);

        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes({first, second});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QVERIFY(!extractor.isActive());
        QCOMPARE(calls, 2);
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(store.pendingNotes({first, second}).isEmpty());
        QCOMPARE(store.loadMemories(first.id).size(), 2);
        QCOMPARE(store.loadMemories(second.id).size(), 2);
        const MemoryStats stats = store.stats({first, second});
        QCOMPARE(stats.extractedNotes, 2);
        QCOMPARE(stats.pendingNotes, 0);
        QVERIFY(stats.lastError.isEmpty());
    }

    void extractorKeepsMainThreadResponsiveWhileExtracting()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 500};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note note = makeNote(QStringLiteral("后台线程响应测试"));
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        QElapsedTimer callTimer;
        callTimer.start();
        extractor.extractNotes({note});
        QVERIFY2(callTimer.elapsed() < 500,
                 qPrintable(QStringLiteral("extractNotes blocked: %1 ms").arg(callTimer.elapsed())));
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 1500);
        QVERIFY(extractor.isActive());

        // The UI thread event loop remains responsive while the delayed model
        // response is still pending in the worker thread.
        QElapsedTimer timer;
        timer.start();
        QEventLoop loop;
        QTimer::singleShot(50, &loop, &QEventLoop::quit);
        loop.exec();
        QVERIFY2(timer.elapsed() < 300,
                 qPrintable(QStringLiteral("main loop stalled: %1 ms").arg(timer.elapsed())));
        QVERIFY(extractor.isActive());

        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QVERIFY(!extractor.isActive());
        QVERIFY(!store.isNotePending(note));
        QVERIFY(store.loadMemories(note.id).size() == 2);
    }

    void extractorKeepsSmallPendingBacklogSerial()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 500};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        QList<Note> all;
        for (int i = 0; i < 15; ++i) {
            Note note = makeNote(QStringLiteral("小积压便签 %1").arg(i));
            QVERIFY(notes.save(note));
            all.append(note);
        }
        MemoryStore store(notes.databasePath());
        MemoryItem existing;
        existing.kind = MemoryKind::Episode;
        existing.title = QStringLiteral("已有摘要");
        existing.content = QStringLiteral("已整理");
        QString error;
        for (int i = 0; i < 6; ++i) {
            QVERIFY2(store.replaceNoteMemories(all.at(i).id,
                                               MemoryStore::contentHash(all.at(i).plainText),
                                               {existing}, QDateTime::currentDateTime(),
                                               kMemoryExtractorVersion, &error),
                     qPrintable(error));
        }
        // Nine pending notes still require two batches, but stay below the
        // multi-agent threshold even though the queued note list has 15 entries.
        QCOMPARE(store.pendingNotes(all).size(), 9);
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy changedSpy(&extractor, &MemoryExtractor::changed);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);
        extractor.extractNotes(all);
        QTRY_VERIFY_WITH_TIMEOUT(extractor.isActive(), 1000);
        QTRY_VERIFY_WITH_TIMEOUT(changedSpy.count() >= 1, 1000);
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 300);
        QTest::qWait(100);
        QCOMPARE(server.requests.size(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 4000);
        QVERIFY(!extractor.isActive());
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(store.pendingNotes(all).isEmpty());
        QCOMPARE(store.loadMemories(all.first().id).size(), 1);
        QCOMPARE(store.loadMemories(all.last().id).size(), 2);
    }

    void extractorUsesMultipleAgentsForLargeBacklog()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 800};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        QList<Note> many;
        for (int i = 0; i < MemoryExtractor::kMultiAgentThreshold; ++i) {
            Note note = makeNote(QStringLiteral("协同比便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes(many);
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 2, 500);
        QCOMPARE(finishedSpy.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(store.pendingNotes(many).isEmpty());
        QCOMPARE(store.memoryCount(), many.size() * 2);
    }

    void extractorMultiAgentCapsConcurrencyAndSchedulesDynamically()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 800};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        QList<Note> many;
        const int batchCount = MemoryExtractor::kMaxConcurrentAgents + 1;
        const int noteCount = MemoryExtractor::kMaxConcurrentAgents * 8 + 1;
        for (int i = 0; i < noteCount; ++i) {
            Note note = makeNote(QStringLiteral("并发上限便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes(many);
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(),
                                  MemoryExtractor::kMaxConcurrentAgents, 1000);
        QCOMPARE(server.requests.size(), MemoryExtractor::kMaxConcurrentAgents);
        QTest::qWait(100);
        QCOMPARE(server.requests.size(), MemoryExtractor::kMaxConcurrentAgents);
        QCOMPARE(finishedSpy.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 8000);
        // kMaxConcurrentAgents full batches plus one tail batch are sent with
        // the configured concurrency ceiling and dynamic refill.
        QCOMPARE(server.requests.size(), batchCount);
        QVERIFY(store.pendingNotes(many).isEmpty());
        QSet<QString> uniqueKeys;
        int totalKeys = 0;
        for (const QByteArray &rawRequest : server.requests) {
            for (const QString &key : requestNoteKeys(rawRequest)) {
                uniqueKeys.insert(key);
                ++totalKeys;
            }
        }
        QCOMPARE(totalKeys, noteCount);
        QCOMPARE(uniqueKeys.size(), noteCount);
    }

    void extractorMultiAgentIsolatesParseFailureAndAutoRetries()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        QList<Note> many;
        for (int i = 0; i < MemoryExtractor::kMultiAgentThreshold; ++i) {
            Note note = makeNote(QStringLiteral("并发故障便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        bool failedFirstBatch = false;
        int calls = 0;
        server.responder = [&](const QByteArray &body) {
            ++calls;
            const QJsonObject request = QJsonDocument::fromJson(body).object();
            const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
            const QString user =
                messages.at(1).toObject().value(QStringLiteral("content")).toString();
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            const QJsonArray inputNotes = payload.value(QStringLiteral("notes")).toArray();
            bool containsFirst = false;
            for (const QJsonValue &value : inputNotes) {
                if (value.toObject().value(QStringLiteral("note_id")).toString()
                    == many.first().id) {
                    containsFirst = true;
                    break;
                }
            }
            if (containsFirst && !failedFirstBatch) {
                failedFirstBatch = true;
                return MockResponse{200,
                                    successForContent(QStringLiteral("not json")).toUtf8(),
                                    QByteArray(), 0};
            }
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes(many);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 4000);
        QVERIFY(failedFirstBatch);
        QCOMPARE(server.requests.size(), 3);
        QCOMPARE(calls, 3);
        const int firstBatchSize = requestNoteKeys(server.requests.at(0)).size();
        const int secondBatchSize = requestNoteKeys(server.requests.at(1)).size();
        QVERIFY((firstBatchSize == 8 && secondBatchSize == 2)
                || (firstBatchSize == 2 && secondBatchSize == 8));
        // Only the eight failed notes were retried; the already committed
        // batch was skipped and all notes are complete with no error left.
        QCOMPARE(requestNoteKeys(server.requests.at(2)).size(), 8);
        QVERIFY(store.pendingNotes(many).isEmpty());
        const MemoryStats stats = store.stats(many);
        QCOMPARE(stats.extractedNotes, many.size());
        QCOMPARE(stats.pendingNotes, 0);
        QVERIFY(stats.lastError.isEmpty());
        QCOMPARE(store.memoryCount(), many.size() * 2);
    }

    void extractorRetryableFailureIsolatesConcurrentBatch()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QList<Note> many;
        bool failedFirstBatch = false;
        server.responder = [&](const QByteArray &body) {
            const QJsonObject request = QJsonDocument::fromJson(body).object();
            const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
            const QString user =
                messages.at(1).toObject().value(QStringLiteral("content")).toString();
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            bool containsFirst = false;
            for (const QJsonValue &value : payload.value(QStringLiteral("notes")).toArray()) {
                if (value.toObject().value(QStringLiteral("note_id")).toString()
                    == many.first().id) {
                    containsFirst = true;
                    break;
                }
            }
            if (containsFirst && !failedFirstBatch) {
                failedFirstBatch = true;
                return MockResponse{500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"),
                                    QByteArray(), 0};
            }
            // Keep the healthy batch in flight while the failed batch's error
            // callback runs; isolation must let it finish without cancellation.
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 150};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        for (int i = 0; i < MemoryExtractor::kMultiAgentThreshold; ++i) {
            Note note = makeNote(QStringLiteral("隔离重试便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes(many);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QVERIFY(failedFirstBatch);
        // Two initial batches + one retry of the failed batch only. The healthy
        // concurrent batch was not cancelled or resent.
        QCOMPARE(server.requests.size(), 3);
        QVERIFY(store.pendingNotes(many).isEmpty());
        QCOMPARE(store.memoryCount(), many.size() * 2);
        QSet<QString> healthyKeys;
        for (const QByteArray &rawRequest : server.requests) {
            const QStringList keys = requestNoteKeys(rawRequest);
            if (keys.size() == 2) {
                for (const QString &key : keys)
                    healthyKeys.insert(key);
            }
        }
        QCOMPARE(healthyKeys.size(), 2);
        for (const QByteArray &rawRequest : server.requests) {
            for (const QString &key : requestNoteKeys(rawRequest)) {
                if (healthyKeys.contains(key))
                    QCOMPARE(rawRequest.count(key.toUtf8()), 1);
            }
        }
        int totalKeys = 0;
        for (const QByteArray &rawRequest : server.requests) {
            for (const QString &key : requestNoteKeys(rawRequest)) {
                Q_UNUSED(key);
                ++totalKeys;
            }
        }
        QCOMPARE(totalKeys, 8 * 2 + 2);
    }

    void extractorRetriesContinueAfterProgress()
    {
        QCOMPARE(MemoryExtractor::kMaxAutoRetryRounds, 5);
        QCOMPARE(MemoryExtractor::kDefaultRetryBaseDelayMs, 2000);

        MockHttpServer server;
        QVERIFY(server.listen());
        QList<Note> many;
        int calls = 0;
        server.responder = [&](const QByteArray &body) {
            ++calls;
            if (calls == 1) {
                return MockResponse{500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"),
                                    QByteArray(), 0};
            }
            // Each retry succeeds for exactly one more note than the previous
            // one, leaving the remaining notes pending. Only resetting the
            // consecutive no-progress counter on each commit makes all eight
            // retries happen; without reset the budget ends after request 6.
            const int allowedIndex = calls - 2;
            QJsonArray results;
            if (allowedIndex >= 0 && allowedIndex < many.size()) {
                QJsonArray memories;
                memories.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("fact")},
                                            {QStringLiteral("title"), QStringLiteral("事实")},
                                            {QStringLiteral("content"), QStringLiteral("内容")}});
                results.append(QJsonObject{
                    {QStringLiteral("note_id"), many.at(allowedIndex).id},
                    {QStringLiteral("summary"), QStringLiteral("摘要")},
                    {QStringLiteral("event_time"), QJsonValue()},
                    {QStringLiteral("keywords"), QJsonArray{QStringLiteral("关键词")}},
                    {QStringLiteral("memories"), memories}});
            }
            const QString content = QString::fromUtf8(
                QJsonDocument(QJsonObject{{QStringLiteral("notes"), results}})
                    .toJson(QJsonDocument::Compact));
            return MockResponse{200, successForContent(content).toUtf8(), QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        // Eight pending notes stay in serial mode (one batch per request).
        for (int i = 0; i < 8; ++i) {
            Note note = makeNote(QStringLiteral("进展重试便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes(many);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 5000);
        QCOMPARE(calls, 9);
        QCOMPARE(server.requests.size(), 9);
        QVERIFY(store.pendingNotes(many).isEmpty());
        const MemoryStats stats = store.stats(many);
        QCOMPARE(stats.extractedNotes, many.size());
        QCOMPARE(stats.pendingNotes, 0);
        QVERIFY(stats.lastError.isEmpty());
        QCOMPARE(store.memoryCount(), many.size() * 2);
    }

    void extractorIgnoresStaleGenerationChunksWhenRetried()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note longNote = makeNote(QStringLiteral("OLD-") + QString(11000, QLatin1Char('x'))
                                 + QString(14000, QLatin1Char('y')));
        QVERIFY(notes.save(longNote));
        QList<Note> many;
        many.append(longNote);
        for (int i = 0; i < 9; ++i) {
            Note note = makeNote(QStringLiteral("普通并发便签 %1").arg(i));
            QVERIFY(notes.save(note));
            many.append(note);
        }
        bool failedOldFirst = false;
        server.responder = [&](const QByteArray &body) {
            const QJsonObject request = QJsonDocument::fromJson(body).object();
            const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
            const QString user =
                messages.at(1).toObject().value(QStringLiteral("content")).toString();
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            bool firstOld = false;
            bool firstNew = false;
            bool oldChunk = false;
            bool newChunk = false;
            for (const QJsonValue &value : payload.value(QStringLiteral("notes")).toArray()) {
                const QJsonObject input = value.toObject();
                const QString key = input.value(QStringLiteral("note_id")).toString();
                if (!key.startsWith(longNote.id))
                    continue;
                const QString text = input.value(QStringLiteral("text")).toString();
                if (text.startsWith(QStringLiteral("OLD-")))
                    firstOld = true;
                else if (text.startsWith(QStringLiteral("NEW-")))
                    firstNew = true;
                else if (text.startsWith(QString(16, QLatin1Char('x')))
                         || text.startsWith(QString(16, QLatin1Char('y'))))
                    oldChunk = true;
                else if (text.startsWith(QString(16, QLatin1Char('p')))
                         || text.startsWith(QString(16, QLatin1Char('q'))))
                    newChunk = true;
            }
            if (firstOld && !failedOldFirst) {
                failedOldFirst = true;
                return MockResponse{500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"),
                                    QByteArray(), 0};
            }
            if (oldChunk)
                return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                    QByteArray(), 500};
            if (firstNew || newChunk)
                return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                    QByteArray(), 800};
            // Keep regular batches pending so the 10-note backlog stays over
            // the multi-agent threshold when the edited note is queued.
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 900};
        };
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes(many);
        QTRY_VERIFY_WITH_TIMEOUT(server.requests.size() >= 3, 2000);
        QTRY_VERIFY_WITH_TIMEOUT(
            !store.processingRows().value(longNote.id).lastError.isEmpty(), 2000);
        QVERIFY(failedOldFirst);

        // Edit the long note while an old-generation chunk batch is still in
        // flight, then queue the new generation before the old response lands.
        Note edited = longNote;
        edited.plainText = QStringLiteral("NEW-") + QString(11000, QLatin1Char('p'))
            + QString(14000, QLatin1Char('q'));
        edited.updatedAt = QDateTime::currentDateTime();
        QVERIFY(notes.save(edited));
        extractor.extractNotes({edited});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 6000);
        QCOMPARE(server.requests.size(), 5);
        QVERIFY(store.pendingNotes(notes.loadAll()).isEmpty());
        const QList<MemoryItem> memories = store.loadMemories(longNote.id);
        QVERIFY(memories.size() >= 6);
        for (const MemoryItem &item : memories) {
            QVERIFY(!item.content.contains(QString(16, QLatin1Char('x'))));
            QVERIFY(!item.content.contains(QString(16, QLatin1Char('y'))));
        }
        const MemoryStats stats = store.stats({edited});
        QCOMPARE(stats.pendingNotes, 0);
        QVERIFY(stats.lastError.isEmpty());
    }

    void extractorDoesNotAutoRetryNonRetryableErrors()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.response = MockResponse{401, QByteArrayLiteral("{\"error\":{\"message\":\"denied\"}}"),
                                       QByteArray(), 0};
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note note = makeNote(QStringLiteral("鉴权失败不自动重试"));
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(5);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes({note});
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 1000);
        QCOMPARE(server.requests.size(), 1);
        QVERIFY(store.isNotePending(note));
        QVERIFY(store.processingRows().value(note.id).lastError.contains(QStringLiteral("认证")));
        QTest::qWait(50);
        QCOMPARE(server.requests.size(), 1);
        QCOMPARE(finishedSpy.count(), 1);
    }

    void extractorCancelDuringAutoRetryStopsTimer()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.response = MockResponse{500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"),
                                       QByteArray(), 0};
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note note = makeNote(QStringLiteral("重试等待中取消"));
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(500);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes({note});
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 1000);
        QTRY_VERIFY_WITH_TIMEOUT(
            !store.processingRows().value(note.id).lastError.isEmpty(), 1000);
        QCOMPARE(finishedSpy.count(), 0);
        QVERIFY(extractor.isActive());
        extractor.cancelAll();
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 500);
        QVERIFY(!extractor.isActive());
        QTest::qWait(650);
        QCOMPARE(server.requests.size(), 1);
        QCOMPARE(finishedSpy.count(), 1);
        QVERIFY(store.isNotePending(note));
        QVERIFY(store.loadMemories(note.id).isEmpty());
    }

    void extractorForgetsNoteDuringAutoRetry()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        int calls = 0;
        server.responder = [&](const QByteArray &body) {
            ++calls;
            if (calls == 1) {
                return MockResponse{500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"),
                                    QByteArray(), 0};
            }
            return MockResponse{200, memoryResponseForRequestBody(body).toUtf8(),
                                QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note first = makeNote(QStringLiteral("重试队列保留"));
        Note forgotten = makeNote(QStringLiteral("重试队列忘记"));
        QVERIFY(notes.save(first));
        QVERIFY(notes.save(forgotten));
        MemoryStore store(notes.databasePath());
        MemoryExtractor extractor(&store);
        extractor.setOpenCodeConfigPath(configPath);
        extractor.setSelectionStorePath(selectionPath);
        extractor.setRetryBaseDelayMs(300);
        QSignalSpy finishedSpy(&extractor, &MemoryExtractor::finished);

        extractor.extractNotes({first, forgotten});
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 1000);
        QTRY_VERIFY_WITH_TIMEOUT(
            !store.processingRows().value(forgotten.id).lastError.isEmpty(), 1000);
        extractor.forgetNote(forgotten.id);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 2);
        const QStringList retryKeys = requestNoteKeys(server.requests.at(1));
        QCOMPARE(retryKeys, QStringList{first.id});
        QVERIFY(!store.isNotePending(first));
        QVERIFY(store.loadMemories(first.id).size() == 2);
        QVERIFY(store.isNotePending(forgotten));
        QVERIFY(store.loadMemories(forgotten.id).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestMemory)
#include "tst_memory.moc"
