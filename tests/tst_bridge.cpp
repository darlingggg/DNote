#include "BridgeDto.h"
#include "WebBridge.h"
#include "model/Note.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

namespace {

class EchoBridge : public WebBridge
{
public:
    using WebBridge::WebBridge;

protected:
    BridgeResult handle(const QString &method, const QJsonObject &params) override
    {
        if (method == QLatin1String("echo"))
            return BridgeResult::success(params);
        if (method == QLatin1String("notify"))
            sendEvent(QStringLiteral("ping"), params);
        if (method == QLatin1String("fail"))
            return BridgeResult::failure(QStringLiteral("失败"));
        return BridgeResult::failure(QStringLiteral("未知方法"));
    }
};

} // namespace

class TestBridge : public QObject
{
    Q_OBJECT
private slots:
    void requestRepliesWithResultEnvelope()
    {
        EchoBridge bridge;
        QSignalSpy spy(&bridge, &WebBridge::reply);
        bridge.request(QStringLiteral("1"), QStringLiteral("echo"), QStringLiteral("{\"a\":1}"));

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("1"));
        QVERIFY(spy.at(0).at(1).toBool());
        const QJsonObject envelope = QJsonDocument::fromJson(spy.at(0).at(2).toString().toUtf8()).object();
        QCOMPARE(envelope.value(QStringLiteral("result")).toObject().value(QStringLiteral("a")).toInt(), 1);
    }

    void requestReportsErrors()
    {
        EchoBridge bridge;
        QSignalSpy spy(&bridge, &WebBridge::reply);
        bridge.request(QStringLiteral("b"), QStringLiteral("fail"), QString());
        QCOMPARE(spy.count(), 1);
        QVERIFY(!spy.at(0).at(1).toBool());
        const QJsonObject envelope = QJsonDocument::fromJson(spy.at(0).at(2).toString().toUtf8()).object();
        QCOMPARE(envelope.value(QStringLiteral("error")).toString(), QStringLiteral("失败"));

        bridge.request(QStringLiteral("c"), QStringLiteral("echo"), QStringLiteral("not json"));
        QCOMPARE(spy.count(), 2);
        QVERIFY(!spy.at(1).at(1).toBool());
    }

    void eventsCarryJsonPayload()
    {
        EchoBridge bridge;
        QSignalSpy spy(&bridge, &WebBridge::notify);
        bridge.request(QStringLiteral("d"), QStringLiteral("notify"), QStringLiteral("{\"value\":2}"));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("ping"));
        const QJsonObject payload = QJsonDocument::fromJson(spy.at(0).at(1).toString().toUtf8()).object();
        QCOMPARE(payload.value(QStringLiteral("value")).toInt(), 2);
    }

    void attachmentDtoUsesMediaScheme()
    {
        const QJsonObject dto = BridgeDto::attachment(QStringLiteral("note-1"), QStringLiteral("/data/attachments/note-1/a.png"));
        QCOMPARE(dto.value(QStringLiteral("filename")).toString(), QStringLiteral("a.png"));
        QCOMPARE(dto.value(QStringLiteral("url")).toString(), QStringLiteral("dnote://media/note-1/a.png"));
        QCOMPARE(dto.value(QStringLiteral("path")).toString(), QStringLiteral("/data/attachments/note-1/a.png"));
        QCOMPARE(BridgeDto::mediaUrl(QStringLiteral("note-1"), QStringLiteral("/data/note-1/a#b?.png")),
                 QStringLiteral("dnote://media/note-1/a%23b%3F.png"));
    }

    void noteJsonCarriesContentJson()
    {
        Note note;
        note.id = QStringLiteral("id");
        note.contentJson = QStringLiteral("{\"type\":\"doc\"}");
        const Note restored = Note::fromJson(note.toJson());
        QCOMPARE(restored.contentJson, note.contentJson);
    }
};

QTEST_GUILESS_MAIN(TestBridge)
#include "tst_bridge.moc"
