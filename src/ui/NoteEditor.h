#pragma once

#include "Theme.h"
#include "model/Note.h"

#include <QImage>
#include <QTextCursor>
#include <QTextEdit>

#include <functional>

class QEvent;
class QLabel;
class QLineEdit;
class QResizeEvent;
class SlashMenu;
class QTextTable;
class QPainter;

/**
 * @brief Rich-text note editor with slash commands, Markdown shortcuts and block styles.
 */
class NoteEditor : public QTextEdit
{
    Q_OBJECT
public:
    /**
     * @brief Creates an empty editor.
     */
    explicit NoteEditor(QWidget *parent = nullptr);

    /**
     * @brief Updates selection colors for the note palette.
     * @param color Preset palette color.
     * @param customColor Optional #RRGGBB background override.
     */
    void setNoteColor(NoteColor color, const QString &customColor = QString());

    /**
     * @brief Applies the note's font family to the document.
     * @param family Font family, empty for the default font.
     */
    void setNoteFontFamily(const QString &family);

    /**
     * @brief Applies the application-wide default body font.
     * @param family Font family, empty for the default font.
     */
    void setDefaultFontFamily(const QString &family);

    /**
     * @brief Applies an alignment to every paragraph in the selection.
     * @param alignment Left, center or right alignment.
     */
    void setTextAlignment(Qt::Alignment alignment);

    /**
     * @brief Returns the alignment of the current paragraph.
     */
    Qt::Alignment textAlignment() const;

    /**
     * @brief Inserts a table at the cursor.
     * @param rows Initial row count.
     * @param columns Initial column count.
     */
    void insertTable(int rows, int columns);

    /**
     * @brief Inserts one row below the current table cell.
     */
    void addTableRowAfter();

    /**
     * @brief Inserts one column right of the current table cell.
     */
    void addTableColumnAfter();

    /**
     * @brief Toggles the header row of the current table.
     */
    void toggleTableHeaderRow();

    /**
     * @brief Deletes the current table row, keeping at least one row.
     */
    void deleteTableRow();

    /**
     * @brief Deletes the current table column, keeping at least one column.
     */
    void deleteTableColumn();

    /**
     * @brief Removes the current table from the document.
     */
    void deleteTable();

    /**
     * @brief Returns whether the cursor is inside a table.
     */
    bool inTable() const;

    /**
     * @brief Replaces the document with saved HTML.
     */
    void loadHtml(const QString &html);

    /**
     * @brief Replaces the document with plain text and applies block line heights.
     */
    void setPlainText(const QString &text);

    /**
     * @brief Serializes the document back to HTML.
     */
    QString noteHtml() const;

    /**
     * @brief Serializes the document to Markdown text for the clipboard.
     */
    QString noteMarkdown() const;

    /**
     * @brief Replaces the current selection with Markdown converted to rich text.
     */
    void replaceSelectionWithMarkdown(const QString &markdown);

    /**
     * @brief Replaces the whole document with Markdown converted to rich text.
     */
    void loadMarkdown(const QString &markdown);

    /**
     * @brief Shows/hides scrollbars for focus mode.
     */
    void setChromeVisible(bool visible);

    /**
     * @brief Switches between read-only view and editable mode.
     */
    void setEditing(bool editing);

    /**
     * @brief Shows the find bar and moves keyboard focus to its query field.
     */
    void showFindBar();

    /**
     * @brief Applies a base font size to body paragraphs.
     */
    void setBaseFontPointSize(int pointSize);

    /**
     * @brief Replaces the last image selected through the context menu.
     */
    void replaceImagePath(const QString &path);

    /**
     * @brief Applies a paragraph style (0 = body, 1-3 = headings).
     */
    void setHeadingLevel(int level);

    /**
     * @brief Toggles bold on the current selection.
     */
    void toggleBold();

    /**
     * @brief Toggles italic on the current selection.
     */
    void toggleItalic();

    /**
     * @brief Toggles underline on the current selection.
     */
    void toggleUnderline();

    /**
     * @brief Toggles strikethrough on the current selection.
     */
    void toggleStrike();

    /**
     * @brief Toggles an unordered list.
     */
    void toggleBulletList();

    /**
     * @brief Toggles an ordered list.
     */
    void toggleNumberList();

    /**
     * @brief Toggles a todo marker on the current paragraph.
     */
    void toggleTodo();

    /**
     * @brief Toggles inline-code formatting.
     */
    void toggleInlineCode();

    /**
     * @brief Toggles a code-block background on the current paragraph.
     */
    void toggleCodeBlock();

    /**
     * @brief Toggles a quote block on the current paragraph.
     */
    void toggleQuote();

    /**
     * @brief Prompts for a URL and applies a link.
     */
    void insertLink();

    /**
     * @brief Inserts a local image scaled to the editor width.
     */
    void insertImagePath(const QString &path);

    /**
     * @brief Inserts a horizontal rule paragraph.
     */
    void insertHorizontalRule();

    /**
     * @brief Clears character and block formatting at the cursor.
     */
    void clearFormatting();

    /**
     * @brief Applies a highlight background color.
     */
    void setHighlight(const QColor &color);

    /**
     * @brief Returns whether the cursor is bold.
     */
    bool bold() const;

    /**
     * @brief Returns whether the cursor is italic.
     */
    bool italic() const;

    /**
     * @brief Returns whether the cursor is underlined.
     */
    bool underline() const;

    /**
     * @brief Returns whether the cursor is struck through.
     */
    bool strike() const;

    /**
     * @brief Returns whether the cursor is inside a list.
     */
    bool inList() const;

    /**
     * @brief Returns whether the cursor is on a todo paragraph.
     */
    bool inTodo() const;

    /**
     * @brief Returns whether the cursor is on a code block.
     */
    bool inCodeBlock() const;

    /**
     * @brief Returns whether the cursor is on a quote block.
     */
    bool inQuote() const;

    /**
     * @brief Returns whether the command palette is currently shown.
     */
    bool isSlashMenuVisible() const;

    /**
     * @brief Opens the command palette without typing a "/" prefix.
     */
    void openInsertMenu();

    /**
     * @brief Returns whether the placeholder would be painted right now.
     *
     * The placeholder only belongs on an empty plain paragraph: after a
     * Markdown prefix turns the line into a list, quote or code block, the
     * line is empty but no longer a place for the hint.
     */
    bool showsPlaceholder() const;

    /**
     * @brief Returns how many commands the palette currently lists.
     */
    int slashMenuRowCount() const;

    /**
     * @brief Returns the nesting level of a block (0 for a top-level item).
     */
    int todoLevel(const QTextBlock &block) const;

    /**
     * @brief Returns whether a block has at least one more deeply nested block.
     */
    bool hasTodoChildren(const QTextBlock &block) const;

    /**
     * @brief Returns whether the children of a block are hidden.
     */
    bool isTodoCollapsed(const QTextBlock &block) const;

    /**
     * @brief Returns the ordinals of the collapsed todo items.
     *
     * Ordinals count todo items only, so ordinary paragraphs inserted between
     * them do not shift the stored keys.
     */
    QStringList collapsedTodoIndexes() const;

    /**
     * @brief Restores collapsed todo items from stored ordinals.
     *
     * Ordinals are validated against the current todo items, so a deleted or
     * non-todo ordinal is ignored. Inserting a new item above a folded one
     * shifts its ordinal; the next save writes the corrected value.
     */
    void applyCollapsedTodos(const QStringList &indexes);

    /**
     * @brief Applies a foreground color to the selection or future typing.
     * @param color Text color; an invalid color restores the note ink.
     */
    void setTextColor(const QColor &color);

    /**
     * @brief Applies a point size to the selection or future typing.
     * @param pointSize 0 restores the note body size.
     */
    void setSelectionFontPointSize(int pointSize);

    /**
     * @brief Returns the explicit point size at the cursor, or 0 for body text.
     */
    qreal currentTextPointSize() const;

    /**
     * @brief Returns the current heading level (0 for body).
     */
    int headingLevel() const;

    /**
     * @brief Marks loaded content as using the pre-Yuque layout for migration.
     */
    void setLegacyLayout(bool legacy);

    /**
     * @brief Returns the current QTextList style, or 0 when not in a list.
     */
    int listStyle() const;

signals:
    /**
     * @brief Emitted after the document changes.
     */
    void contentChanged();

    /**
     * @brief Emitted when the cursor char format changes.
     */
    void formatStateChanged();

    /**
     * @brief Requests copying an image file into managed storage.
     */
    void imageFileRequested(const QString &path);

    /**
     * @brief Requests saving a pasted image into managed storage.
     */
    void imagePasted(const QImage &image);

    /**
     * @brief Requests replacing the selected image.
     */
    void imageReplaceRequested();

    /**
     * @brief Requests opening the image file chooser.
     */
    void imageInsertRequested();

    /**
     * @brief Emitted when the user clicks a read-only note to edit it.
     */
    void editRequested();

    /**
     * @brief Emitted when Esc leaves edit mode.
     */
    void editFinished();

protected:
    /**
     * @brief Handles slash commands, Markdown shortcuts, Tab indentation and Esc.
     */
    void keyPressEvent(QKeyEvent *event) override;

    /**
     * @brief Normalizes layout when IME input replaces a structured block.
     */
    void inputMethodEvent(QInputMethodEvent *event) override;

    /**
     * @brief Enters edit mode, toggles todos or opens links from view mode.
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief Resizes the selected image while a right-edge handle is dragged.
     */
    void mouseMoveEvent(QMouseEvent *event) override;

    /**
     * @brief Ends an image resize.
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

    /**
     * @brief Shows image width/replace/delete actions.
     */
    void contextMenuEvent(QContextMenuEvent *event) override;

    /**
     * @brief Paints inline-code pill backgrounds before the text is drawn.
     */
    void paintInlineCodePills(QPainter &painter) const;

    /**
     * @brief Paints code-block cards, borders and line numbers behind the text.
     */
    void paintCodeBlockCards(QPainter &painter) const;

    /**
     * @brief Paints quote bars and full-width horizontal rules.
     */
    void paintQuoteBarsAndRules(QPainter &painter) const;

    /**
     * @brief Paints todo checkboxes and fold indicators.
     */
    void paintTodoCheckboxes(QPainter &painter) const;

    /**
     * @brief Draws the quote bar over the document.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Routes keys and focus changes for the floating find bar.
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

    /**
     * @brief Closes the command palette when the editor loses focus.
     */
    void focusOutEvent(QFocusEvent *event) override;

    /**
     * @brief Closes the command palette when the editor is hidden.
     */
    void hideEvent(QHideEvent *event) override;

    /**
     * @brief Routes pasted images and image files to the controller.
     */
    void insertFromMimeData(const QMimeData *source) override;
    QMimeData *createMimeDataFromSelection() const override;

    /**
     * @brief Accepts image and URL drops.
     */
    bool canInsertFromMimeData(const QMimeData *source) const override;

private:
    /**
     * @brief Applies heading fonts to one block.
     */
    void applyParagraphFont(int level, const QTextBlock &block);

    /**
     * @brief Returns the note font family or the application default.
     */
    QString effectiveFontFamily() const;

    /**
     * @brief Applies the effective font family to the document.
     */
    void applyFontFamily();

    /**
     * @brief Returns the effective body family, falling back to the default font.
     */
    QString bodyFontFamily() const;

    /**
     * @brief Converts one block's inline formatting to Markdown.
     * @param block Block to convert.
     * @param skipChars Leading characters to omit, such as todo checkboxes.
     * @param suppressBold Omit bold markers inherited from a heading style.
     */
    QString markdownInline(const QTextBlock &block, int skipChars = 0,
                           bool suppressBold = false) const;

    /**
     * @brief Converts one table frame to a Markdown pipe table.
     */
    QString markdownTable(const QTextTable *table) const;

    /**
     * @brief Returns the complete body family list including CJK fallbacks.
     */
    QStringList bodyFontFamilies() const;

    /**
     * @brief Normalizes line heights and vertical block spacing for every block.
     *
     * Callers must disable undo and block signals when this runs outside an
     * edit block (for example while loading saved HTML).
     */
    void normalizeBlockLayout();

    /**
     * @brief Reserves hidden scrollbar width so hiding chrome does not reflow text.
     */
    void updateChromeScrollbarMargin();

    struct AnchorEditSnapshot
    {
        int start = 0;
        int end = 0;
        QString href;
        bool autoUrl = false;
    };

    /**
     * @brief Captures anchor runs touched by an edit before the document changes.
     */
    QList<AnchorEditSnapshot> collectAnchorEditSnapshots(int editStart, int editEnd,
                                                         bool collapsedInsertion,
                                                         int insertPosition) const;

    /**
     * @brief Updates URL anchors or preserves custom label anchors after an edit.
     */
    void synchronizeAnchorsAfterEdit(const QList<AnchorEditSnapshot> &snapshots,
                                     int editStart, int editEnd, int oldCharCount);

    /**
     * @brief Updates one edited auto-URL anchor range and clears stray tail chars.
     */
    void synchronizeAutoUrlAnchor(int mappedStart, int mappedEnd,
                                  const QList<QPair<int, int>> &protectedRanges);

    /**
     * @brief Migrates legacy quote, todo and font sizes to the current layout.
     */
    void migrateLegacyLayout();

    /**
     * @brief Remembers table-cell block positions while a frame edit is open.
     */
    void rememberTableBlocks(QTextTable *table);

    /**
     * @brief Applies the current layout line height to a block format.
     */
    bool applyLineHeight(QTextBlockFormat &format) const;

    /**
     * @brief Runs a full-document replacement without undo history and normalizes heights.
     */
    void runCleanDocumentTransaction(const std::function<void()> &edit);

    /**
     * @brief Refreshes table borders/cell padding and code markers after a palette change.
     */
    void refreshTablePalette();

    /**
     * @brief Creates the find bar on first use.
     */
    void ensureFindBar();

    /**
     * @brief Refreshes the find bar colors for the current note palette.
     */
    void updateFindBarStyle();

    /**
     * @brief Positions the find bar at the top-right of the viewport.
     */
    void positionFindBar();

    /**
     * @brief Hides the find bar and clears match highlights.
     */
    void closeFind(bool restoreFocus);

    /**
     * @brief Recomputes all visible-block matches for the current query.
     */
    void updateFindMatches();

    /**
     * @brief Paints every match yellow and the current match a deeper yellow.
     */
    void applyFindHighlights();

    /**
     * @brief Updates the "current/total" find count label.
     */
    void updateFindCount();

    /**
     * @brief Moves the current match forward or backward with wrapping.
     */
    void jumpFindMatch(int delta);

    /**
     * @brief Scrolls the current match into view without changing content.
     */
    void focusFindMatch();

    /**
     * @brief Creates the command palette on first use and wires its signals.
     */
    void ensureSlashMenu();

    /**
     * @brief Rebuilds palette rows from a filter string.
     */
    void rebuildSlashMatches(const QString &filter);

    /**
     * @brief Converts a URL immediately before the cursor into a link.
     */
    bool tryAutoLinkBeforeCursor();

    /**
     * @brief Inserts a pasted single-link token as a clickable anchor.
     * @param label Visible link text.
     * @param href Validated href including scheme.
     */
    void insertPastedLink(const QString &label, const QString &href);

    /**
     * @brief Clears anchor state from the current input format.
     */
    void resetLinkCharFormat();

    /**
     * @brief Returns whether the collapsed cursor sits just after an anchor.
     */
    bool atLinkEndBoundary() const;

    /**
     * @brief Makes the next input plain when the cursor is just after a link.
     */
    void preparePlainInputAfterLink();

    /**
     * @brief Returns whether a space is needed before the next typed code point.
     */
    bool shouldInsertCjkLatinSpace(char32_t next) const;

    /**
     * @brief Ensures inline code runs have protected spaces before and after.
     */
    void normalizeInlineCodeSpaces();

    /**
     * @brief Returns whether a position is a forced inline-code separator space.
     */
    bool isProtectedInlineCodeSpaceAt(int position) const;

    /**
     * @brief Returns whether a position is an auto-inserted separator space.
     */
    bool isAutoInlineCodeSeparatorAt(int position) const;

    /**
     * @brief Clears the separator marker from the current typing format.
     */
    void clearInlineCodeSeparatorFormat();

    /**
     * @brief Inserts text with bare safe links converted to anchors.
     */
    void insertTextWithLinks(QTextCursor &cursor, const QString &text,
                             const QTextCharFormat &base);

    /**
     * @brief Inserts consecutive Markdown table lines at the cursor.
     * @param lines All pasted lines.
     * @param index Index of the header line; updated past the table.
     * @param cursor Insertion cursor.
     * @return true when a table was inserted.
     */
    bool insertMarkdownTable(const QStringList &lines, int &index, QTextCursor &cursor);

    /**
     * @brief Opens the link under a position when its scheme is allowed.
     * @return true when a link was opened.
     */
    bool openAnchorAt(const QPoint &position);

    /**
     * @brief Returns a cursor on the image under a position, or a null cursor.
     */
    QTextCursor imageCursorAt(const QPoint &position);

    /**
     * @brief Returns the viewport rectangle of the image a cursor points at.
     */
    QRect imageRectAt(const QTextCursor &imageCursor) const;

    /**
     * @brief Returns whether the bottom-right resize handle is at a position.
     */
    bool imageResizeHandleAt(const QPoint &position) const;

    /**
     * @brief Starts a bottom-right resize drag at a position.
     * @return true when the position hits the resize handle.
     */
    bool beginImageResize(const QPoint &position);

    /**
     * @brief Returns whether the image owns its paragraph.
     */
    bool imageIsBlockLevel(const QTextCursor &imageCursor) const;

    /**
     * @brief Applies a new size to the selected image.
     */
    void applyImageSize(qreal width, qreal height);

    /**
     * @brief Drops the image selection and any running resize.
     */
    void clearImageSelection();

    /**
     * @brief Remaps default, quote and link colors after a palette change.
     */
    void applyInkColor(const Theme::NotePalette &oldPalette, const Theme::NotePalette &newPalette);

    /**
     * @brief Applies or removes the code-block paragraph style.
     */
    void applyCodeBlockFormat();

    /**
     * @brief Creates/removes a QTextList of the given style.
     */
    void toggleList(int style);

    /**
     * @brief Applies inline Markdown markers after typing.
     */
    bool tryInlineMarkdownAfterTyping(const QString &marker, const std::function<void()> &apply);

    /**
     * @brief Toggles the checkbox of one todo paragraph.
     */
    void toggleTodoAtBlock(const QTextBlock &block);

    /**
     * @brief Returns whether a block starts with a todo checkbox.
     */
    bool isTodoBlock(const QTextBlock &block) const;

    /**
     * @brief Shifts a list item and its nested children by indentation levels.
     */
    void shiftListLevel(const QTextBlock &block, int delta);

    /**
     * @brief Shifts a block and its descendants by a number of levels.
     */
    void shiftTodoLevel(const QTextBlock &block, int delta);

    /**
     * @brief Marks a block as collapsed or expanded.
     */
    void setTodoCollapsed(const QTextBlock &block, bool collapsed);

    /**
     * @brief Hides the descendants of every collapsed todo item.
     */
    void applyTodoVisibility();

    /**
     * @brief Moves the cursor to a visible block after navigation enters folded text.
     * @param forward True for forward navigation (Right/Down/PageDown/End),
     *        false for backward navigation (Left/Up/PageUp/Home).
     */
    void moveAcrossHiddenBlocks(bool forward);

    /**
     * @brief Returns the clickable area of a todo item's fold triangle.
     */
    QRect todoToggleRect(const QTextBlock &block) const;

    /**
     * @brief Resizes the selected image to a width percentage.
     */
    void setImageWidth(int percent);

    /**
     * @brief Applies or removes the quote paragraph style.
     */
    void applyQuoteFormat(bool on);

    /**
     * @brief Returns whether a block carries the quote style.
     */
    bool isQuoteBlock(const QTextBlock &block) const;

    /**
     * @brief Resets the current paragraph to plain body text.
     */
    void convertBlockToBody();

    /**
     * @brief Shows the highlight colour chooser at the cursor.
     */
    void showHighlightMenu();

    /**
     * @brief Opens the command palette at the cursor.
     */
    void openSlashMenu();

    /**
     * @brief Places the palette next to the cursor inside the viewport.
     */
    void repositionSlashMenu();

    /**
     * @brief Clears leftover indentation from an emptied plain paragraph.
     *
     * Deleting the text of an indented paragraph leaves the margin behind,
     * which pushes the cursor away from the start of the note.
     */
    void normalizeEmptyDocument();

    /**
     * @brief Inserts plain text, converting Markdown blocks and inline marks.
     */
    void insertMarkdownText(const QString &text);

    /**
     * @brief Inserts one line's text, applying inline Markdown marks.
     */
    void insertMarkdownInline(QTextCursor &cursor, const QString &text,
                              const QTextCharFormat &base);

    /**
     * @brief Rebuilds the palette rows from the text typed after "/".
     */
    void updateSlashFilter();

    /**
     * @brief Hides the command palette and clears its state.
     */
    void closeSlashMenu();

    /**
     * @brief Handles the keys that drive an open command palette.
     * @return true when the key was consumed by the palette.
     */
    bool handleSlashKey(QKeyEvent *event);

    /**
     * @brief Removes the typed command and applies the chosen one.
     */
    void applySlashCommand(int row);

    NoteColor m_color = NoteColor::Yellow;
    Theme::NotePalette m_palette = Theme::notePalette(NoteColor::Yellow);
    QString m_fontFamily;
    QString m_defaultFontFamily;
    QString m_appliedFontFamily;
    bool m_codeBlockMode = false;
    int m_baseFontPointSize = 11;
    bool m_legacyLayout = false;
    bool m_normalizingLayout = false;
    bool m_syncingAnchors = false;
    QString m_anchorEditHref;
    bool m_anchorEditAutoUrl = false;
    QList<QTextTable *> m_pendingTables;
    QTextCursor m_imageCursor;
    QTextCursor m_selectedImage;
    bool m_imageResizing = false;
    bool m_resizeEditStarted = false;
    bool m_applyingTodoVisibility = false;
    bool m_chromeVisible = true;
    int m_reservedScrollbarWidth = 0;
    QPoint m_resizeOrigin;
    qreal m_resizeStartWidth = 0;
    qreal m_resizeStartLeft = 0;
    qreal m_resizeStartTop = 0;
    qreal m_resizeAspect = 1;
    SlashMenu *m_slashMenu = nullptr;
    int m_slashStart = -1;
    bool m_slashManual = false;
    QList<int> m_slashMatches;
    struct FindMatch {
        int start = 0;
        int end = 0;
    };
    QList<FindMatch> m_findMatches;
    int m_findCurrent = -1;
    QWidget *m_findBar = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QLabel *m_findCount = nullptr;
    QString m_placeholder;
};
