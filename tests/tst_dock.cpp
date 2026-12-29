#include <QtTest>

#include "DockRail.h"

#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include <QPixmap>
#include <QScreen>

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
        QCOMPARE(DockRail::edgeAt(QRect(-80, 250, 380, 240), cursorInside, available),
                 DockEdge::Left);
        QCOMPARE(DockRail::edgeAt(QRect(990, 0, 380, 240), QPoint(1050, 80), available),
                 DockEdge::Right);
        QCOMPARE(DockRail::edgeAt(QRect(990, 0, 380, 240), QPoint(1050, 55), available),
                 DockEdge::Top);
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
        QCOMPARE(DockRail::railSize(DockEdge::Right, 100), QSize(23, 780));
    }

    void scrollToLastTabOnSmallScreen()
    {
        const QRect available(-800, 0, 800, 480);
        QList<DockTab> tabs;
        for (int i = 0; i < 50; ++i) {
            DockTab tab;
            tab.id = QString::number(i);
            tabs.append(tab);
        }
        for (DockEdge edge : {DockEdge::Top, DockEdge::Right}) {
            DockRail rail(edge, QStringLiteral("TEST"));
            rail.setTabs(tabs, available);
            const QRect bounds = DockRail::railGeometry(available, edge, tabs.size());
            QCOMPARE(rail.size(), bounds.size());
            QVERIFY(available.contains(bounds));
            const QPoint last = edge == DockEdge::Top ? QPoint(rail.width() - 18, 11)
                                                       : QPoint(11, rail.height() - 18);
            QWheelEvent wheel(last, last, {}, QPoint(0, -120 * 50), Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(&rail, &wheel);
            QSignalSpy expanded(&rail, &DockRail::expandRequested);
            QTest::mouseClick(&rail, Qt::LeftButton, Qt::NoModifier, last);
            QCOMPARE(expanded.size(), 1);
            QCOMPARE(expanded.first().first().toString(), QStringLiteral("49"));
            rail.setTabs({tabs.first()}, available);
            QTest::mouseClick(&rail, Qt::LeftButton, Qt::NoModifier, rail.rect().center());
            QCOMPARE(expanded.last().first().toString(), QStringLiteral("0"));
        }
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

    void railContainerUsesLiquidGlassStyle()
    {
        DockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
        rail.setTabs({});
        rail.show();
        QApplication::processEvents();
        const QPixmap shot = rail.grab();
        QVERIFY(!shot.isNull());
        const QImage image = shot.toImage().convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(image.size(), QSize(23, 23));

        // The shell is now a translucent cool-tinted glass body instead of the
        // previous near-opaque warm-white block.
        const QColor leadingGlass = image.pixelColor(11, 6);
        const QColor trailingGlass = image.pixelColor(11, 17);
        QVERIFY(leadingGlass.alpha() > 80 && leadingGlass.alpha() < 210);
        QVERIFY(trailingGlass.alpha() > 80 && trailingGlass.alpha() < 210);
        QVERIFY(leadingGlass.alpha() > trailingGlass.alpha());
        QVERIFY(leadingGlass.blue() > leadingGlass.red());
        QVERIFY(trailingGlass.blue() > trailingGlass.red());

        // A bright inner rim on the leading edge and a darker cool outer edge
        // give the capsule its glass thickness.
        const QColor leadingRim = image.pixelColor(11, 1);
        const QColor trailingEdge = image.pixelColor(22, 11);
        QVERIFY(leadingRim.alpha() > leadingGlass.alpha() + 25);
        QVERIFY(leadingRim.lightness() > 220);
        QVERIFY(trailingEdge.alpha() < 210);

        // Drawn tabs remain untouched on top of the glass container.
        DockTab tab;
        tab.id = QStringLiteral("note-1");
        tab.title = QStringLiteral("便签");
        tab.paper = QColor(QStringLiteral("#FFF3C4"));
        tab.ink = QColor(QStringLiteral("#2B2B2B"));
        rail.setTabs({tab});
        rail.show();
        QApplication::processEvents();
        const QImage withTab = rail.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        const QColor tabCenter = withTab.pixelColor(13, 18);
        QVERIFY(tabCenter.alpha() > 220);
        QVERIFY(tabCenter.red() > tabCenter.blue() + 10);
        rail.hide();

        // The horizontal top-edge capsule uses the same glass treatment.
        DockRail topRail(DockEdge::Top, QStringLiteral("TEST-1"));
        topRail.setTabs({tab, tab});
        topRail.show();
        QApplication::processEvents();
        const QImage topImage = topRail.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(topImage.size(), QSize(67, 23));
        const QColor topGlass = topImage.pixelColor(2, 11);
        QVERIFY(topGlass.alpha() > 80 && topGlass.alpha() < 210);
        QVERIFY(topGlass.blue() > topGlass.red());
        topRail.hide();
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

    void taskProgressAcrossFormats()
    {
        Note note;
        note.contentHtml = QStringLiteral(R"(<p data-checked="true">☑ 已完成</p>
            <p data-checked="false">☐ <b>复核</b> A &amp; B</p>)");
        DockTasks tasks = DockTasks::fromNote(note);
        QCOMPARE(tasks.total, 2);
        QCOMPARE(tasks.done, 1);
        QCOMPARE(tasks.next, QStringLiteral("复核 A & B"));
        DockPreview card;
        card.setContent(QStringLiteral("发布清单"), QColor("#D8F6E5"), DockEdge::Left, tasks);
        card.setProgress(1);
        QCOMPARE(card.height(), 82);
        const QImage image = card.grab().toImage();
        QVERIFY(image.pixelColor(54, 40).green() > image.pixelColor(54, 40).red() + 60);
        if (qEnvironmentVariableIsSet("DNOTE_PREVIEW"))
            QVERIFY(image.save(QStringLiteral("dock-preview.png")));
        card.setContent(QStringLiteral("正文"), QColor("#D8F6E5"), DockEdge::Left);
        QCOMPARE(card.height(), 58);

        note.contentHtml = QStringLiteral(R"(<ul><li data-type="taskItem" data-checked="false"><label>
            <input type="checkbox"><span></span></label><div><p>整理资料</p><ul>
            <li data-checked="true"><div><p>已归档</p></div></li></ul></div></li></ul>)");
        tasks = DockTasks::fromNote(note);
        QCOMPARE(tasks.total, 2);
        QCOMPARE(tasks.done, 1);
        QCOMPARE(tasks.next, QStringLiteral("整理资料"));

        note.contentHtml.clear();
        note.plainText = QStringLiteral("清单\n☑ 取件\n  ☐ 签字\n☐ 归档");
        tasks = DockTasks::fromNote(note);
        QCOMPARE(tasks.total, 3);
        QCOMPARE(tasks.done, 1);
        QCOMPARE(tasks.next, QStringLiteral("签字"));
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
