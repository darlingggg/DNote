#include <QtTest>

#include "DockRail.h"

#include <QApplication>
#include <QMouseEvent>

class TestDock : public QObject
{
    Q_OBJECT
private slots:
    void edgeHitTest()
    {
        const QRect available(100, 50, 1000, 800);
        QCOMPARE(DockRail::edgeAt(QPoint(105, 400), available), DockEdge::Left);
        QCOMPARE(DockRail::edgeAt(QPoint(1094, 400), available), DockEdge::Right);
        QCOMPARE(DockRail::edgeAt(QPoint(600, 53), available), DockEdge::Top);
        QCOMPARE(DockRail::edgeAt(QPoint(600, 400), available), DockEdge::None);
        QCOMPARE(DockRail::edgeAt(QPoint(103, 53), available), DockEdge::Top);
        // A wider margin makes points further from the edge dock too.
        QCOMPARE(DockRail::edgeAt(QPoint(115, 400), available, 20), DockEdge::Left);
        QCOMPARE(DockRail::edgeAt(QPoint(115, 400), available, 10), DockEdge::None);
    }

    void draggedWindowEdgeTriggersDock()
    {
        const QRect available(100, 50, 1000, 800);
        const QPoint cursorInside(500, 400); // stays on the top bar, far from the edge
        QCOMPARE(DockRail::edgeAt(QRect(100, 250, 380, 240), cursorInside, available),
                 DockEdge::Left);
        QCOMPARE(DockRail::edgeAt(QRect(720, 250, 380, 240), cursorInside, available),
                 DockEdge::Right);
        QCOMPARE(DockRail::edgeAt(QRect(400, 50, 380, 240), cursorInside, available),
                 DockEdge::Top);
        QCOMPARE(DockRail::edgeAt(QRect(400, 300, 380, 240), cursorInside, available),
                 DockEdge::None);
        // A window on another screen must not dock just because the cursor is
        // near this screen's edge.
        QCOMPARE(DockRail::edgeAt(QRect(2000, 300, 380, 240), cursorInside, available),
                 DockEdge::None);
    }

    void railSizeGrowsWithTabs()
    {
        QCOMPARE(DockRail::railSize(DockEdge::Left, 0), QSize(23, 23));
        QCOMPARE(DockRail::railSize(DockEdge::Left, 3), QSize(23, 98));
        QCOMPARE(DockRail::railSize(DockEdge::Top, 2), QSize(67, 23));
        // Very long rails are capped so they never exceed the screen.
        QCOMPARE(DockRail::railSize(DockEdge::Right, 100), QSize(23, 800));
    }

    void railGeometryIsCenteredOnEachEdge()
    {
        const QRect available(100, 50, 1000, 800);
        QCOMPARE(DockRail::railGeometry(available, DockEdge::Left, 3),
                 QRect(100, 50 + (800 - 98) / 2, 23, 98));
        QCOMPARE(DockRail::railGeometry(available, DockEdge::Right, 3),
                 QRect(100 + 1000 - 23, 50 + (800 - 98) / 2, 23, 98));
        QCOMPARE(DockRail::railGeometry(available, DockEdge::Top, 2),
                 QRect(100 + (1000 - 67) / 2, 50, 67, 23));
    }

    void railTabsResizeTheWidget()
    {
        DockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
        QList<DockTab> tabs;
        for (int i = 0; i < 3; ++i) {
            DockTab tab;
            tab.id = QString::number(i);
            tab.title = QStringLiteral("便签 %1").arg(i);
            tab.paper = QColor(QStringLiteral("#FFF3C4"));
            tab.ink = QColor(QStringLiteral("#2B2B2B"));
            tabs.append(tab);
        }
        rail.setTabs(tabs);
        QCOMPARE(rail.size(), QSize(23, 98));
        QCOMPARE(rail.edge(), DockEdge::Left);
        QCOMPARE(rail.screenName(), QStringLiteral("TEST-1"));
    }

    void railDragRequestsMoveAndClickExpands()
    {
        DockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
        DockTab tab;
        tab.id = QStringLiteral("note-1");
        tab.title = QStringLiteral("便签");
        tab.paper = QColor(QStringLiteral("#FFF3C4"));
        tab.ink = QColor(QStringLiteral("#2B2B2B"));
        rail.setTabs({tab});
        rail.move(100, 100);
        rail.show();
        QApplication::processEvents();

        bool expanded = false;
        DockEdge movedEdge = DockEdge::None;
        QString movedScreen;
        connect(&rail, &DockRail::expandRequested, this, [&expanded](const QString &) {
            expanded = true;
        });
        connect(&rail, &DockRail::moveRequested, this,
                [&movedEdge, &movedScreen](DockEdge edge, const QString &screen) {
                    movedEdge = edge;
                    movedScreen = screen;
                });

        const QPoint local(10, 18);
        const QPoint global = rail.mapToGlobal(local);
        QMouseEvent press(QEvent::MouseButtonPress, local, global,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&rail, &press);
        QMouseEvent move(QEvent::MouseMove, local + QPoint(120, 0), global + QPoint(120, 0),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&rail, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, local + QPoint(120, 0),
                            global + QPoint(120, 0), Qt::LeftButton, Qt::NoButton,
                            Qt::NoModifier);
        QApplication::sendEvent(&rail, &release);

        QCOMPARE(movedEdge != DockEdge::None, true);
        QVERIFY(!expanded);
    }

    void railSmallDragStillExpands()
    {
        DockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
        DockTab tab;
        tab.id = QStringLiteral("note-1");
        tab.paper = QColor(QStringLiteral("#FFF3C4"));
        tab.ink = QColor(QStringLiteral("#2B2B2B"));
        rail.setTabs({tab});
        rail.move(100, 100);
        rail.show();
        QApplication::processEvents();

        bool expanded = false;
        bool moved = false;
        connect(&rail, &DockRail::expandRequested, this, [&expanded](const QString &) {
            expanded = true;
        });
        connect(&rail, &DockRail::moveRequested, this, [&moved](DockEdge, const QString &) {
            moved = true;
        });

        const QPoint local(10, 18);
        const QPoint global = rail.mapToGlobal(local);
        QMouseEvent press(QEvent::MouseButtonPress, local, global,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&rail, &press);
        QMouseEvent move(QEvent::MouseMove, local + QPoint(2, 0), global + QPoint(2, 0),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&rail, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, local + QPoint(2, 0),
                            global + QPoint(2, 0), Qt::LeftButton, Qt::NoButton,
                            Qt::NoModifier);
        QApplication::sendEvent(&rail, &release);

        QVERIFY(expanded);
        QVERIFY(!moved);
    }
};

QTEST_MAIN(TestDock)
#include "tst_dock.moc"
