#pragma once

#include "IconFactory.h"
#include "Theme.h"
#include "model/Note.h"

#include <QMap>
#include <QWidget>

class IconButton;
class QComboBox;
class QLabel;
class QMenu;
class QHBoxLayout;

/**
 * @brief Bottom formatting toolbar of a note.
 */
class EditorToolBar : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Formatting actions emitted by toolbar buttons.
     */
    enum class Action {
        Bold,             ///< Toggle bold.
        Italic,           ///< Toggle italic.
        Underline,        ///< Toggle underline.
        Strike,           ///< Toggle strikethrough.
        BulletList,       ///< Toggle unordered list.
        NumberList,       ///< Toggle ordered list.
        Todo,             ///< Toggle todo marker.
        InlineCode,       ///< Toggle inline code.
        CodeBlock,        ///< Toggle code block.
        Link,             ///< Insert link.
        Image,            ///< Insert image.
        Undo,             ///< Undo.
        Redo,             ///< Redo.
        HorizontalRule,   ///< Insert horizontal rule.
        ClearFormat,      ///< Clear formatting.
    };

    /**
     * @brief Builds the responsive formatting toolbar.
     */
    explicit EditorToolBar(QWidget *parent = nullptr);

    /**
     * @brief Updates the toolbar palette for a note.
     * @param color Preset palette color.
     * @param customColor Optional #RRGGBB background override.
     */
    void setNoteColor(NoteColor color, const QString &customColor = QString());

    /**
     * @brief Updates the right-side save status text.
     */
    void setSaveState(const QString &state);

    /**
     * @brief Selects a font size in the combo without emitting a change.
     */
    void setFontSize(int pointSize);

    /**
     * @brief Updates the selection-size combo from the editor cursor.
     */
    void setTextPointSize(int pointSize);

    /**
     * @brief Synchronizes checked states with the editor cursor.
     */
    void setFormatState(bool bold, bool italic, bool underline, bool strike,
                        bool bullet, bool number, bool todo, bool code);

    /**
     * @brief Synchronizes the paragraph style combo.
     */
    void setHeadingLevel(int level);

signals:
    /**
     * @brief Emitted when a formatting action is requested.
     */
    void actionTriggered(EditorToolBar::Action action);

    /**
     * @brief Emitted when the paragraph style combo changes.
     */
    void headingLevelChanged(int level);

    /**
     * @brief Emitted when a highlight color is chosen.
     */
    void highlightRequested(const QColor &color);

    /**
     * @brief Emitted when the font-size combo changes.
     */
    void selectionFontSizeChanged(int pointSize);

    /**
     * @brief Emitted when a text color is chosen; invalid means the default ink.
     */
    void textColorRequested(const QColor &color);

protected:
    /**
     * @brief Draws the top separator line.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Recomputes which optional buttons are visible.
     */
    void resizeEvent(QResizeEvent *event) override;

private:
    /**
     * @brief Creates the toolbar widgets and layout.
     */
    void buildUi();

    /**
     * @brief Adds one icon button.
     */
    IconButton *addButton(IconType type, const QString &tooltip, Action action, bool checkable = false);

    /**
     * @brief Adds a vertical separator.
     */
    void addSeparator();

    /**
     * @brief Shows/hides buttons based on available width.
     */
    void updateResponsiveLayout();

    /**
     * @brief Builds the overflow menu.
     */
    void addMoreMenu();

    /**
     * @brief Builds the highlight colour menu.
     */
    QMenu *buildHighlightMenu();

    /**
     * @brief Builds the text (foreground) colour menu.
     */
    QMenu *buildTextColorMenu();

    QHBoxLayout *m_layout = nullptr;
    QComboBox *m_styleCombo = nullptr;
    QComboBox *m_fontCombo = nullptr;
    QLabel *m_status = nullptr;
    IconButton *m_more = nullptr;
    IconButton *m_highlight = nullptr;
    IconButton *m_textColor = nullptr;
    QMap<Action, IconButton *> m_buttons;
    QList<QWidget *> m_primaryWidgets;
    QList<QWidget *> m_compactWidgets;
    NoteColor m_color = NoteColor::Yellow;
    Theme::NotePalette m_palette = Theme::notePalette(NoteColor::Yellow);
    int m_notePointSize = 13;
};
