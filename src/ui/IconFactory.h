#pragma once

#include <QColor>
#include <QIcon>

/**
 * @brief Available line-icon shapes.
 */
enum class IconType {
    Grip,           ///< Six-dot drag handle.
    Plus,           ///< New note.
    Pin,            ///< Pin/always-on-top.
    Bell,           ///< Reminder.
    EyeOff,         ///< Hide note.
    CheckCircle,    ///< Archive/complete.
    Trash,          ///< Delete.
    ChevronDown,    ///< Drop-down indicator.
    Bold,           ///< Bold text.
    Italic,         ///< Italic text.
    Underline,      ///< Underline text.
    Strike,         ///< Strikethrough text.
    BulletList,     ///< Unordered list.
    NumberList,     ///< Ordered list.
    Todo,           ///< Todo checkbox.
    Code,           ///< Inline code.
    CodeBlock,      ///< Code block.
    TextColor,      ///< Highlight colour.
    TextInk,        ///< Text (foreground) colour.
    Palette,        ///< Appearance options.
    Link,           ///< Insert link.
    Image,          ///< Insert image.
    Undo,           ///< Undo.
    Redo,           ///< Redo.
    HorizontalRule, ///< Horizontal separator.
    ClearFormat,    ///< Clear formatting.
    Table,          ///< Insert table.
    AlignLeft,      ///< Left alignment.
    AlignCenter,    ///< Center alignment.
    AlignRight,     ///< Right alignment.
    More,           ///< Overflow menu.
    Restore,        ///< Restore from archive.
    Folder,         ///< Data folder.
    Close,          ///< Close popup.
    Settings,       ///< Settings.
    Archive,        ///< Archive.
    Check,          ///< Confirmation mark.
};

/**
 * @brief Paints QIcons for DNote's flat controls.
 */
namespace IconFactory {

/**
 * @brief Creates an icon of the requested shape and color.
 * @param type Icon shape.
 * @param color Stroke/fill color.
 * @param size Generated pixmap size in pixels.
 */
QIcon make(IconType type, const QColor &color, int size = 22);

} // namespace IconFactory
