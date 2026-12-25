#include "sync/CloudSnapshotCodec.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUuid>

#include <functional>

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

QString normalizedId(const QString &id)
{
    return id.toLower();
}

QString canonicalUuid(const QString &id)
{
    return QUuid::fromString(id).toString(QUuid::WithoutBraces).toLower();
}

QString isoDateTime(const QDateTime &dateTime)
{
    return dateTime.isValid() ? dateTime.toString(Qt::ISODateWithMs) : QString();
}

QDateTime parseDateTime(const QString &value, bool *ok = nullptr)
{
    if (ok)
        *ok = true;
    if (value.isEmpty())
        return QDateTime();
    QDateTime result = QDateTime::fromString(value, Qt::ISODateWithMs);
    if (!result.isValid())
        result = QDateTime::fromString(value, Qt::ISODate);
    if (!result.isValid() && ok)
        *ok = false;
    return result;
}

bool isStringArray(const QJsonValue &value, QStringList *out = nullptr)
{
    if (!value.isArray())
        return false;
    QStringList list;
    for (const QJsonValue &entry : value.toArray()) {
        if (!entry.isString())
            return false;
        list.append(entry.toString());
    }
    if (out)
        *out = list;
    return true;
}

QJsonObject noteObject(const Note &note)
{
    QJsonObject object = note.toJson();
    QJsonArray attachments;
    for (const QString &filename : note.attachments)
        attachments.append(filename);
    object.insert(QStringLiteral("attachments"), attachments);
    return object;
}

using SourceRewriter = std::function<bool(const QString &, QString *replacement, QString *error)>;

bool rewriteSourceValues(const QString &html, const SourceRewriter &rewrite, QString *output,
                         QString *error)
{
    static const QRegularExpression pattern(
        QStringLiteral("<img\\b[^>]*?\\bsrc\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)')"),
        QRegularExpression::CaseInsensitiveOption);
    QString result;
    int last = 0;
    auto matches = pattern.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const int group = match.capturedStart(1) >= 0 ? 1 : 2;
        const int start = match.capturedStart(group);
        if (start < 0)
            continue;
        const int length = match.capturedLength(group);
        const QString source = match.captured(group);
        QString replacement;
        if (!rewrite(source, &replacement, error))
            return false;
        result += html.mid(last, start - last);
        result += replacement;
        last = start + length;
    }
    result += html.mid(last);
    if (output)
        *output = result;
    return true;
}

} // namespace

bool CloudSnapshotCodec::isValidUuid(const QString &value)
{
    const QUuid uuid = QUuid::fromString(value);
    return !uuid.isNull()
        && uuid.toString(QUuid::WithoutBraces).compare(value, Qt::CaseInsensitive) == 0;
}

bool CloudSnapshotCodec::isValidSha256(const QString &value)
{
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{64}$"));
    return pattern.match(value).hasMatch();
}

bool CloudSnapshotCodec::isSafeFilename(const QString &value)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$"));
    return pattern.match(value).hasMatch();
}

QString CloudSnapshotCodec::sha256Hex(const QByteArray &bytes)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

QByteArray CloudSnapshotCodec::serializeManifest(const CloudSnapshot &snapshot, QString *error)
{
    if (snapshot.formatVersion != 1) {
        setError(error, QStringLiteral("不支持的快照版本：%1").arg(snapshot.formatVersion));
        return {};
    }
    QJsonArray notes;
    for (const Note &note : snapshot.notes)
        notes.append(noteObject(note));
    QJsonArray processing;
    for (const NoteProcessing &entry : snapshot.processing) {
        QJsonObject object;
        object.insert(QStringLiteral("noteId"), entry.noteId);
        object.insert(QStringLiteral("extractedHash"), entry.extractedHash);
        object.insert(QStringLiteral("extractedAt"), isoDateTime(entry.extractedAt));
        object.insert(QStringLiteral("extractorVersion"), entry.extractorVersion);
        object.insert(QStringLiteral("lastError"), entry.lastError);
        object.insert(QStringLiteral("lastAttemptAt"), isoDateTime(entry.lastAttemptAt));
        processing.append(object);
    }
    QJsonArray memories;
    for (const MemoryItem &item : snapshot.memories) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), item.id);
        object.insert(QStringLiteral("noteId"), item.noteId);
        object.insert(QStringLiteral("kind"), memoryKindToKey(item.kind));
        object.insert(QStringLiteral("title"), item.title);
        object.insert(QStringLiteral("content"), item.content);
        object.insert(QStringLiteral("eventTime"), item.eventTime);
        QJsonArray keywords;
        for (const QString &keyword : item.keywords)
            keywords.append(keyword);
        object.insert(QStringLiteral("keywords"), keywords);
        object.insert(QStringLiteral("sourceHash"), item.sourceHash);
        object.insert(QStringLiteral("createdAt"), isoDateTime(item.createdAt));
        memories.append(object);
    }
    QJsonArray attachments;
    for (const CloudAttachment &attachment : snapshot.attachments) {
        QJsonObject object;
        object.insert(QStringLiteral("noteId"), attachment.noteId);
        object.insert(QStringLiteral("filename"), attachment.filename);
        object.insert(QStringLiteral("sha256"), attachment.sha256);
        object.insert(QStringLiteral("size"), static_cast<double>(attachment.size));
        attachments.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), snapshot.formatVersion);
    root.insert(QStringLiteral("dnoteVersion"), snapshot.dnoteVersion);
    root.insert(QStringLiteral("exportedAt"), snapshot.exportedAt);
    root.insert(QStringLiteral("notes"), notes);
    root.insert(QStringLiteral("noteProcessing"), processing);
    root.insert(QStringLiteral("memories"), memories);
    root.insert(QStringLiteral("attachments"), attachments);
    setError(error, QString());
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool CloudSnapshotCodec::parseManifest(const QByteArray &json, CloudSnapshot *snapshot,
                                       QString *error)
{
    setError(error, QString());
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, QStringLiteral("快照 JSON 无效：%1").arg(parseError.errorString()));
        return false;
    }
    const QJsonObject root = document.object();
    const QJsonValue formatVersionValue = root.value(QStringLiteral("formatVersion"));
    if (!formatVersionValue.isDouble() || formatVersionValue.toDouble() != 1.0) {
        setError(error, QStringLiteral("不支持的快照格式版本"));
        return false;
    }
    for (const QString &field : {QStringLiteral("dnoteVersion"), QStringLiteral("exportedAt")}) {
        if (root.contains(field) && !root.value(field).isString()) {
            setError(error, QStringLiteral("快照字段类型错误：%1").arg(field));
            return false;
        }
    }
    const QJsonValue notesValue = root.value(QStringLiteral("notes"));
    const QJsonValue processingValue = root.value(QStringLiteral("noteProcessing"));
    const QJsonValue memoriesValue = root.value(QStringLiteral("memories"));
    const QJsonValue attachmentsValue = root.value(QStringLiteral("attachments"));
    if (!notesValue.isArray() || !processingValue.isArray() || !memoriesValue.isArray()
        || !attachmentsValue.isArray()) {
        setError(error, QStringLiteral("快照缺少必需的数据数组"));
        return false;
    }
    const QJsonArray notesArray = notesValue.toArray();
    const QJsonArray processingArray = processingValue.toArray();
    const QJsonArray memoriesArray = memoriesValue.toArray();
    const QJsonArray attachmentsArray = attachmentsValue.toArray();
    if (notesArray.size() > 100000 || memoriesArray.size() > 500000
        || processingArray.size() > 100000 || attachmentsArray.size() > 500000) {
        setError(error, QStringLiteral("快照数据量超出限制"));
        return false;
    }

    CloudSnapshot result;
    result.formatVersion = 1;
    if (root.value(QStringLiteral("dnoteVersion")).isString())
        result.dnoteVersion = root.value(QStringLiteral("dnoteVersion")).toString();
    if (root.value(QStringLiteral("exportedAt")).isString())
        result.exportedAt = root.value(QStringLiteral("exportedAt")).toString();

    QHash<QString, QSet<QString>> noteFilenames;
    QSet<QString> noteIds;
    for (const QJsonValue &value : notesArray) {
        if (!value.isObject()) {
            setError(error, QStringLiteral("快照中的便签条目必须是对象"));
            return false;
        }
        const QJsonObject object = value.toObject();
        if (!object.value(QStringLiteral("id")).isString()
            || !isValidUuid(object.value(QStringLiteral("id")).toString())) {
            setError(error, QStringLiteral("快照中存在无效的便签 ID"));
            return false;
        }
        const QString id = canonicalUuid(object.value(QStringLiteral("id")).toString());
        const QString key = normalizedId(id);
        if (noteIds.contains(key)) {
            setError(error, QStringLiteral("快照中存在重复的便签 ID：%1").arg(id));
            return false;
        }
        noteIds.insert(key);
        QStringList filenames;
        if (object.contains(QStringLiteral("attachments"))) {
            if (!isStringArray(object.value(QStringLiteral("attachments")), &filenames)) {
                setError(error, QStringLiteral("便签附件列表无效：%1").arg(id));
                return false;
            }
        }
        QSet<QString> filenameSet;
        for (const QString &filename : filenames) {
            if (!isSafeFilename(filename)) {
                setError(error, QStringLiteral("便签包含不安全的附件文件名：%1").arg(filename));
                return false;
            }
            if (filenameSet.contains(filename)) {
                setError(error, QStringLiteral("便签包含重复附件：%1").arg(filename));
                return false;
            }
            filenameSet.insert(filename);
        }
        noteFilenames.insert(key, filenameSet);
        Note note = Note::fromJson(object);
        if (!isValidUuid(note.id) || normalizedId(note.id) != key) {
            setError(error, QStringLiteral("便签 ID 解析不一致"));
            return false;
        }
        note.id = id;
        result.notes.append(note);
    }

    QSet<QString> processingNoteIds;
    for (const QJsonValue &value : processingArray) {
        if (!value.isObject()) {
            setError(error, QStringLiteral("记忆状态条目必须是对象"));
            return false;
        }
        const QJsonObject object = value.toObject();
        const QString noteId = object.value(QStringLiteral("noteId")).toString();
        if (!object.value(QStringLiteral("noteId")).isString() || !isValidUuid(noteId)
            || !noteIds.contains(normalizedId(noteId))) {
            setError(error, QStringLiteral("记忆状态引用了不存在的便签"));
            return false;
        }
        const QString key = normalizedId(canonicalUuid(noteId));
        if (processingNoteIds.contains(key)) {
            setError(error, QStringLiteral("记忆状态包含重复便签"));
            return false;
        }
        processingNoteIds.insert(key);
        for (const QString &field : {QStringLiteral("extractedHash"),
                                     QStringLiteral("extractedAt"),
                                     QStringLiteral("lastError"),
                                     QStringLiteral("lastAttemptAt")}) {
            if (!object.value(field).isString()) {
                setError(error, QStringLiteral("记忆状态字段类型错误：%1").arg(field));
                return false;
            }
        }
        if (!object.value(QStringLiteral("extractorVersion")).isDouble()) {
            setError(error, QStringLiteral("记忆状态 extractorVersion 类型错误"));
            return false;
        }
        NoteProcessing entry;
        entry.noteId = canonicalUuid(noteId);
        entry.extractedHash = object.value(QStringLiteral("extractedHash")).toString();
        bool ok = true;
        entry.extractedAt = parseDateTime(
            object.value(QStringLiteral("extractedAt")).toString(), &ok);
        if (!ok) {
            setError(error, QStringLiteral("记忆状态 extractedAt 日期无效"));
            return false;
        }
        entry.extractorVersion = object.value(QStringLiteral("extractorVersion")).toInt();
        entry.lastError = object.value(QStringLiteral("lastError")).toString();
        entry.lastAttemptAt = parseDateTime(
            object.value(QStringLiteral("lastAttemptAt")).toString(), &ok);
        if (!ok) {
            setError(error, QStringLiteral("记忆状态 lastAttemptAt 日期无效"));
            return false;
        }
        result.processing.append(entry);
    }

    QSet<QString> memoryIds;
    for (const QJsonValue &value : memoriesArray) {
        if (!value.isObject()) {
            setError(error, QStringLiteral("记忆条目必须是对象"));
            return false;
        }
        const QJsonObject object = value.toObject();
        const QString idRaw = object.value(QStringLiteral("id")).toString();
        const QString noteIdRaw = object.value(QStringLiteral("noteId")).toString();
        if (!object.value(QStringLiteral("id")).isString() || !isValidUuid(idRaw)
            || !object.value(QStringLiteral("noteId")).isString()
            || !isValidUuid(noteIdRaw)
            || !noteIds.contains(normalizedId(canonicalUuid(noteIdRaw)))) {
            setError(error, QStringLiteral("记忆条目包含无效 ID 或来源便签"));
            return false;
        }
        const QString id = canonicalUuid(idRaw);
        const QString noteId = canonicalUuid(noteIdRaw);
        const QString memoryKey = normalizedId(id);
        if (memoryIds.contains(memoryKey)) {
            setError(error, QStringLiteral("记忆条目包含重复 ID：%1").arg(id));
            return false;
        }
        memoryIds.insert(memoryKey);
        for (const QString &field : {QStringLiteral("kind"), QStringLiteral("title"),
                                     QStringLiteral("content"), QStringLiteral("eventTime"),
                                     QStringLiteral("sourceHash"),
                                     QStringLiteral("createdAt")}) {
            if (!object.value(field).isString()) {
                setError(error, QStringLiteral("记忆字段类型错误：%1").arg(field));
                return false;
            }
        }
        QStringList keywords;
        if (!isStringArray(object.value(QStringLiteral("keywords")), &keywords)) {
            setError(error, QStringLiteral("记忆 keywords 必须是字符串数组"));
            return false;
        }
        const QString kind = object.value(QStringLiteral("kind")).toString();
        if (kind != QLatin1String("episode") && kind != QLatin1String("fact")
            && kind != QLatin1String("preference") && kind != QLatin1String("entity")) {
            setError(error, QStringLiteral("记忆 kind 无效：%1").arg(kind));
            return false;
        }
        bool ok = true;
        const QDateTime createdAt = parseDateTime(
            object.value(QStringLiteral("createdAt")).toString(), &ok);
        if (!ok) {
            setError(error, QStringLiteral("记忆 createdAt 日期无效"));
            return false;
        }
        MemoryItem item;
        item.id = id;
        item.noteId = noteId;
        item.kind = memoryKindFromKey(kind);
        item.title = object.value(QStringLiteral("title")).toString();
        item.content = object.value(QStringLiteral("content")).toString();
        item.eventTime = object.value(QStringLiteral("eventTime")).toString();
        item.keywords = keywords;
        item.sourceHash = object.value(QStringLiteral("sourceHash")).toString();
        item.createdAt = createdAt;
        result.memories.append(item);
    }

    QHash<QString, qint64> shaSizes;
    QSet<QString> attachmentPairs;
    QHash<QString, QSet<QString>> listedFilenames;
    for (const QJsonValue &value : attachmentsArray) {
        if (!value.isObject()) {
            setError(error, QStringLiteral("附件条目必须是对象"));
            return false;
        }
        const QJsonObject object = value.toObject();
        const QString noteIdRaw = object.value(QStringLiteral("noteId")).toString();
        const QString filename = object.value(QStringLiteral("filename")).toString();
        const QString sha = object.value(QStringLiteral("sha256")).toString();
        if (!object.value(QStringLiteral("noteId")).isString() || !isValidUuid(noteIdRaw)
            || !noteIds.contains(normalizedId(canonicalUuid(noteIdRaw)))) {
            setError(error, QStringLiteral("附件引用了不存在的便签"));
            return false;
        }
        const QString noteId = canonicalUuid(noteIdRaw);
        if (!object.value(QStringLiteral("filename")).isString() || !isSafeFilename(filename)) {
            setError(error, QStringLiteral("附件文件名无效：%1").arg(filename));
            return false;
        }
        if (!object.value(QStringLiteral("sha256")).isString() || !isValidSha256(sha)) {
            setError(error, QStringLiteral("附件 SHA-256 无效"));
            return false;
        }
        if (!object.value(QStringLiteral("size")).isDouble()) {
            setError(error, QStringLiteral("附件大小类型错误"));
            return false;
        }
        const double sizeDouble = object.value(QStringLiteral("size")).toDouble();
        if (sizeDouble < 0 || sizeDouble > static_cast<double>(CloudMaxAttachmentBytes)
            || sizeDouble != static_cast<double>(static_cast<qint64>(sizeDouble))) {
            setError(error, QStringLiteral("附件大小超出限制"));
            return false;
        }
        const qint64 size = static_cast<qint64>(sizeDouble);
        const QString noteKey = normalizedId(noteId);
        if (!noteFilenames.value(noteKey).contains(filename)) {
            setError(error, QStringLiteral("附件 %1 未列入对应便签的附件列表").arg(filename));
            return false;
        }
        if (attachmentPairs.contains(noteKey + QLatin1Char('\n') + filename)) {
            setError(error, QStringLiteral("附件条目重复：%1").arg(filename));
            return false;
        }
        attachmentPairs.insert(noteKey + QLatin1Char('\n') + filename);
        listedFilenames[noteKey].insert(filename);
        if (shaSizes.contains(sha)) {
            if (shaSizes.value(sha) != size) {
                setError(error, QStringLiteral("相同附件内容的条目大小不一致"));
                return false;
            }
        } else {
            shaSizes.insert(sha, size);
        }
        CloudAttachment attachment;
        attachment.noteId = noteId;
        attachment.filename = filename;
        attachment.sha256 = sha;
        attachment.size = size;
        result.attachments.append(attachment);
    }

    for (auto it = noteFilenames.cbegin(); it != noteFilenames.cend(); ++it) {
        const QSet<QString> &expected = it.value();
        const QSet<QString> &actual = listedFilenames.value(it.key());
        if (expected != actual) {
            setError(error, QStringLiteral("便签附件列表与快照附件条目不匹配"));
            return false;
        }
    }

    if (snapshot)
        *snapshot = result;
    return true;
}

QString CloudSnapshotCodec::attachmentPlaceholder(const QString &noteId, const QString &filename)
{
    return QStringLiteral("dnote-attachment://%1/%2").arg(normalizedId(noteId), filename);
}

QString CloudSnapshotCodec::pathKey(const QString &path)
{
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath() : canonical);
}

bool CloudSnapshotCodec::portableHtml(const QString &html, const QString &noteId,
                                      const QHash<QString, QString> &canonicalToFilename,
                                      QString *output, QString *error)
{
    setError(error, QString());
    return rewriteSourceValues(
        html,
        [&](const QString &source, QString *replacement, QString *) {
            const QUrl url(source);
            if (!url.isLocalFile()) {
                *replacement = source;
                return true;
            }
            const QString key = pathKey(url.toLocalFile());
            const auto it = canonicalToFilename.constFind(key);
            if (it != canonicalToFilename.constEnd())
                *replacement = attachmentPlaceholder(noteId, it.value());
            else
                *replacement = source;
            return true;
        },
        output, error);
}

bool CloudSnapshotCodec::restoreHtml(const QString &html, const QString &noteId,
                                     const QHash<QString, QString> &filenameToLocalPath,
                                     QString *output, QString *error)
{
    setError(error, QString());
    const QString prefix = QStringLiteral("dnote-attachment://");
    return rewriteSourceValues(
        html,
        [&](const QString &source, QString *replacement, QString *innerError) {
            if (!source.startsWith(prefix, Qt::CaseInsensitive)) {
                *replacement = source;
                return true;
            }
            const QString rest = source.mid(prefix.size());
            const int slash = rest.indexOf(QLatin1Char('/'));
            const QString sourceNoteId = slash > 0 ? rest.left(slash) : QString();
            const QString filename = slash > 0 ? rest.mid(slash + 1) : QString();
            if (!isValidUuid(sourceNoteId)
                || normalizedId(sourceNoteId) != normalizedId(noteId)
                || !isSafeFilename(filename)) {
                setError(innerError, QStringLiteral("快照包含无效的附件引用：%1").arg(source));
                return false;
            }
            const auto it = filenameToLocalPath.constFind(filename);
            if (it == filenameToLocalPath.constEnd()) {
                setError(innerError, QStringLiteral("快照引用未知附件：%1").arg(filename));
                return false;
            }
            *replacement = QUrl::fromLocalFile(it.value()).toString();
            return true;
        },
        output, error);
}
