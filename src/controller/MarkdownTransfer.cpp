#include "MarkdownTransfer.h"

#include "NoteStore.h"
#include "Theme.h"
#include "ui/NoteEditor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QUrl>
#include <QUuid>

#include <algorithm>

namespace {

constexpr qint64 MaxImportBytes = 20 * 1024 * 1024;

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

bool isValidNoteId(const QString &id)
{
    const QUuid uuid = QUuid::fromString(id);
    return !uuid.isNull()
        && uuid.toString(QUuid::WithoutBraces).compare(id, Qt::CaseInsensitive) == 0;
}

QString markdownDestination(const QString &target)
{
    if (target.isEmpty())
        return QStringLiteral("<>");
    const bool needsBrackets = std::any_of(target.cbegin(), target.cend(), [](QChar character) {
        return character.isSpace() || character == QLatin1Char('(')
            || character == QLatin1Char(')') || character == QLatin1Char('<')
            || character == QLatin1Char('>');
    });
    if (!needsBrackets)
        return target;
    QString escaped = target;
    escaped.replace(QLatin1Char('<'), QStringLiteral("\\<"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("\\>"));
    return QLatin1Char('<') + escaped + QLatin1Char('>');
}

QString imageSentinel(int index)
{
    return QString(QChar(0xE000)) + QStringLiteral("DNOTE_IMAGE_%1").arg(index)
        + QChar(0xE001);
}

QString unescapeImageTarget(const QString &raw)
{
    static const QString escapable =
        QStringLiteral("\\`*_{}[]()#+-.!|<>~");
    QString unescaped;
    unescaped.reserve(raw.size());
    for (int index = 0; index < raw.size(); ++index) {
        if (raw.at(index) == QLatin1Char('\\') && index + 1 < raw.size()
            && escapable.contains(raw.at(index + 1))) {
            unescaped.append(raw.at(index + 1));
            ++index;
        } else {
            unescaped.append(raw.at(index));
        }
    }
    return unescaped;
}

bool isRemoteDestination(const QString &destination)
{
    return destination.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
        || destination.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)
        || destination.startsWith(QStringLiteral("data:"), Qt::CaseInsensitive);
}

bool mediaReferenceFilename(const QString &source, QString *filename)
{
    const QUrl url(source);
    if (url.scheme() != QLatin1String("dnote") || url.host() != QLatin1String("media"))
        return false;
    const QString path = url.path();
    if (!path.startsWith(QLatin1Char('/'))
        || path.contains(QStringLiteral("..")) || path.contains(QLatin1Char('\\')))
        return false;
    const QStringList parts = path.mid(1).split(QLatin1Char('/'));
    if (parts.size() != 2 || parts.at(0).isEmpty() || parts.at(1).isEmpty()
        || parts.at(0) == QLatin1String(".") || parts.at(1) == QLatin1String("."))
        return false;
    if (filename)
        *filename = parts.at(1);
    return true;
}

struct ImportedImage
{
    QString sentinel;
    QString target;
    QSize size;
    bool attachment = false;
    bool remote = false;
};

struct ImageSpan
{
    int start = 0;
    int end = 0;
    QString destination;
};

// Scans one Markdown line for image syntax while skipping escapes and inline code.
QList<ImageSpan> findImageSpans(const QString &line)
{
    QList<ImageSpan> spans;
    const int length = line.size();
    int index = 0;
    while (index < length) {
        const QChar character = line.at(index);
        if (character == QLatin1Char('\\')) {
            index += index + 1 < length ? 2 : 1;
            continue;
        }
        if (character == QLatin1Char('`')) {
            int run = 0;
            while (index + run < length && line.at(index + run) == QLatin1Char('`'))
                ++run;
            int probe = index + run;
            bool closed = false;
            while (probe < length) {
                if (line.at(probe) == QLatin1Char('`')) {
                    int closingRun = 0;
                    while (probe + closingRun < length
                           && line.at(probe + closingRun) == QLatin1Char('`'))
                        ++closingRun;
                    if (closingRun == run) {
                        probe += closingRun;
                        closed = true;
                        break;
                    }
                    probe += closingRun;
                } else {
                    ++probe;
                }
            }
            index = closed ? probe : index + run;
            continue;
        }
        if (!(character == QLatin1Char('!') && index + 1 < length
              && line.at(index + 1) == QLatin1Char('['))) {
            ++index;
            continue;
        }

        int altEnd = index + 2;
        bool escaped = false;
        while (altEnd < length) {
            if (escaped) {
                escaped = false;
                ++altEnd;
                continue;
            }
            if (line.at(altEnd) == QLatin1Char('\\')) {
                escaped = true;
                ++altEnd;
                continue;
            }
            if (line.at(altEnd) == QLatin1Char(']'))
                break;
            ++altEnd;
        }
        if (altEnd + 1 >= length || line.at(altEnd) != QLatin1Char(']')
            || line.at(altEnd + 1) != QLatin1Char('(')) {
            ++index;
            continue;
        }

        int probe = altEnd + 2;
        while (probe < length && line.at(probe).isSpace())
            ++probe;
        QString rawDestination;
        bool haveDestination = false;
        int afterDestination = probe;
        if (probe < length && line.at(probe) == QLatin1Char('<')) {
            int cursor = probe + 1;
            QString raw;
            while (cursor < length) {
                if (line.at(cursor) == QLatin1Char('\\') && cursor + 1 < length) {
                    raw += line.at(cursor);
                    raw += line.at(cursor + 1);
                    cursor += 2;
                    continue;
                }
                if (line.at(cursor) == QLatin1Char('>')) {
                    haveDestination = true;
                    afterDestination = cursor + 1;
                    break;
                }
                raw += line.at(cursor);
                ++cursor;
            }
            if (haveDestination)
                rawDestination = raw;
        } else {
            int cursor = probe;
            int depth = 0;
            QString raw;
            while (cursor < length) {
                const QChar current = line.at(cursor);
                if (current == QLatin1Char('\\') && cursor + 1 < length) {
                    raw += current;
                    raw += line.at(cursor + 1);
                    cursor += 2;
                    continue;
                }
                if (current == QLatin1Char('(')) {
                    ++depth;
                    raw += current;
                    ++cursor;
                    continue;
                }
                if (current == QLatin1Char(')')) {
                    if (depth == 0)
                        break;
                    --depth;
                    raw += current;
                    ++cursor;
                    continue;
                }
                if (current.isSpace() && depth == 0)
                    break;
                raw += current;
                ++cursor;
            }
            if (!raw.isEmpty()) {
                haveDestination = true;
                rawDestination = raw;
                afterDestination = cursor;
            }
        }
        if (!haveDestination) {
            ++index;
            continue;
        }

        int cursor = afterDestination;
        while (cursor < length && line.at(cursor).isSpace())
            ++cursor;
        if (cursor < length
            && (line.at(cursor) == QLatin1Char('"') || line.at(cursor) == QLatin1Char('\'')
                || line.at(cursor) == QLatin1Char('('))) {
            const QChar opening = line.at(cursor);
            const QChar closing = opening == QLatin1Char('(') ? QChar(QLatin1Char(')'))
                                                               : opening;
            ++cursor;
            while (cursor < length) {
                if (line.at(cursor) == QLatin1Char('\\') && cursor + 1 < length) {
                    cursor += 2;
                    continue;
                }
                if (line.at(cursor) == closing) {
                    ++cursor;
                    break;
                }
                ++cursor;
            }
            while (cursor < length && line.at(cursor).isSpace())
                ++cursor;
        }
        if (cursor < length && line.at(cursor) == QLatin1Char(')')) {
            ImageSpan span;
            span.start = index;
            span.end = cursor + 1;
            span.destination = unescapeImageTarget(rawDestination);
            spans.append(span);
            index = cursor + 1;
            continue;
        }
        ++index;
    }
    return spans;
}

void cleanupImportedAttachments(const NoteStore *store, const QString &noteId,
                                const QList<ImportedImage> &images)
{
    if (!store)
        return;
    for (const ImportedImage &image : images) {
        if (image.attachment)
            store->removeAttachment(noteId, image.target);
    }
    const QString directory = store->attachmentDir(noteId);
    if (!directory.isEmpty())
        QDir().rmdir(directory);
}

bool preprocessImages(const QString &markdown, const QString &baseDirectory,
                      const QString &noteId, const NoteStore *store,
                      QString *processed, QList<ImportedImage> *images,
                      QString *error, bool skipBrokenImages)
{
    QString text = markdown;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QStringList lines = text.split(QLatin1Char('\n'));
    QStringList output;
    output.reserve(lines.size());
    QChar fenceCharacter;
    int fenceLength = 0;
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("```")) || trimmed.startsWith(QStringLiteral("~~~"))) {
            const QChar marker = trimmed.at(0);
            int run = 0;
            while (run < trimmed.size() && trimmed.at(run) == marker)
                ++run;
            if (fenceLength == 0) {
                fenceCharacter = marker;
                fenceLength = run;
            } else if (marker == fenceCharacter && run >= fenceLength) {
                fenceLength = 0;
            }
            output.append(line);
            continue;
        }
        // DNote's Markdown loader trims list indentation, and Yuque exports
        // nested lists with tab/four-space continuation lines that can carry
        // images. Only fenced code blocks keep literal image syntax.
        if (fenceLength > 0) {
            output.append(line);
            continue;
        }

        const QList<ImageSpan> spans = findImageSpans(line);
        if (spans.isEmpty()) {
            output.append(line);
            continue;
        }
        QString replaced = line;
        struct Replacement
        {
            int start = 0;
            int length = 0;
            QString sentinel;
        };
        QList<Replacement> replacements;
        for (const ImageSpan &span : spans) {
            const QString destination = span.destination.trimmed();
            if (destination.isEmpty())
                continue;
            ImportedImage image;
            image.sentinel = imageSentinel(images->size());
            if (isRemoteDestination(destination)) {
                image.target = destination;
                image.remote = true;
                images->append(image);
                replacements.append({span.start, span.end - span.start, image.sentinel});
                continue;
            }
            QString localPath;
            if (destination.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
                // Keep percent encoding until QUrl parses the file URL so an
                // encoded '#'/'?' cannot become a fragment/query delimiter.
                localPath = QUrl::fromEncoded(destination.toUtf8()).toLocalFile();
            } else {
                const QString decoded = QUrl::fromPercentEncoding(destination.toUtf8());
                if (QDir::isAbsolutePath(decoded))
                    localPath = QDir::cleanPath(decoded);
                else
                    localPath = QDir(baseDirectory).filePath(QDir::cleanPath(decoded));
            }
            const QFileInfo source(localPath);
            if (!source.exists() || !source.isFile()) {
                if (skipBrokenImages) {
                    // Drop only the broken image reference; the rest of the
                    // Markdown still imports into the note.
                    replacements.append({span.start, span.end - span.start, QString()});
                    continue;
                }
                setError(error, QStringLiteral("图片文件不存在：%1").arg(localPath));
                cleanupImportedAttachments(store, noteId, *images);
                return false;
            }
            const QImage probe(localPath);
            if (probe.isNull()) {
                if (skipBrokenImages) {
                    replacements.append({span.start, span.end - span.start, QString()});
                    continue;
                }
                setError(error, QStringLiteral("图片无法读取：%1").arg(localPath));
                cleanupImportedAttachments(store, noteId, *images);
                return false;
            }
            QString copyError;
            const QString attachment = store ? store->addAttachment(noteId, localPath, &copyError)
                                             : QString();
            if (attachment.isEmpty()) {
                setError(error, copyError.isEmpty()
                                     ? QStringLiteral("无法复制图片：%1").arg(localPath)
                                     : copyError);
                cleanupImportedAttachments(store, noteId, *images);
                return false;
            }
            image.target = attachment;
            image.size = probe.size();
            image.attachment = true;
            images->append(image);
            replacements.append({span.start, span.end - span.start, image.sentinel});
        }
        for (auto it = replacements.crbegin(); it != replacements.crend(); ++it)
            replaced.replace(it->start, it->length, it->sentinel);
        output.append(replaced);
    }
    *processed = output.join(QLatin1Char('\n'));
    return true;
}

QString uniqueAssetName(const QString &fileName, const QString &assetsDir,
                        QSet<QString> *usedNames)
{
    QString base = MarkdownTransfer::sanitizeFileBaseName(fileName);
    if (base.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive))
        base.chop(3);
    if (base.isEmpty())
        base = QStringLiteral("image");
    const QFileInfo info(base);
    const QString suffix = info.suffix();
    const QString stem = suffix.isEmpty() ? base : base.left(base.size() - suffix.size() - 1);
    QString candidate = suffix.isEmpty() ? stem : stem + QLatin1Char('.') + suffix;
    int index = 2;
    while ((usedNames && usedNames->contains(candidate.toLower()))
           || QFileInfo::exists(QDir(assetsDir).filePath(candidate))) {
        candidate = suffix.isEmpty()
            ? QStringLiteral("%1-%2").arg(stem).arg(index++)
            : QStringLiteral("%1-%2.%3").arg(stem).arg(index++).arg(suffix);
    }
    if (usedNames)
        usedNames->insert(candidate.toLower());
    return candidate;
}

void cleanupExportedAssets(const QStringList &createdFiles, const QStringList &createdDirs)
{
    for (const QString &file : createdFiles)
        QFile::remove(file);
    for (auto it = createdDirs.crbegin(); it != createdDirs.crend(); ++it)
        QDir().rmdir(*it);
}

void replaceSentinelImages(NoteEditor *editor, const QList<ImportedImage> &images)
{
    if (!editor || images.isEmpty())
        return;
    QTextDocument *document = editor->document();
    struct Occurrence
    {
        int start = 0;
        int length = 0;
        QSize size;
        QString target;
        bool remote = false;
    };
    QList<Occurrence> occurrences;
    for (const ImportedImage &image : images) {
        const QTextCursor found = document->find(image.sentinel, 0);
        if (found.isNull())
            continue;
        Occurrence occurrence;
        occurrence.start = found.selectionStart();
        occurrence.length = found.selectionEnd() - found.selectionStart();
        occurrence.size = image.size;
        occurrence.target = image.target;
        occurrence.remote = image.remote;
        occurrences.append(occurrence);
    }
    std::sort(occurrences.begin(), occurrences.end(),
              [](const Occurrence &left, const Occurrence &right) {
                  return left.start > right.start;
              });
    const int maxWidth = qMax(120, Theme::NoteDefaultWidth - 100);
    for (const Occurrence &occurrence : occurrences) {
        QTextCursor cursor(document);
        cursor.setPosition(occurrence.start);
        cursor.setPosition(occurrence.start + occurrence.length, QTextCursor::KeepAnchor);
        QTextImageFormat format;
        format.setName(occurrence.remote ? occurrence.target
                                         : QUrl::fromLocalFile(occurrence.target).toString());
        if (occurrence.size.width() > 0 && occurrence.size.height() > 0) {
            int width = occurrence.size.width();
            int height = occurrence.size.height();
            if (width > maxWidth) {
                height = qMax(1, qRound(height * (static_cast<qreal>(maxWidth) / width)));
                width = maxWidth;
            }
            format.setWidth(width);
            format.setHeight(height);
        }
        cursor.beginEditBlock();
        cursor.removeSelectedText();
        cursor.insertImage(format);
        cursor.endEditBlock();
    }
}

} // namespace

bool MarkdownTransfer::importFile(const QString &filePath, const QString &noteId,
                                  const NoteStore *store, Note *note,
                                  QString *error, bool skipBrokenImages)
{
    if (error)
        error->clear();
    if (!note) {
        setError(error, QStringLiteral("便签对象为空"));
        return false;
    }
    if (!store) {
        setError(error, QStringLiteral("存储不可用"));
        return false;
    }
    if (!isValidNoteId(noteId)) {
        setError(error, QStringLiteral("便签 ID 无效"));
        return false;
    }
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("无法读取文件：%1").arg(file.errorString()));
        return false;
    }
    if (file.size() > MaxImportBytes) {
        setError(error, QStringLiteral("文件超过 20MB 上限"));
        return false;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        setError(error, QStringLiteral("读取文件失败：%1").arg(file.errorString()));
        return false;
    }
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString markdown = decoder(bytes);
    if (decoder.hasError()) {
        setError(error, QStringLiteral("文件不是有效的 UTF-8 文本"));
        return false;
    }

    const QString baseDirectory = QFileInfo(filePath).absolutePath();
    QString processed;
    QList<ImportedImage> images;
    if (!preprocessImages(markdown, baseDirectory, noteId, store, &processed, &images, error,
                          skipBrokenImages))
        return false;

    NoteEditor editor;
    editor.resize(Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
    editor.setNoteColor(NoteColor::Yellow);
    editor.loadMarkdown(processed);
    replaceSentinelImages(&editor, images);

    Note result;
    result.id = noteId;
    result.contentHtml = editor.noteHtml();
    result.plainText = editor.toPlainText();
    result.layoutVersion = 2;
    for (const ImportedImage &image : images) {
        if (image.attachment)
            result.attachments.append(image.target);
    }
    *note = result;
    return true;
}

QString MarkdownTransfer::sanitizeFileBaseName(const QString &title)
{
    static const QRegularExpression illegal(
        QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1F\\x7F]"));
    QString base = title.simplified();
    base.replace(illegal, QStringLiteral("_"));
    while (base.startsWith(QLatin1Char('.'))
           || base.startsWith(QLatin1Char(' ')))
        base.remove(0, 1);
    while (base.endsWith(QLatin1Char('.')) || base.endsWith(QLatin1Char(' ')))
        base.chop(1);
    if (base.size() > 80)
        base = base.left(80).trimmed();
    if (base.isEmpty())
        base = QStringLiteral("未命名便签");
    return base;
}

QString MarkdownTransfer::exportTargetPath(const Note &note, const QString &directory,
                                           QSet<QString> *usedNames)
{
    const QString base = sanitizeFileBaseName(note.displayTitle());
    QString fileName = base + QStringLiteral(".md");
    int suffix = 2;
    while (QFileInfo::exists(QDir(directory).filePath(fileName))
           || (usedNames && usedNames->contains(fileName.toLower()))) {
        fileName = QStringLiteral("%1-%2.md").arg(base).arg(suffix++);
    }
    if (usedNames)
        usedNames->insert(fileName.toLower());
    return QDir(directory).filePath(fileName);
}

bool MarkdownTransfer::exportNote(const Note &note, const QString &targetPath,
                                  QString *error)
{
    if (error)
        error->clear();
    if (!isValidNoteId(note.id)) {
        setError(error, QStringLiteral("便签 ID 无效"));
        return false;
    }
    const QFileInfo targetInfo(targetPath);
    if (!QDir().mkpath(targetInfo.absolutePath())) {
        setError(error, QStringLiteral("无法创建导出目录：%1").arg(targetInfo.absolutePath()));
        return false;
    }

    NoteEditor editor;
    editor.resize(Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
    editor.setNoteColor(note.color, note.customColor);
    editor.loadHtml(note.contentHtml);
    QString markdown = editor.noteMarkdown();

    QStringList createdAssets;
    QStringList createdDirs;
    auto failExport = [&](const QString &message) {
        cleanupExportedAssets(createdAssets, createdDirs);
        setError(error, message);
        return false;
    };

    // Markdown images point either at legacy local files or at managed
    // dnote://media/<noteId>/<filename> attachments. Both forms are copied
    // into assets/<noteId>/ and rewritten to the exported relative path.
    struct ExportImage
    {
        QString sourcePath;
        QString destination;
    };
    QList<ExportImage> images;
    for (const QString &sourcePath : NoteStore::referencedImages(note.contentHtml))
        images.append({sourcePath, markdownDestination(sourcePath)});

    static const QRegularExpression htmlImages(
        QStringLiteral("<img\\b[^>]*\\bsrc\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"),
        QRegularExpression::CaseInsensitiveOption);
    QStringList mediaSources;
    auto htmlMatches = htmlImages.globalMatch(note.contentHtml);
    while (htmlMatches.hasNext()) {
        const QRegularExpressionMatch match = htmlMatches.next();
        const QString value = match.captured(2).isEmpty() ? match.captured(3)
                                                          : match.captured(2);
        if (value.startsWith(QStringLiteral("dnote://media/"), Qt::CaseInsensitive))
            mediaSources.append(value);
    }
    static const QRegularExpression jsonImages(
        QStringLiteral("\"src\"\\s*:\\s*\"(dnote://media/[^\"]+)\""));
    auto jsonMatches = jsonImages.globalMatch(note.contentJson);
    while (jsonMatches.hasNext())
        mediaSources.append(jsonMatches.next().captured(1));

    QSet<QString> mediaDestinations;
    for (const QString &source : mediaSources) {
        QString filename;
        if (!mediaReferenceFilename(source, &filename))
            continue;
        const QString destination = markdownDestination(source);
        if (mediaDestinations.contains(destination))
            continue;
        QString sourcePath;
        for (const QString &attachment : note.attachments) {
            if (QFileInfo(attachment).fileName() == filename) {
                sourcePath = attachment;
                break;
            }
        }
        if (sourcePath.isEmpty())
            return failExport(QStringLiteral("图片附件不存在：%1").arg(source));
        mediaDestinations.insert(destination);
        images.append({sourcePath, destination});
    }

    if (!images.isEmpty()) {
        const QString assetsRelative = QStringLiteral("assets/") + note.id;
        const QString assetsRoot = targetInfo.absolutePath() + QStringLiteral("/assets");
        const QString assetsDirectory = targetInfo.absolutePath() + QLatin1Char('/')
            + assetsRelative;
        const bool assetsRootExisted = QFileInfo::exists(assetsRoot);
        const bool assetsDirectoryExisted = QFileInfo::exists(assetsDirectory);
        if (!QDir().mkpath(assetsDirectory))
            return failExport(QStringLiteral("无法创建图片目录：%1").arg(assetsDirectory));
        if (!assetsRootExisted)
            createdDirs.append(assetsRoot);
        if (!assetsDirectoryExisted)
            createdDirs.append(assetsDirectory);

        QSet<QString> usedNames;
        QHash<QString, QString> copiedSources;
        for (const ExportImage &image : images) {
            const QFileInfo sourceInfo(image.sourcePath);
            if (!sourceInfo.exists() || !sourceInfo.isFile())
                return failExport(QStringLiteral("图片文件不存在：%1").arg(image.sourcePath));
            const QString sourceKey = sourceInfo.canonicalFilePath();
            QString relativePath = copiedSources.value(sourceKey);
            if (relativePath.isEmpty()) {
                const QString assetName = uniqueAssetName(sourceInfo.fileName(), assetsDirectory,
                                                          &usedNames);
                const QString targetAsset = QDir(assetsDirectory).filePath(assetName);
                if (!QFile::copy(sourceInfo.absoluteFilePath(), targetAsset)) {
                    QFile::remove(targetAsset);
                    return failExport(QStringLiteral("无法复制图片：%1").arg(image.sourcePath));
                }
                createdAssets.append(targetAsset);
                relativePath = assetsRelative + QLatin1Char('/') + assetName;
                copiedSources.insert(sourceKey, relativePath);
            }
            markdown.replace(QStringLiteral("![](%1)").arg(image.destination),
                             QStringLiteral("![](%1)").arg(markdownDestination(relativePath)));
        }
    }

    QSaveFile output(targetPath);
    if (!output.open(QIODevice::WriteOnly))
        return failExport(QStringLiteral("无法写入文件：%1").arg(output.errorString()));
    const QByteArray encoded = markdown.toUtf8();
    if (output.write(encoded) != encoded.size()) {
        const QString message = QStringLiteral("写入文件失败：%1").arg(output.errorString());
        output.cancelWriting();
        return failExport(message);
    }
    if (!output.commit())
        return failExport(QStringLiteral("保存文件失败：%1").arg(output.errorString()));
    return true;
}
