#include "SmokeTest.h"
#ifdef DNOTE_WEB_UI
#include "NoteWindow.h"
#include <QEventLoop>
#include <QWebEngineView>
#ifdef Q_OS_WIN
#include <io.h>
#endif
#endif

#include "NoteEditor.h"
#include "NoteStore.h"
#include "model/Note.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QUuid>

#include <cstdio>

namespace {

bool check(bool condition, const char *message)
{
    if (!condition)
        std::fprintf(stderr, "SMOKE FAIL: %s\n", message);
    return condition;
}

} // namespace

namespace SmokeTest {

int run()
{
#if defined(DNOTE_WEB_UI) && defined(Q_OS_WIN)
    // Chromium reopens the Windows GUI process's stdout during initialization.
    const int output = _dup(_fileno(stdout));
#endif
    QTemporaryDir directory;
    if (!check(directory.isValid(), "temporary directory"))
        return 1;

    NoteStore store(directory.path());
    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.color = NoteColor::Blue;
    note.pinned = true;
    note.geometry = QRect(20, 30, 420, 520);
    note.createdAt = QDateTime::currentDateTime();
    note.updatedAt = note.createdAt;
    note.contentHtml = QStringLiteral("<p>你好 DNote</p>");
    note.plainText = QStringLiteral("你好 DNote");

    if (!check(store.save(note), "save note"))
        return 1;
    const QList<Note> loaded = store.loadAll();
    if (!check(loaded.size() == 1, "load note count"))
        return 1;
    if (!check(loaded.first().id == note.id, "load note id"))
        return 1;
    if (!check(loaded.first().contentHtml == note.contentHtml, "load note html"))
        return 1;
    if (!check(loaded.first().color == NoteColor::Blue, "load note color"))
        return 1;

    const QString attachmentSource = directory.path() + QStringLiteral("/attachment.txt");
    {
        QFile file(attachmentSource);
        if (!file.open(QIODevice::WriteOnly))
            return 1;
        file.write("attachment");
    }
    QString error;
    const QString attachment = store.addAttachment(note.id, attachmentSource, &error);
    if (!check(!attachment.isEmpty() && QFile::exists(attachment), "add attachment"))
        return 1;

    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(Qt::red);
    const QString imagePath = store.addImageAttachment(note.id, image, &error);
    if (!check(!imagePath.isEmpty() && QFile::exists(imagePath), "add image attachment"))
        return 1;

    NoteEditor editor;
    editor.loadHtml(note.contentHtml);
    if (!check(editor.toPlainText().contains(QStringLiteral("你好 DNote")), "editor html load"))
        return 1;
    editor.selectAll();
    editor.toggleBold();
    if (!check(editor.noteHtml().contains(QStringLiteral("font-weight:700")), "editor bold"))
        return 1;

#ifdef DNOTE_WEB_UI
    {
        QEventLoop loop;
        bool rendered = false;
        NoteWindow window(loaded.first());
        window.setEditing(true);
        window.show();
        auto *view = window.findChild<QWebEngineView *>();
        if (!check(view, "web editor"))
            return 1;
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            view->page()->runJavaScript(QStringLiteral(
                "document.querySelector('.tiptap[contenteditable=true]')?.textContent"),
                [&loop, &rendered](const QVariant &value) {
                    if (value.toString() == QStringLiteral("你好 DNote")) {
                        rendered = true;
                        loop.quit();
                    }
                });
        });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        poll.start(100);
        loop.exec();
        if (!check(rendered, "offline React editor"))
            return 1;
    }
#endif

    if (!check(store.remove(note, &error), "remove note"))
        return 1;
    if (!check(!QFile::exists(attachment), "attachment removed"))
        return 1;
    if (!check(store.loadAll().isEmpty(), "store empty after remove"))
        return 1;

#if defined(DNOTE_WEB_UI) && defined(Q_OS_WIN)
    if (output != -1) {
        _write(output, "SMOKE OK\n", 9);
        _close(output);
        return 0;
    }
#endif
    std::printf("SMOKE OK\n");
    std::fflush(stdout);
    return 0;
}

} // namespace SmokeTest
