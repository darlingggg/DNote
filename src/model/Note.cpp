#include "Note.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>

#include <algorithm>

QString normalizeNoteLocation(const QString &raw)
{
    QString text = raw;
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    text = text.trimmed();
    if (text.isEmpty())
        return QString();

    QStringList parts;
    const QStringList segments = text.split(QLatin1Char('/'));
    for (const QString &segment : segments) {
        QString part;
        for (QChar character : segment) {
            const ushort code = character.unicode();
            if (code < 0x20 || code == 0x7f)
                continue;
            part.append(character);
        }
        part = part.trimmed();
        if (part.isEmpty() || part == QLatin1String("."))
            continue;
        if (part == QLatin1String(".."))
            return QString();
        parts.append(part);
    }
    QString normalized = parts.join(QLatin1Char('/'));
    if (normalized.size() > 1024) {
        // Drop whole trailing segments until the path fits the stored limit.
        while (normalized.size() > 1024 && normalized.contains(QLatin1Char('/')))
            normalized = normalized.left(normalized.lastIndexOf(QLatin1Char('/')));
        if (normalized.size() > 1024)
            normalized = normalized.left(1024);
    }
    return normalized;
}

QString Note::displayTitle() const
{
    if (!title.trimmed().isEmpty())
        return title.trimmed();
    const QStringList lines = plainText.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            QString title = trimmed;
            if (title.size() > 80)
                title = title.left(80) + QStringLiteral("…");
            return title;
        }
    }
    return QStringLiteral("空白便签");
}

bool Note::isReminderDue(const QDateTime &now) const
{
    return reminderAt.isValid() && !reminderFired && reminderAt <= now;
}

QJsonObject Note::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("color"), noteColorToInt(color));
    object.insert(QStringLiteral("customColor"), customColor);
    object.insert(QStringLiteral("fontFamily"), fontFamily);
    object.insert(QStringLiteral("pinned"), pinned);
    object.insert(QStringLiteral("hidden"), hidden);
    object.insert(QStringLiteral("inLibrary"), inLibrary);
    object.insert(QStringLiteral("location"), location);
    object.insert(QStringLiteral("title"), title);
    object.insert(QStringLiteral("dockEdge"), dockEdgeToKey(dockEdge));
    object.insert(QStringLiteral("dockScreen"), dockScreen);
    object.insert(QStringLiteral("x"), geometry.x());
    object.insert(QStringLiteral("y"), geometry.y());
    object.insert(QStringLiteral("width"), geometry.width());
    object.insert(QStringLiteral("height"), geometry.height());
    object.insert(QStringLiteral("createdAt"), createdAt.toString(Qt::ISODateWithMs));
    object.insert(QStringLiteral("updatedAt"), updatedAt.toString(Qt::ISODateWithMs));
    object.insert(QStringLiteral("reminderAt"), reminderAt.toString(Qt::ISODateWithMs));
    object.insert(QStringLiteral("reminderFired"), reminderFired);
    object.insert(QStringLiteral("contentHtml"), contentHtml);
    object.insert(QStringLiteral("plainText"), plainText);
    object.insert(QStringLiteral("opacity"), opacity);
    object.insert(QStringLiteral("fontPointSize"), fontPointSize);
    object.insert(QStringLiteral("layoutVersion"), layoutVersion);
    QJsonArray attachmentArray;
    for (const QString &path : attachments)
        attachmentArray.append(path);
    object.insert(QStringLiteral("attachments"), attachmentArray);
    QJsonArray collapsedArray;
    for (const QString &index : collapsedTodos)
        collapsedArray.append(index);
    object.insert(QStringLiteral("collapsedTodos"), collapsedArray);
    return object;
}

Note Note::fromJson(const QJsonObject &object)
{
    Note note;
    note.id = object.value(QStringLiteral("id")).toString();
    note.color = noteColorFromInt(object.value(QStringLiteral("color")).toInt());
    note.customColor = object.value(QStringLiteral("customColor")).toString();
    // A malformed colour must never be stored: fall back to the preset palette.
    if (!note.customColor.isEmpty()
        && !QRegularExpression(QStringLiteral("^#[0-9A-Fa-f]{6}$")).match(note.customColor).hasMatch())
        note.customColor.clear();
    note.fontFamily = object.value(QStringLiteral("fontFamily")).toString();
    if (note.fontFamily.size() > 128
        || std::any_of(note.fontFamily.cbegin(), note.fontFamily.cend(),
                       [](QChar c) { return c.unicode() < 0x20 || c.unicode() == 0x7f; }))
        note.fontFamily.clear();
    note.pinned = object.value(QStringLiteral("pinned")).toBool(true);
    note.hidden = object.value(QStringLiteral("hidden")).toBool(false);
    // Legacy JSON called this field "archived"; the library migration maps it
    // to inLibrary while old records remain readable.
    note.inLibrary = object.contains(QStringLiteral("inLibrary"))
        ? object.value(QStringLiteral("inLibrary")).toBool(false)
        : object.value(QStringLiteral("archived")).toBool(false);
    note.title = object.value(QStringLiteral("title")).toString();
    note.location = normalizeNoteLocation(object.value(QStringLiteral("location")).toString());
    note.dockEdge = dockEdgeFromKey(object.value(QStringLiteral("dockEdge")).toString());
    note.dockScreen = object.value(QStringLiteral("dockScreen")).toString();
    note.geometry = QRect(object.value(QStringLiteral("x")).toInt(),
                         object.value(QStringLiteral("y")).toInt(),
                         object.value(QStringLiteral("width")).toInt(),
                         object.value(QStringLiteral("height")).toInt());
    note.createdAt = QDateTime::fromString(object.value(QStringLiteral("createdAt")).toString(), Qt::ISODateWithMs);
    note.updatedAt = QDateTime::fromString(object.value(QStringLiteral("updatedAt")).toString(), Qt::ISODateWithMs);
    note.reminderAt = QDateTime::fromString(object.value(QStringLiteral("reminderAt")).toString(), Qt::ISODateWithMs);
    note.reminderFired = object.value(QStringLiteral("reminderFired")).toBool(false);
    if (!note.reminderAt.isValid())
        note.reminderFired = false;
    note.contentHtml = object.value(QStringLiteral("contentHtml")).toString();
    note.plainText = object.value(QStringLiteral("plainText")).toString();
    note.opacity = std::clamp(object.value(QStringLiteral("opacity")).toDouble(1.0), 0.35, 1.0);
    note.layoutVersion = object.value(QStringLiteral("layoutVersion")).toInt(1);
    int storedFontPointSize = object.value(QStringLiteral("fontPointSize")).toInt(13);
    // Version 1 notes stored the old default 13pt body size explicitly; the
    // Yuque-aligned layout uses 11pt (15px) as its default body size.
    if (note.layoutVersion < 2 && storedFontPointSize == 13)
        storedFontPointSize = 11;
    note.fontPointSize = std::clamp(storedFontPointSize, 10, 22);
    const QJsonArray attachmentArray = object.value(QStringLiteral("attachments")).toArray();
    for (const QJsonValue &value : attachmentArray) {
        const QString path = value.toString();
        if (!path.isEmpty())
            note.attachments.append(path);
    }
    const QJsonArray collapsedArray = object.value(QStringLiteral("collapsedTodos")).toArray();
    for (const QJsonValue &value : collapsedArray) {
        const QString index = value.toString();
        if (!index.isEmpty())
            note.collapsedTodos.append(index);
    }
    return note;
}

int noteColorToInt(NoteColor color)
{
    return static_cast<int>(color);
}

NoteColor noteColorFromInt(int value)
{
    if (value < 0 || value > 3)
        return NoteColor::Yellow;
    return static_cast<NoteColor>(value);
}

QString dockEdgeToKey(DockEdge edge)
{
    switch (edge) {
    case DockEdge::Left: return QStringLiteral("left");
    case DockEdge::Right: return QStringLiteral("right");
    case DockEdge::Top: return QStringLiteral("top");
    case DockEdge::None:
    default: return QString();
    }
}

DockEdge dockEdgeFromKey(const QString &key)
{
    if (key == QLatin1String("left"))
        return DockEdge::Left;
    if (key == QLatin1String("right"))
        return DockEdge::Right;
    if (key == QLatin1String("top"))
        return DockEdge::Top;
    return DockEdge::None;
}
