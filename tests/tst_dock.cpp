#include <QtTest>

#include "DockRail.h"
#include "MagicLampAnimation.h"

#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointer>
#include <QScreen>
#include <QSignalSpy>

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

    void previewGeometryFollowsEdgeAndClamps()
    {
        const QRect available(100, 50, 1000, 800);
        const QRect leftRail(100, 300, 23, 100);
        const QRect leftTab(103, 304, 17, 28);
        QCOMPARE(DockRail::previewGeometry(leftRail, leftTab, DockEdge::Left, available),
                 QRect(131, 288, 208, 58));

        const QRect rightRail(1077, 300, 23, 100);
        const QRect rightTab(1080, 304, 17, 28);
        QCOMPARE(DockRail::previewGeometry(rightRail, rightTab, DockEdge::Right, available),
                 QRect(861, 288, 208, 58));

        const QRect topRail(400, 50, 100, 23);
        const QRect topTab(404, 53, 28, 17);
        QCOMPARE(DockRail::previewGeometry(topRail, topTab, DockEdge::Top, available),
                 QRect(313, 81, 208, 58));

        // The card must stay inside the work area even next to a screen corner.
        QCOMPARE(DockRail::previewGeometry(QRect(1060, 300, 23, 36), leftTab,
                                           DockEdge::Left, available),
                 QRect(892, 288, 208, 58));
        QCOMPARE(DockRail::previewGeometry(QRect(100, 300, 23, 36), leftTab,
                                           DockEdge::Right, available),
                 QRect(100, 288, 208, 58));
        QCOMPARE(DockRail::previewGeometry(QRect(400, 830, 100, 23), topTab,
                                           DockEdge::Top, available),
                 QRect(313, 792, 208, 58));
    }

    void previewContentNormalizesTextAndFallsBack()
    {
        DockPreview preview;
        const QColor paper(QStringLiteral("#FFF3C4"));
        preview.setContent(QStringLiteral("第一行\n\t第二行"), paper, DockEdge::Top);
        QCOMPARE(preview.previewText(), QStringLiteral("第一行 第二行"));
        QCOMPARE(preview.paper(), paper);
        QCOMPARE(preview.edge(), DockEdge::Top);

        preview.setContent(QStringLiteral("   "), paper, DockEdge::Left);
        QCOMPARE(preview.previewText(), QStringLiteral("空白便签"));
        QCOMPARE(preview.edge(), DockEdge::Left);

        // Long previews are truncated without leaving a lone surrogate.
        QString longText(399, QLatin1Char('a'));
        longText.append(QStringLiteral("😀尾巴"));
        preview.setContent(longText, paper, DockEdge::Left);
        QVERIFY(preview.previewText().size() <= 401);
        QVERIFY(preview.previewText().endsWith(QStringLiteral("…")));
        QVERIFY(!preview.previewText().at(preview.previewText().size() - 2).isHighSurrogate());
    }

    void previewPaintsTintedCardAndColorStrip()
    {
        DockPreview preview;
        const QColor paper(QStringLiteral("#FFF3C4"));
        preview.setContent(QStringLiteral("预览文字"), paper, DockEdge::Left);
        preview.setProgress(1.0);
        preview.show();
        QApplication::processEvents();
        const QPixmap shot = preview.grab();
        QVERIFY(!shot.isNull());
        const QImage image = shot.toImage().convertToFormat(QImage::Format_ARGB32);
        int opaque = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixelColor(x, y).alpha() > 200)
                    ++opaque;
            }
        }
        QVERIFY(opaque > 1000);
        QCOMPARE(image.pixelColor(16, 28), paper);
        preview.hide();
    }

    void hoverShowsPreviewCardAndLeaveOrDragHidesIt()
    {
        DockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
        DockTab tab;
        tab.id = QStringLiteral("note-1");
        tab.title = QStringLiteral("标题");
        tab.preview = QStringLiteral("第一行\n第二行");
        tab.paper = QColor(QStringLiteral("#D8F6E5"));
        tab.ink = QColor(QStringLiteral("#2B2B2B"));
        rail.setTabs({tab});
        rail.move(100, 100);
        rail.show();
        QApplication::processEvents();

        QVERIFY(!rail.findChild<DockPreview *>());
        const QPoint local(10, 18);
        const QPoint global = rail.mapToGlobal(local);
        QMouseEvent move(QEvent::MouseMove, local, global,
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&rail, &move);
        QVERIFY(!rail.findChild<DockPreview *>());

        DockPreview *preview = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((preview = rail.findChild<DockPreview *>()) != nullptr, 1000);
        QTRY_VERIFY_WITH_TIMEOUT(preview->isVisible(), 1000);
        QTRY_VERIFY_WITH_TIMEOUT(preview->progress() >= 0.999, 1000);
        QCOMPARE(preview->previewText(), QStringLiteral("第一行 第二行"));
        QCOMPARE(preview->paper(), tab.paper);
        QCOMPARE(preview->edge(), DockEdge::Left);

        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        const QPoint railOrigin = rail.mapToGlobal(QPoint(0, 0));
        const QRect railRect(railOrigin, rail.size());
        const QRect localTab(3, 4, 17, 28);
        const QRect globalTab(railOrigin + localTab.topLeft(), localTab.size());
        QCOMPARE(preview->geometry(),
                 DockRail::previewGeometry(railRect, globalTab, DockEdge::Left,
                                           screen->availableGeometry()));

        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(&rail, &leave);
        QTRY_VERIFY_WITH_TIMEOUT(!preview->isVisible(), 1000);

        // Hovering again and starting a drag cancels the preview immediately.
        QApplication::sendEvent(&rail, &move);
        QTRY_VERIFY_WITH_TIMEOUT(preview->isVisible(), 1000);
        QMouseEvent press(QEvent::MouseButtonPress, local, global,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&rail, &press);
        QVERIFY(!preview->isVisible());
        QMouseEvent release(QEvent::MouseButtonRelease, local, global,
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&rail, &release);
        QApplication::sendEvent(&rail, &leave);

        // Hiding the rail must also hide its preview card immediately.
        QApplication::sendEvent(&rail, &move);
        QTRY_VERIFY_WITH_TIMEOUT(preview->isVisible(), 1000);
        rail.hide();
        QVERIFY(!preview->isVisible());
    }

    void magicLampBoundsCoverStartAndEnd()
    {
        const QRect start(100, 100, 240, 160);
        const QRect end(10, 200, 17, 28);
        const QRect bounds = MagicLampAnimation::animationBounds(start, end);
        QVERIFY(bounds.contains(start));
        QVERIFY(bounds.contains(end));

        // KWin's quadratic displacement stretches the mesh toward the dock edge
        // beyond the simple start/end union.
        const QRect area(100, 100, 400, 300);
        const QRect leftBounds = MagicLampAnimation::animationBounds(
            area, QRect(10, 300, 17, 28), DockEdge::Left);
        QVERIFY(leftBounds.left() < area.left());
        const QRect topBounds = MagicLampAnimation::animationBounds(
            area, QRect(500, 20, 17, 28), DockEdge::Top);
        QVERIFY(topBounds.top() < area.top());
    }

    void magicLampAnimationFinishesAndDeletes()
    {
        QPixmap snapshot(120, 80);
        snapshot.fill(QColor(QStringLiteral("#FFF3C4")));
        const QRect start(100, 100, 120, 80);
        const QRect end(20, 200, 17, 28);
        auto *animation = new MagicLampAnimation(snapshot, start, end, DockEdge::Left);
        QCOMPARE(animation->startRect(), start);
        QCOMPARE(animation->endRect(), end);
        QCOMPARE(animation->edge(), DockEdge::Left);
        QCOMPARE(animation->geometry(),
                 MagicLampAnimation::animationBounds(start, end, DockEdge::Left));
        QPointer<MagicLampAnimation> guard(animation);
        QSignalSpy finished(animation, &MagicLampAnimation::finished);
        bool hiddenOnFinished = false;
        connect(animation, &MagicLampAnimation::finished, this,
                [&hiddenOnFinished, &guard] {
                    hiddenOnFinished = guard && !guard->isVisible();
                });

        animation->start();
        QVERIFY(guard);
        QVERIFY(guard->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(guard && guard->progress() > 0.0, 1000);
        QTRY_VERIFY_WITH_TIMEOUT(guard.isNull(), 2000);
        QCOMPARE(finished.count(), 1);
        QVERIFY(hiddenOnFinished);
    }

    void magicLampAnimationDoesNotDoubleBlendTranslucentPixels()
    {
        QPixmap snapshot(80, 80);
        snapshot.fill(QColor(255, 0, 0, 100));
        MagicLampAnimation animation(snapshot, QRect(100, 100, 80, 80),
                                     QRect(10, 200, 17, 28), DockEdge::Left);
        animation.setProgress(0.0);
        animation.show();
        QApplication::processEvents();
        const QImage image = animation.grab().toImage()
            .convertToFormat(QImage::Format_ARGB32);
        int maxAlpha = 0;
        int translucentPixels = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const int alpha = qAlpha(image.pixel(x, y));
                maxAlpha = std::max(maxAlpha, alpha);
                if (alpha > 0)
                    ++translucentPixels;
            }
        }
        QVERIFY(translucentPixels > 1000);
        QVERIFY2(maxAlpha <= 101,
                 qPrintable(QStringLiteral("shared triangle edge doubled alpha to %1")
                                .arg(maxAlpha)));
        animation.hide();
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
