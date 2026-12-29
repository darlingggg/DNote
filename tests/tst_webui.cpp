#include "NoteWindow.h"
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
#include <QClipboard>
#include <QBuffer>
#include <QLineEdit>
#include <QWebEngineView>
#include <QtTest>

namespace {
QVariant run(QWebEngineView *view, const QString &source)
{
    QEventLoop wait;
    QVariant value;
    view->page()->runJavaScript(source, [&](const QVariant &result) {
        value = result;
        wait.quit();
    });
    wait.exec();
    return value;
}

void drag(QWebEngineView *view, const QString &selector, int dx, int dy = 0)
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

bool ready(QWebEngineView *view)
{
    return run(view, QStringLiteral("!!document.querySelector('.tiptap')")).toBool();
}
}

class TestWebUi : public QObject
{
    Q_OBJECT
private slots:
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
        auto *view = window.findChild<QWebEngineView *>();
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
        if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
            view->page()->triggerAction(QWebEnginePage::Copy);
            QTRY_COMPARE(QApplication::clipboard()->text(), copied.first().toString());
            QVERIFY(QApplication::clipboard()->mimeData()->hasHtml());
        }
        QSignalSpy saved(&window, &NoteWindow::saveRequested);
        run(view, QStringLiteral("document.execCommand('insertText', false, '中文输入')"));
        QTRY_COMPARE(window.snapshot().plainText, QStringLiteral("开头中文输入结尾"));
        QTRY_VERIFY_WITH_TIMEOUT(!saved.isEmpty(), 2000);
        QVERIFY(store.save(window.snapshot()));
        const auto restored = store.loadAll();
        QCOMPARE(restored.size(), 1);
        NoteWindow second(restored.first());
        second.show();
        auto *reloaded = second.findChild<QWebEngineView *>();
        QTRY_VERIFY_WITH_TIMEOUT(ready(reloaded), 10000);
        QCOMPARE(run(reloaded, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(),
                 QStringLiteral("开头中文输入结尾"));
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
        auto *view = window->findChild<QWebEngineView *>();
        QVERIFY(view);
        QTRY_VERIFY(ready(view));
        view->setFocus();
        QTest::keyClick(view->focusProxy(), Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(run(view, QStringLiteral("!!document.querySelector('.find input')")).toBool());
        QTest::keyClick(view->focusProxy(), Qt::Key_Escape);
        QTRY_VERIFY(run(view, QStringLiteral("!document.querySelector('.find input')")).toBool());
        QCOMPARE(visibleNote(), window);
        run(view, QStringLiteral(R"JS(
            document.querySelector('.tiptap').focus()
            document.execCommand('selectAll')
            document.execCommand('insertText', false, '收纳前的修改')
        )JS"));
        const auto pending = QStringLiteral("收纳前的修改");
        QTRY_COMPARE(window->snapshot().plainText, pending);
        QTest::keyClick(view->focusProxy(), Qt::Key_Escape);
        QTRY_VERIFY(!visibleNote());
        QCOMPARE(manager->notes().first().plainText, pending);
        QVERIFY(manager->notes().first().dockEdge != DockEdge::None);
        QTest::qWait(600);
        QCOMPARE(store.loadAll().first().plainText, note.plainText);
        manager->expandDockedNote(note.id);
        window = visibleNote();
        QVERIFY(window);
        view = window->findChild<QWebEngineView *>();
        QTRY_VERIFY(ready(view));
        QCOMPARE(run(view, QStringLiteral("document.querySelector('.tiptap').textContent")).toString(), pending);
        window->flushSave();
        QCOMPARE(store.loadAll().first().plainText, pending);
        QPointer<QWebEngineView> pageOwner(view);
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
        auto *view = window.findChild<QWebEngineView *>();
        auto *more = window.findChild<QToolButton *>(QStringLiteral("noteActions"));
        QVERIFY(more);
        QTRY_VERIFY(ready(view));
        more->click();
        QTRY_VERIFY(run(view, QStringLiteral("!!document.querySelector('.note-sheet')")).toBool());
        run(view, QStringLiteral("document.querySelectorAll('.paper-dot')[1].click()"));
        QTRY_COMPARE(window.snapshot().color, NoteColor::Mint);
        run(view, QStringLiteral("document.querySelector('.stepper button:last-child').click()"));
        QTRY_COMPARE(window.snapshot().fontPointSize, note.fontPointSize + 1);
        QTRY_VERIFY(run(view, QStringLiteral(
            "document.querySelector('.note-sheet').scrollHeight <= document.querySelector('.note-sheet').clientHeight")).toBool());
        QSignalSpy collapse(&window, &NoteWindow::collapseRequested);
        QTest::keyClick(view->focusProxy(), Qt::Key_Escape);
        QTRY_VERIFY(run(view, QStringLiteral("!document.querySelector('.note-sheet')")).toBool());
        QCOMPARE(collapse.size(), 0);
        more->click();
        QTRY_VERIFY(run(view, QStringLiteral("!!document.querySelector('.sheet-quick')")).toBool());
        run(view, QStringLiteral("document.querySelectorAll('.sheet-quick button')[1].click()"));
        QTRY_COMPARE(collapse.size(), 1);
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
        auto *view = library.findChild<QWebEngineView *>();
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
        auto *prefs = settings.findChild<QWebEngineView *>();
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
        auto *view = window.findChild<QWebEngineView *>();
        QTRY_VERIFY(ready(view));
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
        QTest::keyClick(view->focusProxy(), Qt::Key_Z, Qt::ControlModifier);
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
        auto *view = window.findChild<QWebEngineView *>();
        QTRY_VERIFY(ready(view));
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
        QTest::keyClick(view->focusProxy(), Qt::Key_S, Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(!saved.isEmpty(), 350);
        QVERIFY(store.save(window.snapshot()));
        const auto notes = store.loadAll();
        QCOMPARE(notes.size(), 1);
        NoteWindow restored(notes.first());
        restored.show();
        auto *reloaded = restored.findChild<QWebEngineView *>();
        QTRY_VERIFY(ready(reloaded));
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
        auto *view = window.findChild<QWebEngineView *>();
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
    WebSurface::configure();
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
            auto *view = window->findChild<QWebEngineView *>();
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
            windows.front()->grab().save(QStringLiteral("note-preview.png"));
            if (qEnvironmentVariableIsSet("DNOTE_PREVIEW")) {
                windows.front()->findChild<QToolButton *>(QStringLiteral("noteActions"))->click();
                QTest::qWait(400);
                windows.front()->grab().save(QStringLiteral("actions-preview.png"));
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
                QTest::qWait(800);
                library.grab().save(QStringLiteral("library-preview.png"));
                PreferencesWindow settings;
                settings.setDockAtEdges(true);
                settings.setDataCounts(3, 2);
                settings.show();
                QTest::qWait(800);
                settings.grab().save(QStringLiteral("settings-preview.png"));
                auto *prefs = settings.findChild<QWebEngineView *>();
                run(prefs, QStringLiteral("document.querySelector('.settings-index button')?.click()"));
                QTest::qWait(500);
                settings.grab().save(QStringLiteral("general-preview.png"));
            }
        }
        QTest::qWait(1800);
        return 0;
    }
    TestWebUi tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "tst_webui.moc"
