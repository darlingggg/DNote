#include <QtTest>

#include "SingleInstance.h"

#include <QSignalSpy>
#include <QUuid>

class TestSingleInstance : public QObject
{
    Q_OBJECT
private slots:
    void commandRoundTrip()
    {
        const QString key = QStringLiteral("DNote-test-")
            + QUuid::createUuid().toString(QUuid::WithoutBraces);
        SingleInstance first(key);
        QVERIFY(first.acquire());
        QSignalSpy spy(&first, &SingleInstance::commandReceived);

        SingleInstance second(key);
        QVERIFY(!second.acquire());
        QVERIFY(second.notifyExisting(QStringLiteral("new")));
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 3000);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("new"));
    }
};

QTEST_GUILESS_MAIN(TestSingleInstance)
#include "tst_singleinstance.moc"
