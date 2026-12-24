#include <QtTest>

#include "ai/AiSelectionStore.h"
#include "memory/MemoryQuery.h"
#include "memory/MemoryRecall.h"
#include "memory/MemoryStore.h"
#include "model/Note.h"
#include "NoteStore.h"
#include "mockhttpserver.h"

#include <QDate>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>

namespace {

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
    QJsonObject root;
    root.insert(QStringLiteral("provider"),
                QJsonObject{{QStringLiteral("good"), provider}});
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.close();
}

void writeSelection(const QString &path)
{
    AiSelection selection;
    selection.provider = QStringLiteral("good");
    selection.model = QStringLiteral("model-a");
    QString error;
    QVERIFY2(AiSelectionStore(path).save(selection, &error), qPrintable(error));
}

Note makeNote(const QString &text, const QDateTime &createdAt = QDateTime())
{
    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.createdAt = createdAt.isValid()
        ? createdAt
        : QDateTime::fromString(QStringLiteral("2026-12-21T10:00:00"), Qt::ISODate);
    note.updatedAt = note.createdAt;
    note.contentHtml = QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped());
    note.plainText = text;
    return note;
}

MemoryItem makeEpisode(const QString &content, const QString &eventTime,
                       const QStringList &keywords = {})
{
    MemoryItem item;
    item.kind = MemoryKind::Episode;
    item.title = QStringLiteral("摘要");
    item.content = content;
    item.eventTime = eventTime;
    item.keywords = keywords;
    return item;
}

void addMemory(MemoryStore *store, const QString &noteId, const QString &plainText,
               const MemoryItem &memory)
{
    QString error;
    QVERIFY2(store->replaceNoteMemories(noteId, MemoryStore::contentHash(plainText),
                                        {memory}, QDateTime::currentDateTime(),
                                        kMemoryExtractorVersion, &error),
             qPrintable(error));
}

QJsonObject requestJson(const QByteArray &rawRequest)
{
    const int headerEnd = rawRequest.indexOf("\r\n\r\n");
    const QByteArray body = headerEnd >= 0 ? rawRequest.mid(headerEnd + 4) : rawRequest;
    return QJsonDocument::fromJson(body).object();
}

QString messageContent(const QJsonObject &request, int index)
{
    const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
    if (index >= messages.size())
        return QString();
    return messages.at(index).toObject().value(QStringLiteral("content")).toString();
}

} // namespace

class TestMemoryRecall : public QObject
{
    Q_OBJECT
private slots:
    void queryParserExtractsDatesKeywordsAndTokens()
    {
        const QDate today(2026, 12, 22);
        const MemoryQuery explicitDate = parseMemoryQuery(
            QStringLiteral("还记得 2026年12月21号那篇讲 SQLite 存储迁移的文章吗？"), today);
        QVERIFY(explicitDate.hasDate());
        QCOMPARE(explicitDate.from, QDate(2026, 12, 21));
        QCOMPARE(explicitDate.to, QDate(2026, 12, 21));
        const QStringList explicitTokens = memorySearchTokens(explicitDate.searchText);
        QVERIFY(explicitTokens.contains(QStringLiteral("sqlite")));
        QVERIFY(explicitTokens.contains(QStringLiteral("存储")));
        QVERIFY(explicitTokens.contains(QStringLiteral("迁移")));

        const MemoryQuery lastMonth = parseMemoryQuery(QStringLiteral("上个月去杭州出差的事"), today);
        QCOMPARE(lastMonth.from, QDate(2026, 11, 1));
        QCOMPARE(lastMonth.to, QDate(2026, 11, 30));
        const QStringList hangzhouTokens = memorySearchTokens(lastMonth.searchText);
        QVERIFY(hangzhouTokens.contains(QStringLiteral("杭州")));
        QVERIFY(hangzhouTokens.contains(QStringLiteral("出差")));

        const MemoryQuery yesterday =
            parseMemoryQuery(QStringLiteral("昨天和导师讨论的事情"), today);
        QCOMPARE(yesterday.from, QDate(2026, 12, 21));
        QCOMPARE(yesterday.to, QDate(2026, 12, 21));
        QVERIFY(memorySearchTokens(yesterday.searchText).contains(QStringLiteral("导师")));

        const MemoryQuery recent =
            parseMemoryQuery(QStringLiteral("最近 7 天关于 SQLite 的笔记"), today);
        QCOMPARE(recent.from, QDate(2026, 12, 16));
        QCOMPARE(recent.to, QDate(2026, 12, 22));
        QVERIFY(recent.keywords.contains(QStringLiteral("SQLite")));

        const MemoryQuery monthDay =
            parseMemoryQuery(QStringLiteral("12月21日那篇文章"), today);
        QCOMPARE(monthDay.from, QDate(2026, 12, 21));
        QCOMPARE(monthDay.to, QDate(2026, 12, 21));

        const MemoryQuery dateRange = parseMemoryQuery(
            QStringLiteral("12月21日到12月22日 SQLite 存储迁移"), today);
        QCOMPARE(dateRange.from, QDate(2026, 12, 21));
        QCOMPARE(dateRange.to, QDate(2026, 12, 22));
        QVERIFY(!dateRange.keywords.contains(QStringLiteral("12")));
        QVERIFY(!dateRange.keywords.contains(QStringLiteral("22")));
        QVERIFY(memorySearchTokens(dateRange.searchText).contains(QStringLiteral("sqlite")));

        const MemoryQuery shortRange =
            parseMemoryQuery(QStringLiteral("12月21号到22号 出去吃饭"), today);
        QCOMPARE(shortRange.from, QDate(2026, 12, 21));
        QCOMPARE(shortRange.to, QDate(2026, 12, 22));

        const MemoryQuery dayRange = parseMemoryQuery(QStringLiteral("21号到22号 SQLite"), today);
        QCOMPARE(dayRange.from, QDate(2026, 12, 21));
        QCOMPARE(dayRange.to, QDate(2026, 12, 22));

        const MemoryQuery crossYear = parseMemoryQuery(
            QStringLiteral("2026-12-30到2027-01-02 年终总结"), today);
        QCOMPARE(crossYear.from, QDate(2026, 12, 30));
        QCOMPARE(crossYear.to, QDate(2027, 1, 2));

        const MemoryQuery startYearRange = parseMemoryQuery(
            QStringLiteral("2026年12月21日到12月22日 SQLite"), today);
        QCOMPARE(startYearRange.from, QDate(2026, 12, 21));
        QCOMPARE(startYearRange.to, QDate(2026, 12, 22));
        QVERIFY(!startYearRange.keywords.contains(QStringLiteral("2026")));
        QVERIFY(!startYearRange.keywords.contains(QStringLiteral("年")));
        QVERIFY(memorySearchTokens(startYearRange.searchText).contains(QStringLiteral("sqlite")));

        const MemoryQuery sameMonthRange = parseMemoryQuery(
            QStringLiteral("2026年12月21日至22日 SQLite"), today);
        QCOMPARE(sameMonthRange.from, QDate(2026, 12, 21));
        QCOMPARE(sameMonthRange.to, QDate(2026, 12, 22));
        QVERIFY(!sameMonthRange.keywords.contains(QStringLiteral("年")));

        const MemoryQuery trailingDate = parseMemoryQuery(
            QStringLiteral("12月21日到12月22日 12/23 SQLite"), today);
        QCOMPARE(trailingDate.from, QDate(2026, 12, 21));
        QCOMPARE(trailingDate.to, QDate(2026, 12, 23));
        QVERIFY(!trailingDate.keywords.contains(QStringLiteral("12")));
        QVERIFY(!trailingDate.keywords.contains(QStringLiteral("23")));

        const MemoryQuery multipleDates = parseMemoryQuery(
            QStringLiteral("12月22日和12月21日 SQLite"), today);
        QCOMPARE(multipleDates.from, QDate(2026, 12, 21));
        QCOMPARE(multipleDates.to, QDate(2026, 12, 22));
        QVERIFY(memorySearchTokens(multipleDates.searchText).contains(QStringLiteral("sqlite")));

        const MemoryQuery mixedDash = parseMemoryQuery(
            QStringLiteral("2026-12-21到12-22 SQLite"), today);
        QCOMPARE(mixedDash.from, QDate(2026, 12, 21));
        QCOMPARE(mixedDash.to, QDate(2026, 12, 22));
        QVERIFY(!mixedDash.keywords.contains(QStringLiteral("22")));
        const MemoryQuery mixedSlash = parseMemoryQuery(
            QStringLiteral("2026-12-21到12/22 SQLite"), today);
        QCOMPARE(mixedSlash.from, QDate(2026, 12, 21));
        QCOMPARE(mixedSlash.to, QDate(2026, 12, 22));
        const MemoryQuery monthToDash = parseMemoryQuery(
            QStringLiteral("12月21日到12-22 SQLite"), today);
        QCOMPARE(monthToDash.from, QDate(2026, 12, 21));
        QCOMPARE(monthToDash.to, QDate(2026, 12, 22));
        QVERIFY(!monthToDash.keywords.contains(QStringLiteral("22")));

        const QStringList mixedTokens = memorySearchTokens(QStringLiteral("SQLite 存储迁移"));
        QVERIFY(mixedTokens.contains(QStringLiteral("sqlite")));
        QVERIFY(mixedTokens.contains(QStringLiteral("存储")));
        QVERIFY(mixedTokens.contains(QStringLiteral("储迁")));
        QVERIFY(mixedTokens.contains(QStringLiteral("迁移")));

        QVERIFY(memorySearchTokens(QStringLiteral("C++")).contains(QStringLiteral("c++")));
        QVERIFY(memorySearchTokens(QStringLiteral("C#")).contains(QStringLiteral("c#")));
        QVERIFY(memorySearchTokens(QStringLiteral("Node.js")).contains(QStringLiteral("node.js")));
        const QStringList rTokens = memorySearchTokens(QStringLiteral("R语言"));
        QVERIFY(rTokens.contains(QStringLiteral("r")));
        QVERIFY(rTokens.contains(QStringLiteral("语言")));
        QVERIFY(memorySearchTokens(QStringLiteral("猫")).contains(QStringLiteral("猫")));

        const MemoryQuery cppQuery =
            parseMemoryQuery(QStringLiteral("2026年12月21日 C++ 笔记"), today);
        QVERIFY(cppQuery.keywords.contains(QStringLiteral("C++")));
        QVERIFY(memorySearchTokens(cppQuery.searchText).contains(QStringLiteral("c++")));

        const MemoryQuery genericQuestion =
            parseMemoryQuery(QStringLiteral("之前记录的和dtk相关的内容是什么来着"), today);
        QCOMPARE(genericQuestion.searchText, QStringLiteral("dtk"));
        const QStringList genericTokens = memorySearchTokens(genericQuestion.searchText);
        QVERIFY(genericTokens.contains(QStringLiteral("dtk")));
        QVERIFY(!genericTokens.contains(QStringLiteral("记录")));
        QVERIFY(!genericTokens.contains(QStringLiteral("相关")));
        QVERIFY(!genericTokens.contains(QStringLiteral("来着")));
        QVERIFY(!genericTokens.contains(QStringLiteral("的和")));

        // Common content words containing stop-looking characters stay intact.
        const QStringList intactWords = {
            QStringLiteral("过程"), QStringLiteral("在线会议"), QStringLiteral("现在"),
            QStringLiteral("了解"), QStringLiteral("参与"), QStringLiteral("和平"),
            QStringLiteral("有效"), QStringLiteral("有事"), QStringLiteral("记录仪的用法"),
            QStringLiteral("相关系数"), QStringLiteral("计算相关系数"),
        };
        for (const QString &word : intactWords) {
            const MemoryQuery parsed = parseMemoryQuery(word, today);
            QCOMPARE(memorySearchTokens(parsed.searchText), memorySearchTokens(word));
        }

        // Topic words ending before 相关/有关 keep the topic and drop 相关.
        const QList<QPair<QString, QString>> relatedCases = {
            {QStringLiteral("同事相关的内容是什么来着"), QStringLiteral("同事")},
            {QStringLiteral("和同事相关的内容是什么来着"), QStringLiteral("同事")},
            {QStringLiteral("同学相关的记录"), QStringLiteral("同学")},
            {QStringLiteral("和平相关的内容"), QStringLiteral("和平")},
            {QStringLiteral("与会相关的记录"), QStringLiteral("与会")},
            {QStringLiteral("杭州相关内容是什么来着"), QStringLiteral("杭州")},
        };
        for (const auto &entry : relatedCases) {
            const MemoryQuery parsed = parseMemoryQuery(entry.first, today);
            const QStringList tokens = memorySearchTokens(parsed.searchText);
            QVERIFY2(tokens.contains(entry.second),
                     qPrintable(entry.first + QStringLiteral(" -> ") + parsed.searchText));
            QVERIFY2(!tokens.contains(QStringLiteral("相关")),
                     qPrintable(entry.first + QStringLiteral(" -> ") + parsed.searchText));
        }
    }

    void storeSearchFiltersDateAndSearchesFullTextFallback()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore notes(directory.path());
        Note sqliteNote = makeNote(QStringLiteral("SQLite 存储迁移讨论"));
        Note tripNote = makeNote(QStringLiteral("杭州出差记录"), QDateTime::fromString(
            QStringLiteral("2026-11-15T09:00:00"), Qt::ISODate));
        Note cppNote = makeNote(QStringLiteral("C++ 模板笔记"));
        Note csharpNote = makeNote(QStringLiteral("C# 异步编程"));
        Note nodeNote = makeNote(QStringLiteral("Node.js 服务记录"));
        Note rNote = makeNote(QStringLiteral("R语言统计"));
        Note catNote = makeNote(QStringLiteral("今天喂猫"));
        Note nextDayNote = makeNote(QStringLiteral("SQLite 索引优化"), QDateTime::fromString(
            QStringLiteral("2026-12-22T09:00:00"), Qt::ISODate));
        Note quantumTitle = makeNote(QStringLiteral("量子计算入门"));
        Note quantumContent = makeNote(QStringLiteral("普通标题"));
        QVERIFY(notes.save(sqliteNote));
        QVERIFY(notes.save(tripNote));
        QVERIFY(notes.save(cppNote));
        QVERIFY(notes.save(csharpNote));
        QVERIFY(notes.save(nodeNote));
        QVERIFY(notes.save(rNote));
        QVERIFY(notes.save(catNote));
        QVERIFY(notes.save(nextDayNote));
        QVERIFY(notes.save(quantumTitle));
        QVERIFY(notes.save(quantumContent));
        MemoryStore store(notes.databasePath());
        addMemory(&store, sqliteNote.id, sqliteNote.plainText,
                  makeEpisode(QStringLiteral("讨论了 SQLite 存储迁移方案"),
                              QStringLiteral("2026-12-21")));
        addMemory(&store, tripNote.id, tripNote.plainText,
                  makeEpisode(QStringLiteral("去杭州参加行业会议"),
                              QStringLiteral("2026-11-15")));
        addMemory(&store, cppNote.id, cppNote.plainText,
                  makeEpisode(QStringLiteral("记录了 C++ 模板笔记"),
                              QStringLiteral("2026-12-21")));
        addMemory(&store, csharpNote.id, csharpNote.plainText,
                  makeEpisode(QStringLiteral("C# 异步编程笔记"),
                              QStringLiteral("2026-12-20")));
        addMemory(&store, nodeNote.id, nodeNote.plainText,
                  makeEpisode(QStringLiteral("Node.js 服务记录"),
                              QStringLiteral("2026-12-19")));
        addMemory(&store, rNote.id, rNote.plainText,
                  makeEpisode(QStringLiteral("R语言统计分析"),
                              QStringLiteral("2026-12-18")));
        addMemory(&store, catNote.id, catNote.plainText,
                  makeEpisode(QStringLiteral("今天喂猫"), QStringLiteral("2026-12-21")));
        addMemory(&store, nextDayNote.id, nextDayNote.plainText,
                  makeEpisode(QStringLiteral("SQLite 索引优化"), QStringLiteral("2026-12-22")));
        MemoryItem quantumTitleMemory =
            makeEpisode(QStringLiteral("日常记录"), QStringLiteral("2026-12-01"));
        quantumTitleMemory.title = QStringLiteral("量子计算入门");
        addMemory(&store, quantumTitle.id, quantumTitle.plainText, quantumTitleMemory);
        MemoryItem quantumContentMemory =
            makeEpisode(QStringLiteral("量子计算学习笔记"), QStringLiteral("2026-12-02"));
        quantumContentMemory.title = QStringLiteral("日常记录");
        addMemory(&store, quantumContent.id, quantumContent.plainText, quantumContentMemory);

        const QDate today(2026, 12, 22);
        QList<MemorySearchHit> hits = store.searchMemories(
            parseMemoryQuery(QStringLiteral("2026年12月21日 SQLite 存储迁移"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, sqliteNote.id);
        QCOMPARE(hits.first().noteTitle, QStringLiteral("SQLite 存储迁移讨论"));
        QCOMPARE(hits.first().notePlainText, sqliteNote.plainText);

        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("上个月 杭州 出差"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, tripNote.id);

        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("SQLite"), today));
        QCOMPARE(hits.size(), 2);

        // A symbol token such as C++ must not degrade to an all-day query and
        // must stay distinct from C#.
        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("2026年12月21日 C++"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, cppNote.id);
        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("C#"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, csharpNote.id);
        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("C++"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, cppNote.id);
        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("Node.js"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, nodeNote.id);
        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("R语言"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, rNote.id);

        // Keywords that tokenize to nothing must not fall back to date-only search.
        QVERIFY(store.searchMemories(parseMemoryQuery(QStringLiteral("2026年12月21日 ++"), today))
                    .isEmpty());

        const MemoryQuery startYearRange = parseMemoryQuery(
            QStringLiteral("2026年12月21日到12月22日 SQLite"), today);
        hits = store.searchMemories(startYearRange);
        QCOMPARE(hits.size(), 2);
        QStringList startedRangeNotes;
        for (const MemorySearchHit &hit : hits)
            startedRangeNotes.append(hit.memory.noteId);
        QVERIFY(startedRangeNotes.contains(sqliteNote.id));
        QVERIFY(startedRangeNotes.contains(nextDayNote.id));

        // A single CJK character is indexed and searchable.
        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("2026年12月21日 猫"), today));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, catNote.id);

        // Date ranges are inclusive across days.
        hits = store.searchMemories(
            parseMemoryQuery(QStringLiteral("12月21日到12月22日 SQLite"), today));
        QCOMPARE(hits.size(), 2);
        QStringList rangedNotes;
        for (const MemorySearchHit &hit : hits)
            rangedNotes.append(hit.memory.noteId);
        QVERIFY(rangedNotes.contains(sqliteNote.id));
        QVERIFY(rangedNotes.contains(nextDayNote.id));

        // Title matches outrank content-only matches with the corrected bm25 weights.
        hits = store.searchMemories(parseMemoryQuery(QStringLiteral("量子计算"), today));
        QCOMPARE(hits.size(), 2);
        QCOMPARE(hits.first().memory.noteId, quantumTitle.id);

        QVERIFY(store.searchMemories(parseMemoryQuery(QStringLiteral("完全无关的主题"), today))
                    .isEmpty());
        QVERIFY(store.searchMemories(MemoryQuery()).isEmpty());
    }

    void recallFindsLocalMemoryAndSendsBoundedContextToAnswer()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QStringList systemPrompts;
        QStringList userPrompts;
        server.responder = [&](const QByteArray &body) {
            const QJsonObject request = requestJson(body);
            systemPrompts.append(messageContent(request, 0));
            userPrompts.append(messageContent(request, 1));
            const QString answer = QStringLiteral("你记得 12 月 21 日讨论过 SQLite 存储迁移 [1]。");
            return MockResponse{200, apiSuccessBody(answer).toUtf8(), QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note note = makeNote(QStringLiteral("SQLite 存储迁移讨论\n讨论了迁移计划"));
        note.location = QStringLiteral("英语");
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());
        addMemory(&store, note.id, note.plainText,
                  makeEpisode(QStringLiteral("讨论了 SQLite 存储迁移方案"),
                              QStringLiteral("2026-12-21"),
                              {QStringLiteral("SQLite"), QStringLiteral("存储迁移")}));

        MemoryRecall recall(&store);
        recall.setOpenCodeConfigPath(configPath);
        recall.setSelectionStorePath(selectionPath);
        QSignalSpy finishedSpy(&recall, &MemoryRecall::finished);
        QSignalSpy failedSpy(&recall, &MemoryRecall::failed);
        recall.ask(QStringLiteral("2026年12月21日那篇讲 SQLite 存储迁移的文章"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(failedSpy.count(), 0);
        QCOMPARE(server.requests.size(), 1);
        QCOMPARE(systemPrompts.size(), 1);
        QVERIFY(systemPrompts.first().contains(QStringLiteral("便签回忆助手")));
        QVERIFY(systemPrompts.first().contains(QStringLiteral("文件夹/分类")));
        QVERIFY(userPrompts.first().contains(QStringLiteral("SQLite 存储迁移")));
        QVERIFY(userPrompts.first().contains(QStringLiteral("文件夹/分类：英语")));
        QVERIFY(userPrompts.first().contains(QStringLiteral("候选便签资料")));
        QVERIFY(userPrompts.first().size() <= 20000);
        const QString answer = finishedSpy.takeFirst().at(1).toString();
        QVERIFY(answer.contains(QStringLiteral("SQLite")));
        const QList<RecallSource> sources = recall.sources();
        QCOMPARE(sources.size(), 1);
        QCOMPARE(sources.first().index, 1);
        QCOMPARE(sources.first().noteId, note.id);
        QCOMPARE(sources.first().title, QStringLiteral("SQLite 存储迁移讨论"));
        QCOMPARE(sources.first().date, QStringLiteral("2026-12-21"));
        QCOMPARE(sources.first().location, QStringLiteral("英语"));
        QVERIFY(sources.first().snippet.contains(QStringLiteral("SQLite")));
        QCOMPARE(store.memoryCount(), 1);
    }

    void searchIgnoresConversationalFillersForUnrelatedNotes()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore notes(directory.path());
        Note dtk = makeNote(QStringLiteral("DTK 控件库"));
        Note okr = makeNote(QStringLiteral("OKR 进展"));
        Note git = makeNote(QStringLiteral("git skills"));
        QVERIFY(notes.save(dtk));
        QVERIFY(notes.save(okr));
        QVERIFY(notes.save(git));
        MemoryStore store(notes.databasePath());
        addMemory(&store, dtk.id, dtk.plainText,
                  makeEpisode(QStringLiteral("dtkwidget 是 Qt 之上封装的 DDE 风格控件库"),
                              QStringLiteral("2026-12-22"),
                              {QStringLiteral("dtk"), QStringLiteral("dtkwidget")}));
        addMemory(&store, okr.id, okr.plainText,
                  makeEpisode(QStringLiteral("记录了本周 OKR 进展、任务与 Bug 修复情况"),
                              QStringLiteral("2026-12-11")));
        addMemory(&store, git.id, git.plainText,
                  makeEpisode(QStringLiteral("便签主题为 git skills，未记录具体技能或操作细节"),
                              QStringLiteral("2026-12-18")));

        const MemoryQuery query = parseMemoryQuery(
            QStringLiteral("之前记录的和dtk相关的内容是什么来着"), QDate(2026, 12, 22));
        const QList<MemorySearchHit> hits = store.searchMemories(query);
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, dtk.id);
    }

    void searchMatchesNoteLocationForClassificationQueries()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore notes(directory.path());
        Note note = makeNote(QStringLiteral(
            "The sixth passage-What I choose.\n在数学考试中碰到很难的题，我们可以选择先跳过。"));
        note.location = QStringLiteral("英语");
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());
        addMemory(&store, note.id, note.plainText,
                  makeEpisode(QStringLiteral("短文以数学考试先跳过难题为引，表达及时止损与选择。"),
                              QStringLiteral("2026-12-22"),
                              {QStringLiteral("数学考试"), QStringLiteral("沉没成本")}));

        QList<MemorySearchHit> hits = store.searchMemories(
            parseMemoryQuery(QStringLiteral("英语学习相关的笔记"), QDate(2026, 12, 23)));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().memory.noteId, note.id);
        QCOMPARE(hits.first().noteLocation, QStringLiteral("英语"));
        QVERIFY(hits.first().notePlainText.contains(QStringLiteral("数学考试")));

        // Inserting another memory after the FTS index exists must include its
        // source note location without requiring a full rebuild.
        Note second = makeNote(QStringLiteral("The seventh passage-Where to start."));
        second.location = QStringLiteral("英语");
        QVERIFY(notes.save(second));
        addMemory(&store, second.id, second.plainText,
                  makeEpisode(QStringLiteral("短文讨论新的开始。"), QString(),
                              {QStringLiteral("开始")}));
        hits = store.searchMemories(
            parseMemoryQuery(QStringLiteral("英语学习相关的笔记"), QDate(2026, 12, 23)));
        QCOMPARE(hits.size(), 2);
        QStringList noteIds;
        for (const MemorySearchHit &hit : hits) {
            noteIds.append(hit.memory.noteId);
            QCOMPARE(hit.noteLocation, QStringLiteral("英语"));
        }
        QVERIFY(noteIds.contains(note.id));
        QVERIFY(noteIds.contains(second.id));
    }

    void recallFiltersSourcesByCitationsAndPromptForbidsUnrelated()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QStringList userPrompts;
        QString systemPrompt;
        QString reply = QStringLiteral("第二条记录提到了 dtk [2]。");
        server.responder = [&](const QByteArray &body) {
            const QJsonObject request = requestJson(body);
            systemPrompt = messageContent(request, 0);
            userPrompts.append(messageContent(request, 1));
            return MockResponse{200, apiSuccessBody(reply).toUtf8(), QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note first = makeNote(QStringLiteral("第一条记录"));
        Note second = makeNote(QStringLiteral("第二条记录"));
        QVERIFY(notes.save(first));
        QVERIFY(notes.save(second));
        MemoryStore store(notes.databasePath());
        MemoryItem firstMemory = makeEpisode(QStringLiteral("第一条记录"), QStringLiteral("2026-12-22"));
        firstMemory.title = QStringLiteral("dtk 摘要");
        firstMemory.keywords = {QStringLiteral("dtk")};
        addMemory(&store, first.id, first.plainText, firstMemory);
        MemoryItem secondMemory = makeEpisode(QStringLiteral("dtk 第二条记录"),
                                              QStringLiteral("2026-12-22"));
        secondMemory.title = QStringLiteral("普通摘要");
        addMemory(&store, second.id, second.plainText, secondMemory);

        MemoryRecall recall(&store);
        recall.setOpenCodeConfigPath(configPath);
        recall.setSelectionStorePath(selectionPath);
        QSignalSpy finishedSpy(&recall, &MemoryRecall::finished);
        QSignalSpy failedSpy(&recall, &MemoryRecall::failed);
        recall.ask(QStringLiteral("dtk"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(failedSpy.count(), 0);
        QVERIFY(systemPrompt.contains(QStringLiteral("不要提及、列举或引用无关便签")));
        QVERIFY(userPrompts.first().contains(QStringLiteral("dtk 摘要")));
        QVERIFY(userPrompts.first().contains(QStringLiteral("普通摘要")));
        QList<RecallSource> sources = recall.sources();
        QCOMPARE(sources.size(), 1);
        QCOMPARE(sources.first().index, 2);
        QCOMPARE(sources.first().noteId, second.id);

        // Multiple citations keep all cited sources in original order.
        reply = QStringLiteral("两条记录都提到了 dtk [1][2]。");
        recall.ask(QStringLiteral("dtk"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 2, 3000);
        sources = recall.sources();
        QCOMPARE(sources.size(), 2);
        QCOMPARE(sources.at(0).index, 1);
        QCOMPARE(sources.at(0).noteId, first.id);
        QCOMPARE(sources.at(1).index, 2);
        QCOMPARE(sources.at(1).noteId, second.id);

        // A model answer without citations falls back to the top source only.
        reply = QStringLiteral("我在便签里找到了 dtk 的记录。");
        recall.ask(QStringLiteral("dtk"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 3, 3000);
        sources = recall.sources();
        QCOMPARE(sources.size(), 1);
        QCOMPARE(sources.first().index, 1);
        QCOMPARE(sources.first().noteId, first.id);

        // An explicit not-found answer clears the source list.
        reply = QStringLiteral("我记得的便签里没有找到相关内容。");
        recall.ask(QStringLiteral("dtk"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 4, 3000);
        QVERIFY(recall.sources().isEmpty());

        reply = QStringLiteral("未找到与 dtk 相关的记录。");
        recall.ask(QStringLiteral("dtk"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 5, 3000);
        QVERIFY(recall.sources().isEmpty());
    }

    void recallPlansQueryOnlyWhenLocalSearchFindsNothing()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QStringList systemPrompts;
        server.responder = [&](const QByteArray &body) {
            const QJsonObject request = requestJson(body);
            const QString system = messageContent(request, 0);
            systemPrompts.append(system);
            if (system.contains(QStringLiteral("检索条件解析器"))) {
                const QString planner = QStringLiteral(
                    "{\"date_from\":\"2026-11-15\",\"date_to\":\"2026-11-15\","
                    "\"keywords\":[\"苏州\",\"会议\"]}");
                return MockResponse{200, apiSuccessBody(planner).toUtf8(), QByteArray(), 0};
            }
            const QString answer = QStringLiteral("你 11 月 15 日在苏州参加了行业会议 [1]。");
            return MockResponse{200, apiSuccessBody(answer).toUtf8(), QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);

        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note trip = makeNote(QStringLiteral("苏州行业会议记录"));
        QVERIFY(notes.save(trip));
        MemoryStore store(notes.databasePath());
        addMemory(&store, trip.id, trip.plainText,
                  makeEpisode(QStringLiteral("去了苏州参加行业会议"),
                              QStringLiteral("2026-11-15"),
                              {QStringLiteral("苏州"), QStringLiteral("会议")}));

        MemoryRecall recall(&store);
        recall.setOpenCodeConfigPath(configPath);
        recall.setSelectionStorePath(selectionPath);
        QSignalSpy finishedSpy(&recall, &MemoryRecall::finished);
        QSignalSpy failedSpy(&recall, &MemoryRecall::failed);
        // "江南开会" has no local keyword overlap with the stored memory.
        recall.ask(QStringLiteral("还记得那次去江南开会的事吗"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(failedSpy.count(), 0);
        QCOMPARE(systemPrompts.size(), 2);
        QVERIFY(systemPrompts.at(0).contains(QStringLiteral("检索条件解析器")));
        QVERIFY(systemPrompts.at(1).contains(QStringLiteral("便签回忆助手")));
        QCOMPARE(server.requests.size(), 2);
        QCOMPARE(recall.sources().size(), 1);
        QCOMPARE(recall.sources().first().noteId, trip.id);
        QVERIFY(finishedSpy.takeFirst().at(1).toString().contains(QStringLiteral("苏州")));

        // Planner results that still match nothing end without an answer call.
        server.requests.clear();
        systemPrompts.clear();
        server.responder = [&](const QByteArray &body) {
            const QJsonObject request = requestJson(body);
            const QString system = messageContent(request, 0);
            systemPrompts.append(system);
            const QString planner = QStringLiteral(
                "{\"date_from\":null,\"date_to\":null,\"keywords\":[\"量子纠缠\"]}");
            return MockResponse{200, apiSuccessBody(planner).toUtf8(), QByteArray(), 0};
        };
        const int before = finishedSpy.count();
        recall.ask(QStringLiteral("还记得去年那件关于量子纠缠的事情吗"));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), before + 1, 3000);
        QCOMPARE(server.requests.size(), 1);
        QVERIFY(systemPrompts.first().contains(QStringLiteral("检索条件解析器")));
        QVERIFY(finishedSpy.takeLast().at(1).toString().contains(QStringLiteral("没有找到")));
        QVERIFY(recall.sources().isEmpty());
    }

    void recallHandlesEmptyStoreConfigErrorsAndCancellation()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore notes(directory.path() + QStringLiteral("/data"));
        Note note = makeNote(QStringLiteral("SQLite 存储迁移讨论"));
        QVERIFY(notes.save(note));
        MemoryStore store(notes.databasePath());

        MemoryRecall emptyRecall(&store);
        QSignalSpy emptySpy(&emptyRecall, &MemoryRecall::finished);
        emptyRecall.ask(QStringLiteral("还记得 SQLite 吗"));
        QTRY_COMPARE_WITH_TIMEOUT(emptySpy.count(), 1, 1000);
        QVERIFY(emptySpy.first().at(1).toString().contains(QStringLiteral("还没有可用")));
        QVERIFY(emptyRecall.sources().isEmpty());

        addMemory(&store, note.id, note.plainText,
                  makeEpisode(QStringLiteral("讨论 SQLite 存储迁移"),
                              QStringLiteral("2026-12-21")));
        MemoryRecall unconfigured(&store);
        unconfigured.setOpenCodeConfigPath(directory.path() + QStringLiteral("/missing.json"));
        unconfigured.setSelectionStorePath(directory.path() + QStringLiteral("/missing.json"));
        QSignalSpy failedSpy(&unconfigured, &MemoryRecall::failed);
        unconfigured.ask(QStringLiteral("2026年12月21日 SQLite 存储迁移"));
        QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 1000);
        QVERIFY(failedSpy.first().at(2).toString().contains(QStringLiteral("选择")));

        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &) {
            return MockResponse{200, apiSuccessBody(QStringLiteral("late answer")).toUtf8(),
                                QByteArray(), 250};
        };
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        writeProviderConfig(configPath, server.port());
        writeSelection(selectionPath);
        MemoryRecall cancelled(&store);
        cancelled.setOpenCodeConfigPath(configPath);
        cancelled.setSelectionStorePath(selectionPath);
        QSignalSpy cancelledFinished(&cancelled, &MemoryRecall::finished);
        QSignalSpy cancelledFailed(&cancelled, &MemoryRecall::failed);
        cancelled.ask(QStringLiteral("2026年12月21日 SQLite 存储迁移"));
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 2000);
        cancelled.cancel();
        QTest::qWait(320);
        QCOMPARE(cancelledFinished.count(), 0);
        QCOMPARE(cancelledFailed.count(), 0);
        QVERIFY(cancelled.sources().isEmpty());

        // Timeout propagates as a failure.
        MemoryRecall timeoutRecall(&store);
        timeoutRecall.setOpenCodeConfigPath(configPath);
        timeoutRecall.setSelectionStorePath(selectionPath);
        timeoutRecall.setTimeoutMs(30);
        QSignalSpy timeoutFailed(&timeoutRecall, &MemoryRecall::failed);
        timeoutRecall.ask(QStringLiteral("2026年12月21日 SQLite 存储迁移"));
        QTRY_COMPARE_WITH_TIMEOUT(timeoutFailed.count(), 1, 1500);
        QVERIFY(timeoutFailed.first().at(2).toString().contains(QStringLiteral("超时")));

        // Cancelling while the query-planning fallback is in flight is silent.
        server.responder = [](const QByteArray &) {
            return MockResponse{200,
                                apiSuccessBody(QStringLiteral(
                                    "{\"date_from\":null,\"date_to\":null,"
                                    "\"keywords\":[\"量子\"]}"))
                                    .toUtf8(),
                                QByteArray(), 250};
        };
        MemoryRecall plannerCancel(&store);
        plannerCancel.setOpenCodeConfigPath(configPath);
        plannerCancel.setSelectionStorePath(selectionPath);
        QSignalSpy plannerFinished(&plannerCancel, &MemoryRecall::finished);
        QSignalSpy plannerFailed(&plannerCancel, &MemoryRecall::failed);
        server.requests.clear();
        plannerCancel.ask(QStringLiteral("还记得去江南开会的事吗"));
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 2000);
        plannerCancel.cancel();
        QTest::qWait(320);
        QCOMPARE(plannerFinished.count(), 0);
        QCOMPARE(plannerFailed.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TestMemoryRecall)
#include "tst_memory_recall.moc"
