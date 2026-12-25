#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QRect>
#include <QString>
#include <QStringList>

/**
 * @brief Background palette available for a note.
 */
enum class NoteColor {
    Yellow = 0, ///< Warm yellow.
    Mint = 1,   ///< Mint green.
    Blue = 2,   ///< Soft blue.
    Pink = 3,   ///< Soft pink.
};

/**
 * @brief Screen edge a note can be docked to.
 */
enum class DockEdge {
    None = 0, ///< Not docked.
    Left,     ///< Docked to the left edge.
    Right,    ///< Docked to the right edge.
    Top,      ///< Docked to the top edge.
};

/**
 * @brief Converts a dock edge to its stored string value.
 */
QString dockEdgeToKey(DockEdge edge);

/**
 * @brief Converts a stored string to a dock edge.
 */
DockEdge dockEdgeFromKey(const QString &key);

/**
 * @brief Normalizes a note library location path.
 *
 * Locations are relative folder paths separated by '/'. Backslashes are
 * converted, empty and '.' segments are dropped, and paths containing '..'
 * are rejected so the value can never escape the library root.
 */
QString normalizeNoteLocation(const QString &raw);

/**
 * @brief Persistent data for one DNote note.
 *
 * The model is intentionally independent from QtWidgets so it can be stored,
 * serialized and tested without a GUI.
 */
struct Note {
    QString id;                 ///< Unique note identifier (UUID).
    NoteColor color = NoteColor::Yellow; ///< Background color.
    QString customColor;        ///< Optional #RRGGBB background override.
    QString fontFamily;         ///< Optional note font family; empty for the default font.
    bool pinned = true;         ///< Whether the window stays above normal windows.
    bool hidden = false;        ///< Temporarily hidden from the desktop.
    bool inLibrary = false;     ///< Stored in the note library (入库).
    QString location;           ///< Folder path inside the library, empty for root.
    DockEdge dockEdge = DockEdge::None; ///< Screen edge the note is docked to.
    QString dockScreen;         ///< Screen name for a docked note.
    QRect geometry;             ///< Last window geometry in global coordinates.
    QDateTime createdAt;        ///< Creation time.
    QDateTime updatedAt;        ///< Last modification time.
    QDateTime reminderAt;       ///< Reminder time; invalid when unset.
    bool reminderFired = false; ///< Whether the reminder already fired.
    QString contentHtml;        ///< Rich text document stored as HTML.
    QString contentJson;        ///< TipTap document stored as compact JSON; empty for legacy notes.
    QString plainText;          ///< Plain-text mirror used for titles/search.
    QStringList attachments;    ///< Absolute paths of managed attachments.
    QStringList collapsedTodos; ///< Ordinals of the todo items whose children are folded.
    qreal opacity = 1.0;        ///< Background opacity in [0.35, 1.0].
    int fontPointSize = 11;     ///< Base body font size in points.
    int layoutVersion = 2;      ///< Editor layout version for saved-content migrations.

    /**
     * @brief Returns whether the note has a usable identifier.
     */
    bool isValid() const { return !id.isEmpty(); }

    /**
     * @brief Returns the first non-empty line, used in the library and reminders.
     */
    QString displayTitle() const;

    /**
     * @brief Returns true when a reminder exists and is due.
     * @param now Time to compare against.
     */
    bool isReminderDue(const QDateTime &now = QDateTime::currentDateTime()) const;

    /**
     * @brief Serializes the note to JSON.
     */
    QJsonObject toJson() const;

    /**
     * @brief Restores a note from JSON.
     * @param object JSON object produced by toJson().
     */
    static Note fromJson(const QJsonObject &object);
};

/**
 * @brief Converts a note color to its stored integer value.
 */
int noteColorToInt(NoteColor color);

/**
 * @brief Converts a stored integer to a note color.
 */
NoteColor noteColorFromInt(int value);
