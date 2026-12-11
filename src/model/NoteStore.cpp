#include "NoteStore.h"

#include "util/Paths.h"

#include <QDir>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>

namespace {

bool isValidNoteId(const QString &id)
{
    const QUuid uuid = QUuid::fromString(id);
    return !uuid.isNull()
        && uuid.toString(QUuid::WithoutBraces).compare(id, Qt::CaseInsensitive) == 0;
}

bool isPathInside(const QString &root, const QString &target)
{
    const QString canonicalRoot = QFileInfo(root).canonicalFilePath();
    const QString canonicalTarget = QFileInfo(target).canonicalFilePath();
    if (canonicalRoot.isEmpty() || canonicalTarget.isEmpty())
        return false;
    return canonicalTarget != canonicalRoot
        && canonicalTarget.startsWith(canonicalRoot + QDir::separator());
}

} // namespace

NoteStore::NoteStore(QString rootPath)
    : m_rootPath(rootPath.isEmpty() ? Paths::dataRoot() : std::move(rootPath))
{
    ensureLayout();
}

QString NoteStore::notesDir() const
{
    return m_rootPath + QStringLiteral("/notes");
}

QString NoteStore::attachmentsRoot() const
{
    return m_rootPath + QStringLiteral("/attachments");
}

QString NoteStore::attachmentDir(const QString &noteId) const
{
    if (!isValidNoteId(noteId))
        return QString();
    return attachmentsRoot() + QLatin1Char('/') + noteId;
}

QString NoteStore::noteFilePath(const QString &noteId) const
{
    if (!isValidNoteId(noteId))
        return QString();
    return notesDir() + QLatin1Char('/') + noteId + QStringLiteral(".json");
}

void NoteStore::ensureLayout() const
{
    Paths::ensureDir(notesDir());
    Paths::ensureDir(attachmentsRoot());
}

QList<Note> NoteStore::loadAll(QString *error) const
{
    QList<Note> notes;
    const QDir dir(notesDir());
    const QStringList files = dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QString &file : files) {
        QFile input(dir.filePath(file));
        if (!input.open(QIODevice::ReadOnly)) {
            if (error)
                *error = QStringLiteral("无法读取 %1: %2").arg(file, input.errorString());
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(input.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            if (error)
                *error = QStringLiteral("便签文件损坏 %1: %2").arg(file, parseError.errorString());
            continue;
        }
        Note note = Note::fromJson(document.object());
        if (!isValidNoteId(note.id)) {
            qWarning() << "DNote: ignoring note with invalid id" << note.id;
            continue;
        }
        // The file name is the note id. A mismatch would load two entries with
        // the same id, and deleting the note would leave the copy behind.
        if (file != note.id + QStringLiteral(".json")) {
            qWarning() << "DNote: ignoring note file whose name does not match its id"
                       << file << note.id;
            continue;
        }
        notes.append(note);
    }
    return notes;
}

bool NoteStore::save(const Note &note, QString *error) const
{
    const QString path = noteFilePath(note.id);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("便签 ID 无效");
        return false;
    }
    ensureLayout();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("无法写入 %1: %2").arg(path, file.errorString());
        return false;
    }
    const QByteArray payload = QJsonDocument(note.toJson()).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        if (error)
            *error = QStringLiteral("写入不完整 %1: %2").arg(path, file.errorString());
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = QStringLiteral("保存失败 %1: %2").arg(path, file.errorString());
        return false;
    }
    // Notes are private: keep them readable by the owner only.
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool NoteStore::remove(const Note &note, QString *error) const
{
    const QString path = noteFilePath(note.id);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("便签 ID 无效");
        return false;
    }
    if (QFile::exists(path) && !QFile::remove(path)) {
        if (error)
            *error = QStringLiteral("无法删除 %1").arg(path);
        return false;
    }
    const QString attachmentDirectory = attachmentDir(note.id);
    if (!attachmentDirectory.isEmpty() && isPathInside(attachmentsRoot(), attachmentDirectory)) {
        QDir directory(attachmentDirectory);
        if (directory.exists() && !directory.removeRecursively())
            qWarning() << "DNote: could not remove attachment directory" << attachmentDirectory;
    }
    return true;
}

bool NoteStore::removeAttachment(const QString &noteId, const QString &path, QString *error) const
{
    const QString directory = attachmentDir(noteId);
    if (directory.isEmpty() || path.isEmpty()) {
        if (error)
            *error = QStringLiteral("便签 ID 无效");
        return false;
    }
    if (!QFile::exists(path))
        return true;
    if (!isPathInside(directory, path)) {
        if (error)
            *error = QStringLiteral("附件不属于该便签: %1").arg(path);
        return false;
    }
    if (!QFile::remove(path)) {
        if (error)
            *error = QStringLiteral("无法删除附件 %1").arg(path);
        return false;
    }
    return true;
}

QString NoteStore::addAttachment(const QString &noteId, const QString &sourcePath, QString *error) const
{
    const QFileInfo source(sourcePath);
    if (!source.exists() || !source.isFile()) {
        if (error)
            *error = QStringLiteral("文件不存在: %1").arg(sourcePath);
        return QString();
    }
    if (source.size() > MaxAttachmentBytes) {
        if (error)
            *error = QStringLiteral("文件超过 10MB 上限: %1").arg(sourcePath);
        return QString();
    }
    const QString directory = attachmentDir(noteId);
    if (directory.isEmpty()) {
        if (error)
            *error = QStringLiteral("便签 ID 无效");
        return QString();
    }
    if (!Paths::ensureDir(directory)) {
        if (error)
            *error = QStringLiteral("无法创建附件目录: %1").arg(directory);
        return QString();
    }
    QString suffix = source.suffix();
    if (suffix.isEmpty())
        suffix = QStringLiteral("bin");
    const QString target = directory + QLatin1Char('/')
        + QUuid::createUuid().toString(QUuid::WithoutBraces)
        + QLatin1Char('.') + suffix;
    if (!QFile::copy(source.absoluteFilePath(), target)) {
        if (error)
            *error = QStringLiteral("无法复制附件到 %1").arg(target);
        return QString();
    }
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return target;
}

QString NoteStore::addImageAttachment(const QString &noteId, const QImage &image, QString *error) const
{
    if (image.isNull()) {
        if (error)
            *error = QStringLiteral("图片为空");
        return QString();
    }
    if (image.sizeInBytes() > MaxAttachmentBytes) {
        if (error)
            *error = QStringLiteral("图片超过 10MB 上限");
        return QString();
    }
    const QString directory = attachmentDir(noteId);
    if (directory.isEmpty()) {
        if (error)
            *error = QStringLiteral("便签 ID 无效");
        return QString();
    }
    if (!Paths::ensureDir(directory)) {
        if (error)
            *error = QStringLiteral("无法创建附件目录: %1").arg(directory);
        return QString();
    }
    const QString target = directory + QLatin1Char('/')
        + QUuid::createUuid().toString(QUuid::WithoutBraces)
        + QStringLiteral(".png");
    if (!image.save(target, "PNG")) {
        if (error)
            *error = QStringLiteral("无法保存图片到 %1").arg(target);
        return QString();
    }
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return target;
}

QStringList NoteStore::referencedImages(const QString &html)
{
    static const QRegularExpression sources(
        QStringLiteral("<img\\b[^>]*\\bsrc\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"),
        QRegularExpression::CaseInsensitiveOption);

    QStringList paths;
    auto matches = sources.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const QString value = match.captured(2).isEmpty() ? match.captured(3) : match.captured(2);
        const QUrl url(value);
        if (!url.isLocalFile())
            continue;
        const QString local = url.toLocalFile();
        if (!local.isEmpty() && !paths.contains(local))
            paths.append(local);
    }
    return paths;
}
