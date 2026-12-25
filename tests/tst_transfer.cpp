#include <QtTest>

#include "ExportSelectionDialog.h"
#include "NoteEditor.h"
#include "NoteStore.h"
#include "Theme.h"
#include "TransferProgressDialog.h"
#include "controller/MarkdownTransfer.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPushButton>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>

namespace {

QString writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QString();
    file.write(data);
    file.close();
    return path;
}

Note makeNote(const QString &title, const QString &html, const QString &plain,
              NoteColor color = NoteColor::Yellow, bool inLibrary = false)
{
    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.color = color;
    note.inLibrary = inLibrary;
    note.createdAt = QDateTime::currentDateTime();
    note.updatedAt = note.createdAt;
    note.contentHtml = html;
    note.plainText = plain;
    return note;
}

} // namespace

class TestTransfer : public QObject
{
    Q_OBJECT
private slots:
    void exportsMarkdownAndCopiesImages()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString imagePath = directory.path() + QStringLiteral("/photo.png");
        QImage image(24, 16, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(imagePath));

        NoteEditor editor;
        editor.resize(500, 400);
        editor.loadMarkdown(QStringLiteral("# 标题\n\n**粗体** 与 [链接](https://example.com)\n\n- 甲\n- 乙"));
        QVERIFY2(editor.noteMarkdown().contains(QStringLiteral("- 甲")),
                 qPrintable(editor.noteMarkdown()));
        editor.insertImagePath(imagePath);
        const QString html = editor.noteHtml();
        const QString plain = editor.toPlainText();
        QVERIFY(html.contains(QStringLiteral("<img")));

        Note note = makeNote(QStringLiteral("标题"), html, plain);
        note.attachments = {imagePath};
        const QString target = directory.path() + QStringLiteral("/out/标题.md");
        QString error;
        QVERIFY2(MarkdownTransfer::exportNote(note, target, &error), qPrintable(error));

        QFile file(target);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString markdown = QString::fromUtf8(file.readAll());
        QVERIFY(markdown.contains(QStringLiteral("# 标题")));
        QVERIFY(markdown.contains(QStringLiteral("**粗体**")));
        QVERIFY(markdown.contains(QStringLiteral("[链接](https://example.com)")));
        QVERIFY2(markdown.contains(QStringLiteral("- 甲")), qPrintable(markdown));
        QVERIFY(markdown.contains(QStringLiteral("![](")));
        QVERIFY(markdown.contains(QStringLiteral("assets/") + note.id));
        QVERIFY(!markdown.contains(imagePath));
        const QString assetPath = directory.path() + QStringLiteral("/out/assets/")
            + note.id + QStringLiteral("/photo.png");
        QVERIFY(QFileInfo::exists(assetPath));
    }

    void exportsDnoteMediaImages()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString sourceDir = directory.path() + QStringLiteral("/media");
        QVERIFY(QDir().mkpath(sourceDir));
        const QString imagePath = sourceDir + QStringLiteral("/photo.png");
        QImage image(16, 12, QImage::Format_ARGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(imagePath));
        QFile sourceFile(imagePath);
        QVERIFY(sourceFile.open(QIODevice::ReadOnly));
        const QByteArray sourceBytes = sourceFile.readAll();
        sourceFile.close();

        Note note = makeNote(
            QStringLiteral("媒体图片"),
            QStringLiteral("<p>媒体图片</p><img src=\"dnote://media/%1/photo.png\">")
                .arg(noteId),
            QStringLiteral("媒体图片"));
        note.id = noteId;
        note.attachments = {imagePath};
        note.contentJson = QStringLiteral(
            "{\"type\":\"doc\",\"content\":[{\"type\":\"image\",\"attrs\":"
            "{\"src\":\"dnote://media/%1/photo.png\"}}]}").arg(noteId);

        const QString target = directory.path() + QStringLiteral("/out/媒体图片.md");
        QString error;
        QVERIFY2(MarkdownTransfer::exportNote(note, target, &error), qPrintable(error));
        QFile exported(target);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const QString markdown = QString::fromUtf8(exported.readAll());
        exported.close();
        const QString relativeAsset = QStringLiteral("assets/") + noteId
            + QStringLiteral("/photo.png");
        QVERIFY2(markdown.contains(QStringLiteral("![](%1)").arg(relativeAsset)),
                 qPrintable(markdown));
        QVERIFY(!markdown.contains(QStringLiteral("dnote://media")));
        const QString assetPath = directory.path() + QStringLiteral("/out/") + relativeAsset;
        QFile copied(assetPath);
        QVERIFY(copied.open(QIODevice::ReadOnly));
        QCOMPARE(copied.readAll(), sourceBytes);
        copied.close();

        Note missing = note;
        missing.attachments.clear();
        const QString missingTarget = directory.path() + QStringLiteral("/missing/媒体图片.md");
        error.clear();
        QVERIFY(!MarkdownTransfer::exportNote(missing, missingTarget, &error));
        QVERIFY(error.contains(QStringLiteral("图片")));
        QVERIFY(!QFileInfo::exists(missingTarget));
        QVERIFY(!QDir(directory.path() + QStringLiteral("/missing/assets")).exists());
    }

    void exportFileNamesSanitizeAndAvoidOverwrite()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const Note first = makeNote(QStringLiteral("ignored"), QStringLiteral("<p>x</p>"),
                                    QStringLiteral("a/b:c?d"));
        const Note second = makeNote(QStringLiteral("ignored"), QStringLiteral("<p>x</p>"),
                                     QStringLiteral("a/b:c?d"));
        QCOMPARE(MarkdownTransfer::sanitizeFileBaseName(QStringLiteral("a/b:c?d")),
                 QStringLiteral("a_b_c_d"));
        QCOMPARE(MarkdownTransfer::sanitizeFileBaseName(QStringLiteral(" ... ")),
                 QStringLiteral("未命名便签"));

        QSet<QString> used;
        const QString planned = MarkdownTransfer::exportTargetPath(first, directory.path(), &used);
        QCOMPARE(QFileInfo(planned).fileName(), QStringLiteral("a_b_c_d.md"));
        const QString duplicate =
            MarkdownTransfer::exportTargetPath(second, directory.path(), &used);
        QCOMPARE(QFileInfo(duplicate).fileName(), QStringLiteral("a_b_c_d-2.md"));

        QVERIFY(writeFile(planned, "existing").size() > 0);
        QSet<QString> fresh;
        const QString existingConflict =
            MarkdownTransfer::exportTargetPath(first, directory.path(), &fresh);
        QCOMPARE(QFileInfo(existingConflict).fileName(), QStringLiteral("a_b_c_d-2.md"));
    }

    void exportFailureReturnsError()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const Note note = makeNote(QStringLiteral("x"), QStringLiteral("<p>body</p>"),
                                   QStringLiteral("标题"));
        const QString target = directory.path() + QStringLiteral("/blocked.md");
        QVERIFY(QDir().mkpath(target));
        QString error;
        QVERIFY(!MarkdownTransfer::exportNote(note, target, &error));
        QVERIFY(!error.isEmpty());
    }

    void importsMarkdownAndCopiesImages()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString imagePath = directory.path() + QStringLiteral("/pic.png");
        QImage image(24, 16, QImage::Format_ARGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(imagePath));
        const QString markdownPath = writeFile(
            directory.path() + QStringLiteral("/note.md"),
            QStringLiteral("# 导入标题\n\n- 项目一\n- 项目二\n\n![示意图](pic.png)\n\n**加粗**\n").toUtf8());
        QVERIFY(!markdownPath.isEmpty());

        NoteStore store(directory.path() + QStringLiteral("/store"));
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        Note note;
        QString error;
        QVERIFY2(MarkdownTransfer::importFile(markdownPath, noteId, &store, &note, &error),
                 qPrintable(error));
        QCOMPARE(note.id, noteId);
        QVERIFY(note.contentHtml.contains(QStringLiteral("导入标题")));
        QVERIFY(note.contentHtml.contains(QStringLiteral("项目一")));
        QVERIFY(note.contentHtml.contains(QStringLiteral("加粗")));
        QVERIFY(note.contentHtml.contains(QStringLiteral("<img")));
        QVERIFY(note.plainText.contains(QStringLiteral("导入标题")));
        QVERIFY(note.plainText.contains(QStringLiteral("项目一")));
        QCOMPARE(note.attachments.size(), 1);
        QVERIFY(QFileInfo::exists(note.attachments.first()));
        QVERIFY(note.attachments.first().startsWith(store.attachmentDir(noteId)));
    }

    void importFailureReportedForMissingFileAndImage()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/store"));
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        Note note;
        QString error;
        QVERIFY(!MarkdownTransfer::importFile(directory.path() + QStringLiteral("/missing.md"),
                                              noteId, &store, &note, &error));
        QVERIFY(!error.isEmpty());

        const QString brokenImage = writeFile(directory.path() + QStringLiteral("/broken.md"),
                                              "![x](missing-image.png)\n");
        QVERIFY(!brokenImage.isEmpty());
        error.clear();
        QVERIFY(!MarkdownTransfer::importFile(brokenImage, noteId, &store, &note, &error));
        QVERIFY(error.contains(QStringLiteral("图片")));
        QVERIFY(!QDir(store.attachmentDir(noteId)).exists());

        const QString validImage = directory.path() + QStringLiteral("/valid.png");
        QImage validPixels(8, 8, QImage::Format_ARGB32);
        validPixels.fill(Qt::cyan);
        QVERIFY(validPixels.save(validImage));
        const QString secondBroken = writeFile(
            directory.path() + QStringLiteral("/second-broken.md"),
            QStringLiteral("![a](valid.png)\n\n![b](missing-image.png)\n").toUtf8());
        error.clear();
        QVERIFY(!MarkdownTransfer::importFile(secondBroken, noteId, &store, &note, &error));
        QVERIFY(error.contains(QStringLiteral("图片")));
        QVERIFY(!QDir(store.attachmentDir(noteId)).exists());

        const QString invalidUtf8 = writeFile(directory.path() + QStringLiteral("/bad.md"),
                                              QByteArray("\xFF\xFE\x00", 3));
        QVERIFY(!invalidUtf8.isEmpty());
        error.clear();
        QVERIFY(!MarkdownTransfer::importFile(invalidUtf8, noteId, &store, &note, &error));
        QVERIFY(!error.isEmpty());
    }

    void importHandlesRemoteAndCodeImages()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/store"));
        const QString remoteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString remotePath = writeFile(
            directory.path() + QStringLiteral("/remote.md"),
            QStringLiteral("![](https://example.com/a.png)\n\n正文\n").toUtf8());
        Note remoteNote;
        QString error;
        QVERIFY2(MarkdownTransfer::importFile(remotePath, remoteId, &store, &remoteNote, &error),
                 qPrintable(error));
        QVERIFY(remoteNote.contentHtml.contains(QStringLiteral("https://example.com/a.png")));
        QVERIFY(remoteNote.attachments.isEmpty());

        const QString remoteTarget = directory.path() + QStringLiteral("/out/remote.md");
        QVERIFY2(MarkdownTransfer::exportNote(remoteNote, remoteTarget, &error),
                 qPrintable(error));
        QFile out(remoteTarget);
        QVERIFY(out.open(QIODevice::ReadOnly));
        const QString exported = QString::fromUtf8(out.readAll());
        QVERIFY2(exported.contains(QStringLiteral("![](https://example.com/a.png)")),
                 qPrintable(exported));

        const QString codeId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString codePath = writeFile(
            directory.path() + QStringLiteral("/code.md"),
            QStringLiteral("示例 `![x](missing.png)` 保留\n\n~~~\n![x](also-missing.png)\n~~~\n").toUtf8());
        Note codeNote;
        error.clear();
        QVERIFY2(MarkdownTransfer::importFile(codePath, codeId, &store, &codeNote, &error),
                 qPrintable(error));
        QVERIFY(codeNote.plainText.contains(QStringLiteral("![x](missing.png)")));
        QVERIFY(codeNote.plainText.contains(QStringLiteral("![x](also-missing.png)")));

        const QString encodedId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString encodedPath = writeFile(
            directory.path() + QStringLiteral("/encoded.md"),
            QStringLiteral("![](https://example.com/a%20b.png?sig=a%26b)\n\n"
                           "![alt](data:image/svg+xml,%3Csvg%3E)\n").toUtf8());
        Note encodedNote;
        error.clear();
        QVERIFY2(MarkdownTransfer::importFile(encodedPath, encodedId, &store, &encodedNote, &error),
                 qPrintable(error));
        const QString encodedTarget = directory.path() + QStringLiteral("/out/encoded.md");
        QVERIFY2(MarkdownTransfer::exportNote(encodedNote, encodedTarget, &error),
                 qPrintable(error));
        QFile encodedOut(encodedTarget);
        QVERIFY(encodedOut.open(QIODevice::ReadOnly));
        const QString encodedMarkdown = QString::fromUtf8(encodedOut.readAll());
        QVERIFY2(encodedMarkdown.contains(
                     QStringLiteral("![](https://example.com/a%20b.png?sig=a%26b)")),
                 qPrintable(encodedMarkdown));
        QVERIFY2(encodedMarkdown.contains(QStringLiteral("![](data:image/svg+xml,%3Csvg%3E)")),
                 qPrintable(encodedMarkdown));

        const QString hashImage = directory.path() + QStringLiteral("/a#b.png");
        QImage hashPixels(8, 8, QImage::Format_ARGB32);
        hashPixels.fill(Qt::darkRed);
        QVERIFY(hashPixels.save(hashImage));
        const QUrl hashUrl = QUrl::fromLocalFile(hashImage);
        QVERIFY(hashUrl.toString().contains(QStringLiteral("%23")));
        const QString fileUrlPath = writeFile(
            directory.path() + QStringLiteral("/file-url.md"),
            QStringLiteral("![x](%1)\n").arg(hashUrl.toString()).toUtf8());
        const QString fileUrlId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        Note fileUrlNote;
        error.clear();
        bool fileUrlImported = MarkdownTransfer::importFile(fileUrlPath, fileUrlId, &store,
                                                            &fileUrlNote, &error);
        QVERIFY2(fileUrlImported, qPrintable(error));
        QCOMPARE(fileUrlNote.attachments.size(), 1);
        QVERIFY(QFileInfo::exists(fileUrlNote.attachments.first()));

        const QString titledImage = directory.path() + QStringLiteral("/pic(1).png");
        QImage image(10, 8, QImage::Format_ARGB32);
        image.fill(Qt::green);
        QVERIFY(image.save(titledImage));
        const QString titledId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString titledPath = writeFile(
            directory.path() + QStringLiteral("/titled.md"),
            QStringLiteral("![x](pic(1).png \"图片标题\")\n").toUtf8());
        Note titledNote;
        error.clear();
        bool imported = MarkdownTransfer::importFile(titledPath, titledId, &store,
                                                     &titledNote, &error);
        QVERIFY2(imported, qPrintable(error));
        QCOMPARE(titledNote.attachments.size(), 1);
    }

    void exportFailureCleansUpCopiedAssets()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString imagePath = directory.path() + QStringLiteral("/good.png");
        QImage image(10, 10, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(imagePath));
        const Note note = makeNote(
            QStringLiteral("x"),
            QStringLiteral("<p><img src=\"%1\"></p><p><img src=\"file:///missing-dnote.png\"></p>")
                .arg(QUrl::fromLocalFile(imagePath).toString()),
            QStringLiteral("标题"));
        const QString target = directory.path() + QStringLiteral("/out/标题.md");
        QString error;
        QVERIFY(!MarkdownTransfer::exportNote(note, target, &error));
        QVERIFY(error.contains(QStringLiteral("图片")));
        QVERIFY(!QFileInfo::exists(target));
        QVERIFY(!QDir(directory.path() + QStringLiteral("/out/assets")).exists());
    }

    void progressDialogShowsProgressCompletionAndFailure()
    {
        TransferProgressDialog dialog(TransferProgressDialog::Kind::Import,
                                      {QStringLiteral("README.md")});
        dialog.show();
        QApplication::processEvents();
        QCOMPARE(dialog.titleText(), QStringLiteral("导入中"));
        QCOMPARE(dialog.count(), 1);
        QCOMPARE(dialog.statusAt(0), TransferProgressDialog::Status::Pending);
        QCOMPARE(dialog.statusTextAt(0), QStringLiteral("等待中"));
        QCOMPARE(dialog.footerText(), QStringLiteral("文件导入中 (0/1)"));
        QVERIFY(!dialog.isViewButtonVisible());

        dialog.setStatus(0, TransferProgressDialog::Status::Processing);
        QCOMPARE(dialog.statusTextAt(0), QStringLiteral("处理中"));
        QCOMPARE(dialog.footerText(), QStringLiteral("文件导入中 (0/1)"));

        QSignalSpy viewSpy(&dialog, &TransferProgressDialog::viewRequested);
        dialog.setStatus(0, TransferProgressDialog::Status::Success);
        QCOMPARE(dialog.footerText(), QStringLiteral("文件导入中 (1/1)"));
        QVERIFY(!dialog.isViewButtonVisible());
        dialog.finish();
        QVERIFY(dialog.isFinished());
        QCOMPARE(dialog.footerText(), QStringLiteral("导入完成"));
        QVERIFY(dialog.isViewButtonVisible());
        QCOMPARE(dialog.successCount(), 1);
        QCOMPARE(dialog.failureCount(), 0);
        auto *viewButton =
            dialog.findChild<QPushButton *>(QStringLiteral("transferViewButton"));
        QVERIFY(viewButton);
        viewButton->click();
        QCOMPARE(viewSpy.count(), 1);

        TransferProgressDialog mixed(TransferProgressDialog::Kind::Import,
                                     {QStringLiteral("bad.md"), QStringLiteral("ok.md")});
        mixed.setStatus(0, TransferProgressDialog::Status::Failed,
                        QStringLiteral("无法读取文件"));
        mixed.setStatus(1, TransferProgressDialog::Status::Success);
        mixed.finish();
        QCOMPARE(mixed.statusTextAt(0), QStringLiteral("导入失败"));
        QCOMPARE(mixed.detailAt(0), QStringLiteral("无法读取文件"));
        QCOMPARE(mixed.footerText(), QStringLiteral("导入完成（成功 1，失败 1）"));
        QCOMPARE(mixed.successCount(), 1);
        QCOMPARE(mixed.failureCount(), 1);

        TransferProgressDialog allFailed(TransferProgressDialog::Kind::Export,
                                         {QStringLiteral("a.md")});
        allFailed.setStatus(0, TransferProgressDialog::Status::Failed, QStringLiteral("写入失败"));
        allFailed.finish();
        QCOMPARE(allFailed.titleText(), QStringLiteral("导出中"));
        QCOMPARE(allFailed.statusTextAt(0), QStringLiteral("导出失败"));
        QCOMPARE(allFailed.footerText(), QStringLiteral("导出失败"));
        QVERIFY(!allFailed.isViewButtonVisible());
    }

    void importSkipsBrokenImagesWhenRequested()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/store"));
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QImage goodPixels(8, 8, QImage::Format_ARGB32);
        goodPixels.fill(Qt::green);
        QVERIFY(goodPixels.save(directory.path() + QStringLiteral("/good.png")));
        QVERIFY(!writeFile(directory.path() + QStringLiteral("/bad.png"), "not an image").isEmpty());
        QVERIFY(!writeFile(directory.path() + QStringLiteral("/slides.pptx"), "slides").isEmpty());
        const QString markdownPath = writeFile(
            directory.path() + QStringLiteral("/note.md"),
            QStringLiteral("# 标题\n\n保留正文\n\n![ok](good.png) ![missing](missing.png) "
                           "![bad](bad.png)\n\n[附件](slides.pptx)\n").toUtf8());
        QVERIFY(!markdownPath.isEmpty());

        Note note;
        QString error;
        QVERIFY2(MarkdownTransfer::importFile(markdownPath, noteId, &store, &note, &error, true),
                 qPrintable(error));
        QVERIFY(note.contentHtml.contains(QStringLiteral("标题")));
        QVERIFY(note.contentHtml.contains(QStringLiteral("保留正文")));
        QVERIFY(note.contentHtml.contains(QStringLiteral("<img")));
        QVERIFY(!note.plainText.contains(QStringLiteral("missing")));
        QVERIFY(!note.plainText.contains(QStringLiteral("bad.png")));
        QCOMPARE(note.attachments.size(), 1);
        QVERIFY(QFileInfo::exists(note.attachments.first()));
        const QDir attachmentDir(store.attachmentDir(noteId));
        const QStringList files = attachmentDir.entryList(QDir::Files);
        QCOMPARE(files.size(), 1);
        QVERIFY(!files.first().endsWith(QStringLiteral(".pptx")));
    }

    void importCopiesImagesOnIndentedListLines()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/store"));
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QImage pixels(8, 8, QImage::Format_ARGB32);
        pixels.fill(Qt::yellow);
        QVERIFY(pixels.save(directory.path() + QStringLiteral("/pic.png")));
        const QString markdownPath = writeFile(
            directory.path() + QStringLiteral("/indented.md"),
            QStringLiteral("\t![tab](pic.png)\n\n    - [ ] 结业 ![](pic.png)\n\n"
                           "    2. ![](pic.png)悬浮控件\n").toUtf8());
        QVERIFY(!markdownPath.isEmpty());
        Note note;
        QString error;
        QVERIFY2(MarkdownTransfer::importFile(markdownPath, noteId, &store, &note, &error),
                 qPrintable(error));
        QCOMPARE(note.attachments.size(), 3);
        QCOMPARE(note.contentHtml.count(QStringLiteral("<img")), 3);
        QVERIFY(!note.plainText.contains(QStringLiteral("![](")));
    }

    void exportSelectionRequiresSelection()
    {
        const QList<Note> notes{
            makeNote(QStringLiteral("a"), QStringLiteral("<p>a</p>"), QStringLiteral("第一张"),
                     NoteColor::Yellow),
            makeNote(QStringLiteral("b"), QStringLiteral("<p>b</p>"), QStringLiteral("第二张"),
                     NoteColor::Blue, true),
        };
        ExportSelectionDialog dialog(notes);
        auto *exportButton =
            dialog.findChild<QPushButton *>(QStringLiteral("exportConfirmButton"));
        QVERIFY(exportButton);
        QCOMPARE(dialog.selectedCount(), 0);
        QVERIFY(!exportButton->isEnabled());
        QVERIFY(dialog.selectedNoteIds().isEmpty());

        dialog.setNoteSelected(1, true);
        QCOMPARE(dialog.selectedCount(), 1);
        QCOMPARE(dialog.selectedNoteIds(), QStringList{notes.at(1).id});
        QVERIFY(exportButton->isEnabled());
        QCOMPARE(exportButton->text(), QStringLiteral("导出 (1)"));

        QSignalSpy exportSpy(&dialog, &ExportSelectionDialog::exportRequested);
        exportButton->click();
        QCOMPARE(exportSpy.count(), 1);
        QCOMPARE(exportSpy.takeFirst().at(0).toStringList(), QStringList{notes.at(1).id});
        QCOMPARE(dialog.result(), int(QDialog::Accepted));

        dialog.selectAllNotes(true);
        QCOMPARE(dialog.selectedCount(), 2);
        dialog.selectAllNotes(false);
        QCOMPARE(dialog.selectedCount(), 0);
    }
};

QTEST_MAIN(TestTransfer)
#include "tst_transfer.moc"
