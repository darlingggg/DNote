#include "NoteWindow.h"
#include "NoteTopBar.h"
#include "DockRail.h"
#include "DeleteZone.h"
#include <QMessageBox>
#include "LibraryWindow.h"
#include "PreferencesWindow.h"
#include "NoteEditor.h"
#include <QPointer>
#include <QToolButton>
#include <memory>
#include <vector>
#include "NoteStore.h"
#include "NoteManager.h"
#include "Settings.h"
#include "WebSurface.h"

#include <QApplication>
#include <QScreen>
#include <QBuffer>
#include <QLineEdit>
#include <QStandardPaths>
#include <QtTest>

namespace {
QVariant run(Platform::WebView *view, const QString &source)
{
    QEventLoop wait;
    QVariant value;
    bool done = false;
    view->evaluate(source, [&, guard = QPointer<QEventLoop>(&wait)](const QVariant &result) {
        if (!guard) return;
        done = true;
        value = result;
        wait.quit();
    });
    if (!done) {
        QTimer::singleShot(8000, &wait, &QEventLoop::quit);
        wait.exec();
    }
    return value;
}

void key(Platform::WebView *view, const QString &name, bool ctrl = false)
{
    run(view, QStringLiteral(R"JS(
        document.activeElement.dispatchEvent(new KeyboardEvent('keydown', {
            key: '%1', code: '%1'.length === 1 ? 'Key' + '%1'.toUpperCase() : '%1',
            ctrlKey: %2, bubbles: true, cancelable: true
        }))
    )JS").arg(name, ctrl ? QStringLiteral("true") : QStringLiteral("false")));
}

void drag(Platform::WebView *view, const QString &selector, int dx, int dy = 0)
{
    run(view, QStringLiteral(R"JS(
        (() => {
          const target = document.querySelector('%1')
          const rect = target.getBoundingClientRect()
          const x = rect.left + (%2 < 0 ? rect.width - 10 : 10)
          for (const [type, scale] of [['pointerdown', 0], ['pointermove', .6], ['pointerup', 1]])
            target.dispatchEvent(new PointerEvent(type, { bubbles: true, isPrimary: true, pointerId: 1,
              button: type === 'pointermove' ? -1 : 0, clientX: x + %2 * scale, clientY: rect.top + 12 + %3 * scale }))
        })()
    )JS").arg(selector).arg(dx).arg(dy));
}

QPixmap preview(QWidget *window)
{
    // A native browser child is composed outside the Qt backing store.
    auto *screen = window->screen();
    const auto origin = window->mapToGlobal(QPoint(0, 0)) - screen->geometry().topLeft();
#ifdef Q_OS_LINUX
    return screen->grabWindow(window->winId());
#endif
    const int inset = 20;
    return screen->grabWindow(0, origin.x() + inset, origin.y() + inset,
                              window->width() - 2 * inset, window->height() - 2 * inset);
}

bool ready(Platform::WebView *view)
{
    return view->isPageReady() && run(view, QStringLiteral("!!document.querySelector('.tiptap')")).toBool();
}
}

class TestWebUi : public QObject
{
    Q_OBJECT
private slots:
    void firstFrameUsesNotePaper()
    {
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.customColor = QStringLiteral("#253548");
        note.contentHtml = QStringLiteral("<p>深色便签</p>");
        NoteWindow window(note);
        auto *view = window.findChild<Platform::WebView *>();
        QVERIFY(view);
        const QColor paper(note.customColor);
        QCOMPARE(view->palette().color(QPalette::Window), paper);
        QVERIFY(!view->isPageReady());
        window.show();
        // Optional desktop probe. Sample only a small empty patch inside
        // this test note, never the clipboard or another application's data.
        if (qEnvironmentVariableIsSet("DNOTE_CHECK_FRAMES")) {
            QElapsedTimer clock;
            clock.start();
            int whiteFrames = 0, samples = 0;
            qint64 visible = -1;
            while (clock.elapsed() < 15000) {
                QTest::qWait(15);
                if (visible < 0 && view->isPageReady())
                    visible = clock.elapsed();
                auto *screen = window.screen();
                const auto point = view->mapToGlobal(view->rect().center()) - screen->geometry().topLeft();
                const auto patch = screen->grabWindow(0, point.x(), point.y(), 8, 8).toImage();
                if (!patch.isNull()) {
                    const auto color = patch.pixelColor(3, 3);
                    if (color.red() > 235 && color.green() > 235 && color.blue() > 235)
                        ++whiteFrames;
                    ++samples;
                }
                if (visible >= 0 && clock.elapsed() - visible > 500) break;
            }
            qInfo() << "initial paint (ms)" << visible << "samples" << samples << "white" << whiteFrames;
            QVERIFY(samples > 0);
            QCOMPARE(whiteFrames, 0);
        }
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
        QCOMPARE(run(view, QStringLiteral("getComputedStyle(document.querySelector('.sticky')).backgroundColor")).toString(),
                 QStringLiteral("rgb(37, 53, 72)"));
        QVERIFY(run(view, QStringLiteral("innerWidth > 300 && innerHeight > 200")).toBool());
        QCOMPARE(run(view, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(),
                 QStringLiteral("深色便签"));
    }

    void selectionAndReload()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>开头<strong>一</strong></p><p>二<br>三</p><p></p>"
                                          "<ul><li><p>四</p></li><li><p>五</p></li></ul>"
                                          "<p>六结尾</p>");
        note.pinned = false;
        NoteWindow window(note);
        window.setEditing(true);
        window.show();
        auto *view = window.findChild<Platform::WebView *>();
        QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 10000);
        QCOMPARE(window.snapshot().contentHtml, note.contentHtml);
        run(view, QStringLiteral(R"JS(
            const body = document.querySelector('.tiptap')
            body.focus()
            const range = document.createRange()
            range.setStart(body.querySelector('strong').firstChild, 0)
            range.setEnd(body.lastElementChild.firstChild, 1)
            getSelection().removeAllRanges()
            getSelection().addRange(range)
        )JS"));
        QTest::qWait(100);
        const auto copied = run(view, QStringLiteral(R"JS(
            const data = new DataTransfer()
            body.dispatchEvent(new ClipboardEvent('copy', {clipboardData:data, bubbles:true, cancelable:true}))
            ;[data.getData('text/plain'), data.getData('text/html')]
        )JS")).toList();
        QCOMPARE(copied.size(), 2);
        QCOMPARE(copied.first().toString(), QStringLiteral("一\n二\n三\n\n四\n五\n六"));
        QVERIFY(copied.last().toString().contains("<strong>"));
        QSignalSpy saved(&window, &NoteWindow::saveRequested);
        run(view, QStringLiteral("document.execCommand('insertText', false, '中文输入')"));
        QTRY_COMPARE(window.snapshot().plainText, QStringLiteral("开头中文输入结尾"));
        QTRY_VERIFY_WITH_TIMEOUT(!saved.isEmpty(), 2000);
        QVERIFY(store.save(window.snapshot()));
        const auto restored = store.loadAll();
        QCOMPARE(restored.size(), 1);
        NoteWindow second(restored.first());
        second.show();
        auto *reloaded = second.findChild<Platform::WebView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(reloaded), 10000);
        QCOMPARE(run(reloaded, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(),
                 QStringLiteral("开头中文输入结尾"));
    }

    void dragToDeleteAndCancel()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.filePath(QStringLiteral("DNote.conf")));
        settings.setFirstRun(false);
        settings.setDockAtEdges(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.plainText = QStringLiteral("保留这张便签");
        note.contentHtml = QStringLiteral("<p>保留这张便签</p>");
        QVERIFY(store.save(note));
        NoteManager manager(&store, &settings);
        manager.load();
        NoteWindow *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            auto *candidate = qobject_cast<NoteWindow *>(widget);
            if (candidate && candidate->note().id == note.id && candidate->isVisible())
                window = candidate;
        }
        QVERIFY(window);
        auto *view = window->findChild<Platform::WebView *>();
        auto *bar = window->findChild<NoteTopBar *>();
        QVERIFY(view && bar);
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
        const QPoint origin = window->pos();
        const QPoint grip = bar->mapToGlobal(QPoint(18, 16));
        const QRect area = window->screen()->availableGeometry();
        const QPoint target(area.center().x() - window->width() / 2 + grip.x() - origin.x(),
                            area.bottom() - 5);
        auto send = [bar](QEvent::Type type, QPoint global) {
            QMouseEvent event(type, bar->mapFromGlobal(global), global,
                              type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                              Qt::NoModifier);
            QApplication::sendEvent(bar, &event);
        };
        send(QEvent::MouseButtonPress, grip);
        send(QEvent::MouseMove, target);
        auto *zone = window->findChild<DeleteZone *>();
        QVERIFY(zone && zone->isVisible());
        QCOMPARE(zone->geometry().bottom(), area.bottom());
        QTest::qWait(200);
        if (qEnvironmentVariableIsSet("DNOTE_PREVIEW"))
            QVERIFY(zone->grab().save(QStringLiteral("delete-zone.png")));
        QTest::keyClick(bar, Qt::Key_Escape);
        QVERIFY(!zone->isVisible());
        QCOMPARE(window->pos(), origin);
        QCOMPARE(manager.notes().size(), 1);

        send(QEvent::MouseButtonPress, grip);
        send(QEvent::MouseMove, target);
        send(QEvent::MouseMove, grip);
        send(QEvent::MouseButtonRelease, grip);
        QVERIFY(!zone->isVisible());
        QCOMPARE(manager.notes().size(), 1);

        for (auto choice : {QMessageBox::No, QMessageBox::Yes}) {
            send(QEvent::MouseButtonPress, bar->mapToGlobal(QPoint(18, 16)));
            send(QEvent::MouseMove, target);
            QVERIFY(zone->isVisible());
            bool prompted = false;
            QTimer answer;
            connect(&answer, &QTimer::timeout, this, [&] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!box)
                    return;
                prompted = true;
                box->button(choice)->click();
            });
            answer.start(30);
            send(QEvent::MouseButtonRelease, target);
            answer.stop();
            QVERIFY(prompted);
            if (choice == QMessageBox::No) {
                QCOMPARE(store.loadAll().first().plainText, note.plainText);
                QVERIFY(window->isVisible());
                QCOMPARE(window->pos(), origin);
            }
        }
        QVERIFY(manager.notes().isEmpty());
        QVERIFY(store.loadAll().isEmpty());
    }

    void dragPreviewAndExpandOnEachEdge()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.filePath(QStringLiteral("DNote.conf")));
        settings.setFirstRun(false);
        settings.setDockAtEdges(true);
        NoteManager manager(&store, &settings);
        const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
        const QList<DockEdge> edges{DockEdge::Left, DockEdge::Right, DockEdge::Top};
        const QList<QPoint> targets{{area.left() + 1, area.center().y()},
                                    {area.right() - 1, area.center().y()},
                                    {area.center().x(), area.top() + 1}};
        auto visibleNote = [](const QString &id) -> NoteWindow * {
            for (auto *widget : QApplication::topLevelWidgets()) {
                auto *window = qobject_cast<NoteWindow *>(widget);
                if (window && window->isVisible() && window->note().id == id)
                    return window;
            }
            return nullptr;
        };
        QStringList ids;
        for (const auto edge : edges) {
            Note note;
            note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            ids.append(note.id);
            note.plainText = dockEdgeToKey(edge);
            note.contentHtml = QStringLiteral("<p>%1</p>").arg(note.plainText);
            QVERIFY(store.save(note));
        }
        manager.load();
        for (int i = 0; i < edges.size(); ++i) {
            auto *window = visibleNote(ids[i]);
            QVERIFY(window);
            auto *view = window->findChild<Platform::WebView *>();
            QVERIFY(view);
            QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
            auto *bar = window->findChild<NoteTopBar *>();
            QVERIFY(bar);
            auto send = [bar](QEvent::Type type, QPoint global, Qt::MouseButton button,
                              Qt::MouseButtons buttons) {
                QMouseEvent event(type, bar->mapFromGlobal(global), global, button, buttons, Qt::NoModifier);
                QApplication::sendEvent(bar, &event);
            };
            send(QEvent::MouseButtonPress, bar->mapToGlobal(QPoint(18, 16)), Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, targets[i], Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, targets[i], Qt::LeftButton, Qt::NoButton);
            QVERIFY(!visibleNote(ids[i]));
        }
        for (int i = 0; i < edges.size(); ++i) {
            DockRail *rail = nullptr;
            for (auto *widget : QApplication::topLevelWidgets()) {
                auto *candidate = qobject_cast<DockRail *>(widget);
                if (candidate && candidate->isVisible() && candidate->edge() == edges[i])
                    rail = candidate;
            }
            QVERIFY(rail);
            QCOMPARE(rail->tabs().size(), 1);
            QCOMPARE(rail->tabs().first().id, ids[i]);
            const QPoint pos = rail->rect().center();
            QMouseEvent hover(QEvent::MouseMove, pos, rail->mapToGlobal(pos),
                              Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(rail, &hover);
            QTRY_VERIFY(rail->findChild<DockPreview *>());
            auto *card = rail->findChild<DockPreview *>();
            QTRY_VERIFY(card->isVisible());
            QCOMPARE(card->previewText(), dockEdgeToKey(edges[i]));
            QVERIFY(area.contains(card->geometry()));
            QTest::mouseClick(rail, Qt::LeftButton, Qt::NoModifier, pos);
            auto *window = visibleNote(ids[i]);
            QVERIFY(window);
            const int inset = Theme::ShadowMargin;
            QVERIFY(area.contains(window->geometry().adjusted(inset, inset, -inset, -inset)));
            auto *view = window->findChild<Platform::WebView *>();
            QVERIFY(view);
            QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
            QCOMPARE(run(view, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(),
                     dockEdgeToKey(edges[i]));
        }
    }

    void collapseRestoresPendingWebEdit()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.filePath(QStringLiteral("DNote.conf")));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.pinned = false;
        note.contentHtml = QStringLiteral("<p>原文</p>");
        note.plainText = QStringLiteral("原文");
        QVERIFY(store.save(note));
        auto manager = std::make_unique<NoteManager>(&store, &settings);
        manager->load();
        const auto visibleNote = [&]() -> NoteWindow * {
            for (auto *widget : QApplication::topLevelWidgets()) {
                auto *window = qobject_cast<NoteWindow *>(widget);
                if (window && window->isVisible() && window->note().id == note.id)
                    return window;
            }
            return nullptr;
        };
        NoteWindow *window = visibleNote();
        QVERIFY(window);
        window->setEditing(true);
        auto *view = window->findChild<Platform::WebView *>();
        QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
        view->focusPage();
        key(view, QStringLiteral("f"), true);
        QTRY_VERIFY(run(view, QStringLiteral("!!document.querySelector('.find input')")).toBool());
        run(view, QStringLiteral(R"JS(
            const input = document.querySelector('.find input')
            Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value').set.call(input, '原文')
            input.dispatchEvent(new Event('input', { bubbles: true }))
        )JS"));
        QTRY_COMPARE(run(view, QStringLiteral("document.querySelector('.tiptap .find-result.current')?.textContent")).toString(),
                     note.plainText);
        QCOMPARE(window->snapshot().contentHtml, note.contentHtml);
        key(view, QStringLiteral("Escape"));
        QTRY_VERIFY(run(view, QStringLiteral("!document.querySelector('.find input')")).toBool());
        QCOMPARE(visibleNote(), window);
        run(view, QStringLiteral(R"JS(
            document.querySelector('.tiptap').focus()
            document.execCommand('selectAll')
            document.execCommand('insertText', false, '收纳前的修改')
        )JS"));
        const auto pending = QStringLiteral("收纳前的修改");
        QTRY_COMPARE(window->snapshot().plainText, pending);
        key(view, QStringLiteral("Escape"));
        QTRY_VERIFY(!visibleNote());
        QCOMPARE(manager->notes().first().plainText, pending);
        QVERIFY(manager->notes().first().dockEdge != DockEdge::None);
        QTest::qWait(600);
        QCOMPARE(store.loadAll().first().plainText, note.plainText);
        manager->expandDockedNote(note.id);
        window = visibleNote();
        QVERIFY(window);
        view = window->findChild<Platform::WebView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
        QCOMPARE(run(view, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(), pending);
        window->flushSave();
        QCOMPARE(store.loadAll().first().plainText, pending);
        QPointer<Platform::WebView> pageOwner(view);
        manager.reset();
        QVERIFY(pageOwner.isNull());
    }

    void noteActions()
    {
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.pinned = false;
        note.contentHtml = QStringLiteral("<p>项目计划</p>");
        note.title = QString(100, QChar(0x8ba1));
        NoteWindow window(note);
        window.resize(window.minimumSize());
        window.show();
        auto *view = window.findChild<Platform::WebView *>();
        auto *more = window.findChild<QToolButton *>(QStringLiteral("noteActions"));
        QVERIFY(more);
        // The native title bar can be clicked before React finishes mounting.
        more->click();
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
        QTRY_VERIFY(run(view, QStringLiteral("!!document.querySelector('.note-sheet')")).toBool());
        run(view, QStringLiteral("document.querySelectorAll('.paper-dot')[1].click()"));
        QTRY_COMPARE(window.snapshot().color, NoteColor::Mint);
        run(view, QStringLiteral("document.querySelector('.stepper button:last-child').click()"));
        QTRY_COMPARE(window.snapshot().fontPointSize, note.fontPointSize + 1);
        QTRY_VERIFY(run(view, QStringLiteral(
            "document.querySelector('.note-sheet').scrollHeight <= document.querySelector('.note-sheet').clientHeight")).toBool());
        QSignalSpy collapse(&window, &NoteWindow::collapseRequested);
        key(view, QStringLiteral("Escape"));
        QTRY_VERIFY(run(view, QStringLiteral("!document.querySelector('.note-sheet')")).toBool());
        QCOMPARE(collapse.size(), 0);
        more->click();
        QTRY_VERIFY(run(view, QStringLiteral("!!document.querySelector('.sheet-quick')")).toBool());
        run(view, QStringLiteral("document.querySelectorAll('.sheet-quick button')[1].click()"));
        QTRY_COMPARE(collapse.size(), 1);
    }

    void windowIsolation()
    {
        Note a, b;
        a.id = QStringLiteral("first");
        b.id = QStringLiteral("second");
        a.contentHtml = QStringLiteral("<p>Alpha</p>");
        b.contentHtml = QStringLiteral("<p>Bravo</p>");
        auto first = std::make_unique<NoteWindow>(a);
        NoteWindow second(b);
        first->show();
        second.show();
        auto *left = first->findChild<Platform::WebView *>();
        auto *right = second.findChild<Platform::WebView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(left) && ready(right), 15000);
        QCOMPARE(run(left, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(),
                 QStringLiteral("Alpha"));
        QCOMPARE(run(right, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(),
                 QStringLiteral("Bravo"));
        first.reset();
        second.findChild<QToolButton *>(QStringLiteral("noteActions"))->click();
        QTRY_VERIFY(run(right, QStringLiteral("!!document.querySelector('.note-sheet')")).toBool());
        run(right, QStringLiteral("document.querySelectorAll('.paper-dot')[2].click()"));
        QTRY_COMPARE(second.snapshot().color, NoteColor::Blue);
        QCOMPARE(second.snapshot().contentHtml, b.contentHtml);
    }

    void panels()
    {
        Note a, b;
        a.id = QStringLiteral("a");
        a.title = QStringLiteral("会议安排");
        a.plainText = QStringLiteral("周二上午讨论项目进展");
        b.id = QStringLiteral("b");
        b.inLibrary = true;
        b.color = NoteColor::Blue;
        b.plainText = QStringLiteral("城市与建筑、设计中的设计、艺术的故事");
        b.title = QStringLiteral("阅读清单");
        b.location = QStringLiteral("工作/资料");
        LibraryWindow library;
        library.setNotes({a, b});
        QSignalSpy opened(&library, &LibraryWindow::viewRequested);
        library.show();
        auto *view = library.findChild<Platform::WebView *>();
        QVERIFY(view);
        QTRY_COMPARE(run(view, QStringLiteral("document.querySelectorAll('.library-row').length")).toInt(), 2);
        run(view, QStringLiteral("document.querySelector('.folder-row .folder').click()"));
        QTRY_COMPARE(run(view, QStringLiteral("document.querySelectorAll('.library-row').length")).toInt(), 1);
        QVERIFY(run(view, QStringLiteral("document.querySelector('.library-row').textContent")).toString().contains(b.title));
        run(view, QStringLiteral("document.querySelector('.folders > button').click()"));
        QTRY_COMPARE(run(view, QStringLiteral("document.querySelectorAll('.library-row').length")).toInt(), 2);
        drag(view, QStringLiteral(".library-segment"), 90);
        QTRY_VERIFY(run(view, QStringLiteral("document.querySelector('.library-segment button:nth-of-type(2)').getAttribute('aria-pressed') === 'true'")).toBool());
        run(view, QStringLiteral("document.querySelector('.library-segment button:last-child').click()"));
        QTRY_COMPARE(run(view, QStringLiteral("document.querySelectorAll('.library-row').length")).toInt(), 1);
        QSignalSpy deleted(&library, &LibraryWindow::deleteRequested);
        drag(view, QStringLiteral(".library-row"), -14, 90);
        QVERIFY(!run(view, QStringLiteral("document.querySelector('.entry').dataset.open === 'true'")).toBool());
        drag(view, QStringLiteral(".library-row"), -80);
        QTRY_VERIFY(run(view, QStringLiteral("document.querySelector('.entry').dataset.open === 'true'")).toBool());
        QCOMPARE(opened.size(), 0);
        QCOMPARE(deleted.size(), 0);
        drag(view, QStringLiteral(".library-row"), 80);
        QTRY_VERIFY(run(view, QStringLiteral("document.querySelector('.entry').dataset.open === 'false'")).toBool());
        run(view, QStringLiteral("document.querySelector('.library-row').click()"));
        QTRY_COMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().toString(), b.id);
        PreferencesWindow settings;
        settings.setDockAtEdges(true);
        settings.setDataCounts(1, 1);
        settings.show();
        QSignalSpy changed(&settings, &PreferencesWindow::dockAtEdgesChanged);
        auto *prefs = settings.findChild<Platform::WebView *>();
        QVERIFY(prefs);
        QTRY_COMPARE(run(prefs, QStringLiteral("document.querySelectorAll('.settings-index button').length")).toInt(), 3);
        run(prefs, QStringLiteral("document.querySelector('.settings-index button').click()"));
        QTRY_VERIFY(run(prefs, QStringLiteral("!document.querySelector('.settings-detail').inert && document.querySelector('input')?.checked")).toBool());
        run(prefs, QStringLiteral("document.querySelector('input').click()"));
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first().toBool(), false);
        run(prefs, QStringLiteral("document.querySelector('.back').click()"));
        QTRY_VERIFY(run(prefs, QStringLiteral("!document.querySelector('.settings-index').inert")).toBool());
        run(prefs, QStringLiteral("document.querySelector('.settings-index button:last-child').click()"));
        QTRY_VERIFY(run(prefs, QStringLiteral("document.querySelector('section')?.textContent.includes('已入库')")).toBool());
        drag(prefs, QStringLiteral(".settings-detail"), 25);
        QVERIFY(run(prefs, QStringLiteral("document.querySelector('.settings-index').inert")).toBool());
        drag(prefs, QStringLiteral(".settings-detail"), 190);
        QTRY_VERIFY(run(prefs, QStringLiteral("!document.querySelector('.settings-index').inert")).toBool());
    }

    void copyTableAndCut()
    {
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<table><tr><td>甲</td><td>乙</td></tr>"
                                          "<tr><td>丙</td><td>丁</td></tr></table><p>尾</p>");
        NoteWindow window(note);
        window.setEditing(true);
        window.show();
        auto *view = window.findChild<Platform::WebView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
        run(view, QStringLiteral("document.querySelector('.tiptap').focus(); document.execCommand('selectAll')"));
        QTest::qWait(100);
        const auto text = run(view, QStringLiteral(R"JS(
            const transfer = new DataTransfer()
            document.querySelector('.tiptap').dispatchEvent(new ClipboardEvent('cut',
              {clipboardData:transfer, bubbles:true, cancelable:true}))
            transfer.getData('text/plain')
        )JS")).toString();
        QCOMPARE(text, QStringLiteral("甲\t乙\n丙\t丁\n尾"));
        QTRY_COMPARE(window.snapshot().contentHtml, QStringLiteral("<p></p>"));
        key(view, QStringLiteral("z"), true);
        QTRY_VERIFY(window.snapshot().contentHtml.contains(QStringLiteral("甲")));
    }

    void pasteMixedImageAndSave_data()
    {
        QTest::addColumn<QByteArray>("format");
        QTest::newRow("png") << QByteArray("png");
        QTest::newRow("webp") << QByteArray("webp");
    }

    void pasteMixedImageAndSave()
    {
        QFETCH(QByteArray, format);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        NoteWindow window(note);
        window.setAttachmentFileSaver([&](const QString &path) {
            return store.addAttachment(note.id, path);
        });
        window.setEditing(true);
        window.show();
        auto *view = window.findChild<Platform::WebView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 15000);
        QImage image(16, 8, QImage::Format_RGB32);
        image.fill(Qt::red);
        QBuffer encoded;
        QVERIFY(encoded.open(QIODevice::WriteOnly));
        QVERIFY2(image.save(&encoded, format.constData()), "Check the Qt Image Formats plugins");
        const QString data = QString::fromLatin1(encoded.data().toBase64());
        QSignalSpy saved(&window, &NoteWindow::saveRequested);
        run(view, QStringLiteral(R"JS(
            const body = document.querySelector('.tiptap')
            body.focus()
            const transfer = new DataTransfer()
            transfer.setData('text/html', '<p>图前</p><img src="data:image/%2;base64,%1"><p>图后</p>')
            body.dispatchEvent(new ClipboardEvent('paste', {clipboardData:transfer, bubbles:true, cancelable:true}))
        )JS").arg(data, QString::fromLatin1(format)));
        QTRY_COMPARE(window.snapshot().attachments.size(), 1);
        QTRY_VERIFY(window.snapshot().plainText.contains(QStringLiteral("图后")));
        const auto edited = window.snapshot();
        QVERIFY(edited.plainText.startsWith(QStringLiteral("图前")));
        QCOMPARE(NoteStore::referencedImages(edited.contentHtml), edited.attachments);
        QVERIFY(!edited.contentHtml.contains("base64"));
        QVERIFY(QFile::exists(edited.attachments.front()));
        saved.clear();
        key(view, QStringLiteral("s"), true);
        QTRY_VERIFY_WITH_TIMEOUT(!saved.isEmpty(), 350);
        QVERIFY(store.save(window.snapshot()));
        const auto notes = store.loadAll();
        QCOMPARE(notes.size(), 1);
        NoteWindow restored(notes.first());
        restored.show();
        auto *reloaded = restored.findChild<Platform::WebView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(reloaded), 15000);
        QTRY_COMPARE(run(reloaded, QStringLiteral("document.querySelector('.tiptap img')?.naturalWidth")).toInt(), 16);
    }

    void legacyTasksAndImage()
    {
        QTemporaryDir directory;
        NoteStore store(directory.path());
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QImage image(10, 10, QImage::Format_RGB32);
        image.fill(Qt::blue);
        const auto path = store.addImageAttachment(note.id, image);
        QVERIFY(!path.isEmpty());
        note.attachments.append(path);
        note.contentHtml = QStringLiteral("<p>☑ 购物</p><p style='margin-left:42px'>☐ 书</p>"
                                          "<p><img src='%1'></p>").arg(QUrl::fromLocalFile(path).toString());
        NoteWindow window(note);
        window.setEditing(true);
        window.show();
        auto *view = window.findChild<Platform::WebView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(view), 10000);
        QCOMPARE(run(view, QStringLiteral("document.querySelectorAll('li li input').length")).toInt(), 1);
        QTRY_COMPARE(run(view, QStringLiteral("document.querySelector('.tiptap img')?.naturalWidth")).toInt(), 10);
        run(view, QStringLiteral("document.querySelector('li li input').click()"));
        QTRY_VERIFY(window.snapshot().contentHtml.contains("data-checked"));
        QCOMPARE(NoteStore::referencedImages(window.snapshot().contentHtml), note.attachments);
        NoteEditor legacy;
        legacy.loadHtml(window.snapshot().contentHtml);
        QVERIFY2(legacy.noteMarkdown().contains(QStringLiteral("- [x] 购物")), qPrintable(legacy.noteMarkdown()));
        QVERIFY(!window.snapshot().contentHtml.contains("blob:"));
        QVERIFY(!window.snapshot().contentHtml.contains("base64"));
    }
};

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    const int count = qEnvironmentVariableIntValue("DNOTE_BENCH_WINDOWS");
    if (count > 0 && count <= 20) {
        QElapsedTimer clock;
        clock.start();
        std::vector<std::unique_ptr<NoteWindow>> windows;
        for (int i = 0; i < count; ++i) {
            Note note;
            note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            note.pinned = false;
            note.title = QStringLiteral("工作计划");
            note.contentHtml = QStringLiteral(
                "<h2>本周安排</h2><p>周二 10:30 在会议室讨论 <strong>春季展览</strong> 的布置。</p>"
                "<p>☑ 确认场地和灯光</p><p>☐ 整理参展作品</p>"
                "<p style='margin-left:42px'>☐ 打印作品说明卡</p><p>☐ 邀请志愿者</p>"
                "<blockquote><p>周五下午三点前提交清单。</p></blockquote>");
            auto window = std::make_unique<NoteWindow>(note);
            QObject::connect(window.get(), &NoteWindow::saveRequested, window.get(), [w = window.get()] {
                w->setSaveState(QStringLiteral("已保存"));
            });
            window->setEditing(true);
            window->show();
            windows.push_back(std::move(window));
        }
        for (auto &window : windows) {
            auto *view = window->findChild<Platform::WebView *>();
            while (!ready(view)) {
                if (clock.elapsed() > 60000)
                    return 1;
                QTest::qWait(15);
            }
        }
        QFile report(QStringLiteral("startup-%1.txt").arg(count));
        if (!report.open(QIODevice::WriteOnly))
            return 1;
        report.write(QByteArray::number(clock.elapsed()));
        report.close();
        QTest::qWait(500);
        if (count == 1) {
            preview(windows.front().get()).save(QStringLiteral("note-preview.png"));
            if (qEnvironmentVariableIsSet("DNOTE_PREVIEW")) {
                windows.front()->findChild<QToolButton *>(QStringLiteral("noteActions"))->click();
                QTest::qWait(400);
                preview(windows.front().get()).save(QStringLiteral("actions-preview.png"));
                LibraryWindow library;
                QList<Note> rows;
                const QStringList titles = {QStringLiteral("工作计划"), QStringLiteral("春季展览 · 策划会"),
                    QStringLiteral("周末采购清单"), QStringLiteral("下个月想读的书"), QStringLiteral("差旅报销")};
                const QStringList folders = {QStringLiteral("工作"), QStringLiteral("工作/展览"),
                    QStringLiteral("生活"), QStringLiteral("阅读"), QString()};
                const QStringList body = {QStringLiteral("周二上午和大家确认本周安排，周五提交项目提案。"),
                    QStringLiteral("记录展厅动线与作品布置，整理设计师的反馈。"),
                    QStringLiteral("咖啡豆、面包、柠檬，还有一束洋桔梗。"),
                    QStringLiteral("《设计中的设计》《艺术的故事》"), QStringLiteral("补充行程单和酒店发票。")};
                for (int i = 0; i < titles.size(); ++i) {
                    Note item;
                    item.id = QString::number(i);
                    item.title = titles[i];
                    item.location = folders[i];
                    item.plainText = body[i];
                    item.color = static_cast<NoteColor>(i % 4);
                    item.inLibrary = i == 1 || i == 4;
                    item.updatedAt = QDateTime::currentDateTime().addDays(-i);
                    rows.append(item);
                }
                library.setNotes(rows);
                library.show();
                auto waitForPanel = [](QWidget &panel) {
                    auto *surface = panel.findChild<Platform::WebView *>();
                    QElapsedTimer timer;
                    timer.start();
                    while (!surface->isPageReady() && timer.elapsed() < 15000)
                        QTest::qWait(30);
                    QTest::qWait(400);
                };
                waitForPanel(library);
                preview(&library).save(QStringLiteral("library-preview.png"));
                PreferencesWindow settings;
                settings.setDockAtEdges(true);
                settings.setDataCounts(3, 2);
                settings.show();
                waitForPanel(settings);
                preview(&settings).save(QStringLiteral("settings-preview.png"));
                auto *prefs = settings.findChild<Platform::WebView *>();
                run(prefs, QStringLiteral("document.querySelector('.settings-index button')?.click()"));
                QTest::qWait(500);
                preview(&settings).save(QStringLiteral("general-preview.png"));
            }
        }
        QTest::qWait(1800);
        return 0;
    }
    TestWebUi tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "tst_webui.moc"
