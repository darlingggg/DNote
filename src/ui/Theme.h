#pragma once

#include "model/Note.h"

#include <QColor>
#include <QFont>
#include <QStringList>

/**
 * @brief Shared visual constants and colors for DNote.
 */
namespace Theme {

/**
 * @brief Per-note colors derived from a preset palette or a custom background.
 */
struct NotePalette {
    QColor paper;     ///< Card background.
    QColor topBar;    ///< Slightly shifted top-bar background.
    QColor ink;       ///< Primary text and icon color.
    QColor secondary; ///< Secondary text color.
    QColor muted;     ///< Placeholder and disabled text.
    QColor separator; ///< Separator line.
    QColor link;      ///< Hyperlink color.
    QColor selection; ///< Text selection background derived from paper and ink.
    QColor selectionText; ///< Selected text color kept high-contrast.
};

/**
 * @brief Returns the full palette for a note.
 * @param color Preset palette color.
 * @param customColor Optional #RRGGBB override; invalid values are ignored.
 */
NotePalette notePalette(NoteColor color, const QString &customColor = QString());

/**
 * @brief Returns whether a background needs light text.
 */
bool isDarkPaper(const QColor &paper);

constexpr int NoteDefaultWidth = 520;   ///< Default window width.
constexpr int NoteDefaultHeight = 420;  ///< Default window height.
constexpr int NoteMinWidth = 440;       ///< Minimum content width.
constexpr int NoteMinHeight = 380;      ///< Minimum content height.
constexpr int ShadowMargin = 14;        ///< Transparent shadow border.
constexpr int CornerRadius = 16;        ///< Card corner radius.
constexpr int TopBarHeight = 40;        ///< Note top bar height.
constexpr int ToolBarHeight = 50;       ///< Editor toolbar height.

/**
 * @brief Returns the note card background for a palette color.
 */
QColor noteBackground(NoteColor color);

// The small dock swatch is more saturated than the paper.
QColor dockColor(NoteColor color, const QString &customColor = QString());

/**
 * @brief Returns the primary text color.
 */
QColor textPrimary();

/**
 * @brief Returns the secondary text color.
 */
QColor textSecondary();

/**
 * @brief Returns the hyperlink color.
 */
QColor link();

/**
 * @brief Returns the window shadow color.
 */
QColor shadow();

/**
 * @brief Returns the highlight choices, the last one clearing the highlight.
 */
QList<QPair<QString, QColor>> highlightColors();

/**
 * @brief Registers the bundled JetBrains Mono faces with Qt.
 *
 * Safe to call repeatedly; must run after QApplication is created.
 * @return true when every bundled font face was registered.
 */
bool ensureFontsLoaded();

/**
 * @brief Returns the bundled primary font family name.
 */
QString defaultFontFamily();

/**
 * @brief Returns the default primary family followed by CJK fallbacks.
 */
QStringList defaultFontFamilies();

/**
 * @brief Returns the user-facing name of the built-in default font.
 */
QString builtinFontDisplayName();

/**
 * @brief Returns a primary family followed by the shared CJK fallbacks.
 * @param family Primary family; empty selects the built-in default.
 */
QStringList fontFamiliesFor(const QString &family);

/**
 * @brief Returns the fixed-pitch families used by inline code and code blocks.
 */
QStringList codeFontFamilies();

/**
 * @brief Returns the UI font at the requested point size.
 */
QFont uiFont(int pointSize = 11);

/**
 * @brief Returns the editor font at the requested point size.
 */
QFont editorFont(qreal pointSize = 11);

/**
 * @brief Returns a heading font for level 1-3.
 */
QFont titleFont(int level);

/**
 * @brief Returns the localized display name of a note color.
 */
QString colorName(NoteColor color);

} // namespace Theme
