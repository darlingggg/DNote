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

};

int main(int argc, char **argv)
{
    WebSurface::configure();
    QApplication app(argc, argv);
    TestWebUi tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "tst_webui.moc"
