#include "LibraryWindow.h"
#include "NoteWindow.h"
#include "PreferencesWindow.h"
#include "RecallWindow.h"
#include "WebBridge.h"
#include "shell/WebEngineRuntime.h"

#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QSignalSpy>
#include <QtTest>

struct BridgeResultEnvelope
{
    bool ok = false;
    QString id;
    QJsonObject payload;
    QJsonValue result() const { return payload.value(QStringLiteral("result")); }
    QString error() const { return payload.value(QStringLiteral("error")).toString(); }
};

namespace {

QJsonObject parseObject(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).object();
}

BridgeResultEnvelope call(WebBridge *bridge, QSignalSpy &replies, const QString &method,
                          const QJsonObject &params = QJsonObject())
{
    bridge->request(QStringLiteral("1"), method,
                    QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact)));
    if (replies.isEmpty())
        return {};
    const QList<QVariant> args = replies.takeFirst();
    return {args.at(1).toBool(), args.at(0).toString(), parseObject(args.at(2).toString())};
}

QStringList eventNames(const QSignalSpy &notifies)
{
    QStringList names;
    for (const QList<QVariant> &args : notifies)
        names.append(args.at(0).toString());
    return names;
}

QJsonObject eventPayload(const QSignalSpy &notifies, const QString &name)
{
    for (const QList<QVariant> &args : notifies) {
        if (args.at(0).toString() == name)
            return parseObject(args.at(1).toString());
    }
    return QJsonObject();
}

Note sampleNote()
{
    Note note;
    note.id = QStringLiteral("n1");
    note.color = NoteColor::Yellow;
    note.geometry = QRect(10, 20, 520, 620);
    note.contentHtml = QStringLiteral("<p>hi</p>");
    note.plainText = QStringLiteral("hi");
    return note;
}

} // namespace

class TestBridgeHosts : public QObject
{
    Q_OBJECT
private slots:
    void noteBridgeMatchesContract()
    {
        NoteWindow window(sampleNote());
        auto *bridge = window.findChild<WebBridge *>();
        QVERIFY(bridge);
        QSignalSpy replies(bridge, &WebBridge::reply);
        QSignalSpy notifies(bridge, &WebBridge::notify);

        const auto state = call(bridge, replies, QStringLiteral("getState"));
        QVERIFY(state.ok);
        QCOMPARE(state.result().toObject().value(QStringLiteral("note")).toObject()
                     .value(QStringLiteral("id")).toString(),
                 QStringLiteral("n1"));

        const auto draft = call(bridge, replies, QStringLiteral("draft"),
                                QJsonObject{{QStringLiteral("contentJson"),
                                             QJsonObject{{QStringLiteral("type"), QStringLiteral("doc")}}},
                                            {QStringLiteral("contentHtml"), QStringLiteral("<p>hello</p>")},
                                            {QStringLiteral("plainText"), QStringLiteral("hello")}});
        QVERIFY(draft.ok);
        QCOMPARE(window.snapshot().plainText, QStringLiteral("hello"));
        QVERIFY(window.snapshot().contentJson.contains(QStringLiteral("doc")));

        Note saved;
        int saveCount = 0;
        connect(&window, &NoteWindow::saveRequested, this, [&](const Note &snapshot) {
            saved = snapshot;
            ++saveCount;
        });
        QVERIFY(call(bridge, replies, QStringLiteral("saveNow")).ok);
        QCOMPARE(saveCount, 1);
        QCOMPARE(saved.plainText, QStringLiteral("hello"));
        QCOMPARE(saved.layoutVersion, 3);
        QVERIFY(eventNames(notifies).contains(QStringLiteral("saveState")));

        QVERIFY(call(bridge, replies, QStringLiteral("setColor"),
                     QJsonObject{{QStringLiteral("color"), 2}}).ok);
        QCOMPARE(window.snapshot().color, NoteColor::Blue);

        QSignalSpy reminderSpy(&window, &NoteWindow::reminderChanged);
        QVERIFY(call(bridge, replies, QStringLiteral("setReminder"),
                     QJsonObject{{QStringLiteral("reminderAt"),
                                  QStringLiteral("2026-12-26T10:00:00.000")}}).ok);
        QCOMPARE(reminderSpy.count(), 1);

        notifies.clear();
        window.setAiShortcuts(QKeySequence(QStringLiteral("Alt+6")),
                              QKeySequence(QStringLiteral("Alt+7")));
        const QJsonObject shortcuts = eventPayload(notifies, QStringLiteral("aiShortcuts"));
        QCOMPARE(shortcuts.value(QStringLiteral("translate")).toString(), QStringLiteral("Alt+6"));

        QSignalSpy hideSpy(&window, &NoteWindow::hideRequested);
        QVERIFY(call(bridge, replies, QStringLiteral("hide")).ok);
        QCOMPARE(hideSpy.count(), 1);
        QVERIFY(window.note().hidden);

        const auto unknown = call(bridge, replies, QStringLiteral("reminderPopup"));
        QVERIFY(!unknown.ok);
        QVERIFY(unknown.error().contains(QStringLiteral("未知请求")));
    }

    void libraryBridgeUsesSummariesAndIncrementalUpdates()
    {
        LibraryWindow window;
        auto *bridge = window.findChild<WebBridge *>();
        QVERIFY(bridge);
        QSignalSpy replies(bridge, &WebBridge::reply);
        QSignalSpy notifies(bridge, &WebBridge::notify);

        Note note = sampleNote();
        window.setNotes({note});
        const QJsonArray notes = eventPayload(notifies, QStringLiteral("notes"))
                                     .value(QStringLiteral("notes")).toArray();
        QCOMPARE(notes.size(), 1);
        const QJsonObject summary = notes.at(0).toObject();
        QCOMPARE(summary.value(QStringLiteral("contentHtml")).toString(), QString());
        QVERIFY(summary.value(QStringLiteral("plainText")).toString().startsWith(QStringLiteral("hi")));

        const auto state = call(bridge, replies, QStringLiteral("getState"));
        QVERIFY(state.ok);
        QCOMPARE(state.result().toObject().value(QStringLiteral("notes")).toArray().size(), 1);

        QSignalSpy viewSpy(&window, &LibraryWindow::viewRequested);
        QVERIFY(call(bridge, replies, QStringLiteral("view"),
                     QJsonObject{{QStringLiteral("id"), QStringLiteral("n1")}}).ok);
        QCOMPARE(viewSpy.count(), 1);

        notifies.clear();
        note.plainText = QStringLiteral("updated");
        window.updateNote(note);
        QCOMPARE(eventPayload(notifies, QStringLiteral("noteUpdated"))
                     .value(QStringLiteral("note")).toObject()
                     .value(QStringLiteral("plainText")).toString(),
                 QStringLiteral("updated"));
        QVERIFY(call(bridge, replies, QStringLiteral("close")).ok);
    }

    void preferencesBridgeForwardsStateAndSignals()
    {
        PreferencesWindow window;
        auto *bridge = window.findChild<WebBridge *>();
        QVERIFY(bridge);
        QSignalSpy replies(bridge, &WebBridge::reply);
        QSignalSpy notifies(bridge, &WebBridge::notify);

        QSignalSpy dockSpy(&window, &PreferencesWindow::dockAtEdgesChanged);
        QVERIFY(call(bridge, replies, QStringLiteral("setDockAtEdges"),
                     QJsonObject{{QStringLiteral("enabled"), false}}).ok);
        QCOMPARE(dockSpy.count(), 1);
        QCOMPARE(dockSpy.takeFirst().at(0).toBool(), false);

        const auto state = call(bridge, replies, QStringLiteral("getState"));
        QVERIFY(state.ok);
        QCOMPARE(state.result().toObject().value(QStringLiteral("dockAtEdges")).toBool(), false);
        QVERIFY(state.result().toObject().contains(QStringLiteral("dataPath")));

        const auto alias = call(bridge, replies, QStringLiteral("aiShortcutsChanged"));
        QVERIFY(!alias.ok);

        QSignalSpy aiShortcutsSpy(&window, &PreferencesWindow::aiShortcutsChanged);
        QVERIFY(call(bridge, replies, QStringLiteral("setAiShortcuts"),
                     QJsonObject{{QStringLiteral("translate"), QStringLiteral("Alt+6")},
                                 {QStringLiteral("explain"), QStringLiteral("Alt+7")}}).ok);
        QCOMPARE(aiShortcutsSpy.count(), 1);

        QSignalSpy selectionSpy(&window, &PreferencesWindow::aiSelectionChanged);
        QVERIFY(call(bridge, replies, QStringLiteral("setAiSelection"),
                     QJsonObject{{QStringLiteral("provider"), QStringLiteral("p")},
                                 {QStringLiteral("model"), QStringLiteral("m")}}).ok);
        QCOMPARE(selectionSpy.count(), 1);

        notifies.clear();
        window.clearCloudPassword();
        QVERIFY(eventNames(notifies).contains(QStringLiteral("clearPassword")));
        QVERIFY(call(bridge, replies, QStringLiteral("close")).ok);
    }

    void recallBridgePushesStateAndRelaysActions()
    {
        RecallWindow window;
        auto *bridge = window.findChild<WebBridge *>();
        QVERIFY(bridge);
        QSignalSpy replies(bridge, &WebBridge::reply);
        QSignalSpy notifies(bridge, &WebBridge::notify);

        QSignalSpy askSpy(&window, &RecallWindow::questionSubmitted);
        QVERIFY(call(bridge, replies, QStringLiteral("ask"),
                     QJsonObject{{QStringLiteral("question"), QStringLiteral(" hello ")}}).ok);
        QCOMPARE(askSpy.count(), 1);
        QCOMPARE(askSpy.takeFirst().at(0).toString(), QStringLiteral("hello"));

        notifies.clear();
        RecallSource source;
        source.index = 1;
        source.noteId = QStringLiteral("n1");
        source.title = QStringLiteral("标题");
        window.showAnswer(QStringLiteral("**答案**"), {source});
        const QJsonObject answer = eventPayload(notifies, QStringLiteral("answer"));
        QCOMPARE(answer.value(QStringLiteral("markdown")).toString(), QStringLiteral("**答案**"));
        QCOMPARE(answer.value(QStringLiteral("sources")).toArray().size(), 1);

        const auto state = call(bridge, replies, QStringLiteral("getState"));
        QVERIFY(state.ok);
        QCOMPARE(state.result().toObject().value(QStringLiteral("answer")).toString(),
                 QStringLiteral("**答案**"));

        QSignalSpy openSpy(&window, &RecallWindow::openNoteRequested);
        QVERIFY(call(bridge, replies, QStringLiteral("openNote"),
                     QJsonObject{{QStringLiteral("noteId"), QStringLiteral("n1")}}).ok);
        QCOMPARE(openSpy.count(), 1);

        window.showLoading();
        QSignalSpy cancelSpy(&window, &RecallWindow::cancelRequested);
        QVERIFY(call(bridge, replies, QStringLiteral("close")).ok);
        QCOMPARE(cancelSpy.count(), 1);
    }
};

int main(int argc, char **argv)
{
    WebEngineRuntime::registerScheme();
    QApplication app(argc, argv);
    TestBridgeHosts test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_bridge_hosts.moc"