#include <QtTest>

#include "NoteEditor.h"
#include "SlashMenu.h"

#include <QClipboard>
#include <QImage>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextTable>

namespace {

// QTest::keyClicks only accepts ASCII, so CJK filter text needs raw key events.
void typeText(QWidget *widget, const QString &text)
{
    for (const QChar &character : text) {
        QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(character));
        QApplication::sendEvent(widget, &press);
        QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(character));
        QApplication::sendEvent(widget, &release);
    }
}

} // namespace

class TestNoteEditor : public QObject
{
    Q_OBJECT
private slots:
    void loadAndRoundTrip()
    {
        NoteEditor editor;
        editor.loadHtml(QStringLiteral("<p>你好 DNote</p>"));
        QCOMPARE(editor.toPlainText().trimmed(), QStringLiteral("你好 DNote"));
        QVERIFY(editor.noteHtml().contains(QStringLiteral("你好 DNote")));
    }

    void formatting()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("hello"));
        editor.selectAll();
        editor.toggleBold();
        QVERIFY(editor.bold());
        const QString html = editor.noteHtml();
        QVERIFY(html.contains(QStringLiteral("font-weight:700"))
                || html.contains(QStringLiteral("font-weight:bold")));

        editor.setHeadingLevel(1);
        QCOMPARE(editor.headingLevel(), 1);
        editor.setHeadingLevel(0);
        QCOMPARE(editor.headingLevel(), 0);
    }

    void todoBlock()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("task"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::StartOfBlock);
        editor.setTextCursor(cursor);
        editor.toggleTodo();
        QVERIFY(editor.toPlainText().startsWith(QStringLiteral("☐ ")));
        QVERIFY(editor.inTodo());
    }

    void editingAndFontSize()
    {
        NoteEditor editor;
        editor.loadHtml(QStringLiteral("<p>hello</p>"));
        editor.setEditing(false);
        QVERIFY(editor.isReadOnly());
        editor.setEditing(true);
        QVERIFY(!editor.isReadOnly());
    }

    // The paragraph loop must reach ordinary text; a null background brush
    // reports an opaque black colour, so an alpha test alone would skip
    // every block and leave the size unchanged.
    void fontSizeAppliesToExistingParagraphs()
    {
        NoteEditor editor;
        editor.loadHtml(QStringLiteral("<p>hello</p>"));
        editor.setBaseFontPointSize(18);
        QTextCursor cursor(editor.document()->firstBlock());
        cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(cursor.charFormat().fontPointSize(), 18.0);
    }

    void nestedTodoIndent()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("task"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::StartOfBlock);
        editor.setTextCursor(cursor);
        editor.toggleTodo();
        QTest::keyClick(&editor, Qt::Key_Tab);
        QVERIFY(editor.textCursor().blockFormat().leftMargin() >= 24);
        QTest::keyClick(&editor, Qt::Key_Backtab);
        QVERIFY(editor.textCursor().blockFormat().leftMargin() < 24);
    }

    void selectionTextColorAppliesAndClears()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("abc"));
        QTextCursor selection(editor.document());
        selection.setPosition(1);
        selection.setPosition(2, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        editor.setTextColor(QColor(QStringLiteral("#A3273A")));

        QTextCursor probe(editor.document());
        probe.setPosition(2); // charFormat reads 'b'
        QCOMPARE(probe.charFormat().foreground().color(), QColor(QStringLiteral("#A3273A")));

        editor.setTextColor(QColor());
        probe.setPosition(2);
        QCOMPARE(probe.charFormat().foreground().color(),
                 Theme::notePalette(NoteColor::Yellow).ink);
    }

    void selectionFontSizeAppliesAndClears()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("abc"));
        QTextCursor selection(editor.document());
        selection.setPosition(1);
        selection.setPosition(2, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        editor.setSelectionFontPointSize(20);

        QTextCursor probe(editor.document());
        probe.setPosition(2);
        QCOMPARE(qRound(probe.charFormat().fontPointSize()), 20);
        QCOMPARE(qRound(editor.currentTextPointSize()), 20);

        editor.setSelectionFontPointSize(0); // back to body size
        probe.setPosition(2);
        QCOMPARE(qRound(probe.charFormat().fontPointSize()), 13);
        QCOMPARE(qRound(editor.currentTextPointSize()), 13);
    }

    void textColorAndSizeSurviveHtmlRoundTrip()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("abc"));
        QTextCursor selection(editor.document());
        selection.setPosition(1);
        selection.setPosition(2, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        editor.setTextColor(QColor(QStringLiteral("#1657AD")));
        editor.setSelectionFontPointSize(24);

        NoteEditor restored;
        restored.loadHtml(editor.noteHtml());
        QTextCursor probe(restored.document());
        // Account for the paragraph position being stable after a round trip.
        const int position = restored.toPlainText().indexOf(QStringLiteral("abc")) + 2;
        probe.setPosition(position);
        QCOMPARE(probe.charFormat().foreground().color(), QColor(QStringLiteral("#1657AD")));
        QCOMPARE(qRound(probe.charFormat().fontPointSize()), 24);
    }

    void darkCustomColorRecolorsQuoteText()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("quoted"));
        editor.toggleQuote();
        editor.setNoteColor(NoteColor::Yellow, QStringLiteral("#202126"));

        const Theme::NotePalette palette = Theme::notePalette(NoteColor::Yellow, QStringLiteral("#202126"));
        QTextCursor probe(editor.document());
        probe.setPosition(1);
        QCOMPARE(probe.charFormat().foreground().color(), palette.secondary);
    }

    void baseSizeChangePreservesSelectionSize()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("abc"));
        QTextCursor selection(editor.document());
        selection.setPosition(1);
        selection.setPosition(2, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        editor.setSelectionFontPointSize(24);

        editor.setBaseFontPointSize(16); // simulates a note-wide size/font change

        QTextCursor probe(editor.document());
        probe.setPosition(2);
        QCOMPARE(qRound(probe.charFormat().fontPointSize()), 24);
        probe.setPosition(1);
        QCOMPARE(qRound(probe.charFormat().fontPointSize()), 16);
    }

    // A custom background must flip the ink so dark colors stay readable.
    void customPaletteUsesContrastingInk()
    {
        const Theme::NotePalette preset = Theme::notePalette(NoteColor::Yellow);
        QCOMPARE(preset.paper, QColor(QStringLiteral("#FFF3C4")));
        QCOMPARE(preset.ink, QColor(QStringLiteral("#2B2B2B")));

        const Theme::NotePalette dark = Theme::notePalette(NoteColor::Yellow, QStringLiteral("#202126"));
        QVERIFY(Theme::isDarkPaper(dark.paper));
        QVERIFY(dark.ink.lightness() > 128);
        QCOMPARE(dark.paper, QColor(QStringLiteral("#202126")));

        // An invalid override is ignored instead of producing a broken palette.
        QCOMPARE(Theme::notePalette(NoteColor::Pink, QStringLiteral("bad")).paper,
                 Theme::notePalette(NoteColor::Pink).paper);
    }

    void noteFontFamilySurvivesBaseSizeChange()
    {
        NoteEditor editor;
        editor.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));

        // Changing the note-wide size must not drop the chosen family.
        editor.setBaseFontPointSize(16);
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
    }

    void darkCustomColorRecolorsTextAndLinks()
    {
        NoteEditor editor;
        editor.loadHtml(QStringLiteral(
            "<p>plain <a href=\"https://example.com\">link</a></p>"));
        editor.setNoteColor(NoteColor::Yellow, QStringLiteral("#202126"));

        const Theme::NotePalette palette = Theme::notePalette(NoteColor::Yellow, QStringLiteral("#202126"));
        QTextCursor plain(editor.document());
        plain.setPosition(1);
        QCOMPARE(plain.charFormat().foreground().color(), palette.ink);

        const int linkPosition = editor.toPlainText().indexOf(QStringLiteral("link"));
        QVERIFY(linkPosition >= 0);
        QTextCursor link(editor.document());
        link.setPosition(linkPosition + 1); // charFormat reads the char before the cursor
        QVERIFY(link.charFormat().isAnchor());
        QCOMPARE(link.charFormat().foreground().color(), palette.link);
    }

    // The toolbar button must be able to turn a code block on, not only off.
    void codeBlockCanBeEnabled()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("code"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::StartOfBlock);
        editor.setTextCursor(cursor);
        QVERIFY(!editor.inCodeBlock());
        editor.toggleCodeBlock();
        QVERIFY(editor.inCodeBlock());
        const QBrush background = editor.textCursor().blockFormat().background();
        QVERIFY(background.style() != Qt::NoBrush);
        QVERIFY(background.color().alpha() > 0);
    }

    void codeBlockDoesNotContinueAfterEnter()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("code"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::StartOfBlock);
        editor.setTextCursor(cursor);
        editor.toggleCodeBlock();
        QVERIFY(editor.inCodeBlock());
        QTest::keyClick(&editor, Qt::Key_Return);
        const QBrush background = editor.textCursor().blockFormat().background();
        QCOMPARE(background.color().alpha(), 0);
    }

    // Toggling the checkbox must not grow the paragraph by one space per click.
    void todoCheckboxKeepsTextLength()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.loadHtml(QStringLiteral("<p>☐ task</p>"));
        editor.setEditing(false);
        const QString original = editor.document()->firstBlock().text();
        const int before = original.size();
        for (int i = 0; i < 3; ++i) {
            const QTextCursor cursor(editor.document()->firstBlock());
            const QRect rect = editor.cursorRect(cursor);
            const QPointF position(rect.left() + 2, rect.center().y());
            QMouseEvent press(QEvent::MouseButtonPress, position, position,
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            // QAbstractScrollArea forwards mouse events to its viewport, so the
            // event has to be sent there for the editor to receive it.
            QApplication::sendEvent(editor.viewport(), &press);
        }
        const QString text = editor.document()->firstBlock().text();
        // The clicks must really reach the checkbox, otherwise the length
        // assertion below would pass without testing anything.
        QVERIFY2(text != original, qPrintable(text));
        QCOMPARE(text.size(), before);
        QVERIFY(text.startsWith(QStringLiteral("☑")) || text.startsWith(QStringLiteral("☐")));
    }

    // View mode must not change the document, not even through shortcuts.
    void viewModeIgnoresEditingKeys()
    {
        NoteEditor editor;
        editor.loadHtml(QStringLiteral("<p>hello</p>"));
        editor.setEditing(false);
        const QString before = editor.toPlainText();
        QTest::keyClick(&editor, Qt::Key_Return);
        QTest::keyClick(&editor, Qt::Key_B, Qt::ControlModifier);
        QCOMPARE(editor.toPlainText(), before);
        QVERIFY(!editor.bold());
    }

    // Inline code must still apply when the paragraph already carries an
    // explicit font family, for example after "clear formatting".
    void inlineCodeAppliesAfterClearFormatting()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("code"));
        editor.selectAll();
        editor.clearFormatting();
        editor.selectAll();
        editor.toggleInlineCode();
        const QStringList families = editor.currentCharFormat().fontFamilies().toStringList();
        QVERIFY(!families.isEmpty());
        QVERIFY(families.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    }

    // "/1" + Enter must turn the paragraph into a heading and eat the command.
    void slashCommandAppliesHeadingOnEnter()
    {
        NoteEditor editor;
        editor.setPlainText(QString());
        QTest::keyClick(&editor, Qt::Key_Slash);
        QTest::keyClick(&editor, Qt::Key_1);
        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.headingLevel(), 1);
        QCOMPARE(editor.toPlainText(), QString());
    }

    // The palette must stay visible and must not take focus away from the
    // editor, otherwise the filter can no longer be typed.
    void slashMenuStaysVisibleWhileFiltering()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setFocus();
        QTest::keyClick(&editor, Qt::Key_Slash);
        QVERIFY(editor.isSlashMenuVisible());
        QTest::keyClick(&editor, Qt::Key_1);
        QVERIFY(editor.isSlashMenuVisible());
        QTest::keyClick(&editor, Qt::Key_Return);
        QVERIFY(!editor.isSlashMenuVisible());
        QCOMPARE(editor.headingLevel(), 1);
    }

    // A top-level palette steals focus from the editor, which then closes the
    // palette and leaves the user unable to type. It must stay a child widget
    // of the viewport.
    void slashMenuLivesInsideViewport()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        QTest::keyClick(&editor, Qt::Key_Slash);
        const QList<SlashMenu *> menus = editor.viewport()->findChildren<SlashMenu *>();
        QCOMPARE(menus.size(), 1);
        QVERIFY(!menus.first()->isWindow());
        QVERIFY(menus.first()->isVisible());
    }

    // A title prefix wins over a substring, so "代码" lists only 代码块 and not
    // 行内代码 as well.
    void slashFilterPrefersTitlePrefix()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        QTest::keyClick(&editor, Qt::Key_Slash);
        QCOMPARE(editor.slashMenuRowCount(), 16);
        typeText(&editor, QStringLiteral("代码"));
        QCOMPARE(editor.slashMenuRowCount(), 1);
        QTest::keyClick(&editor, Qt::Key_Return);
        QVERIFY(editor.inCodeBlock());
    }

    // A slash inside a URL must not open the palette.
    void slashNotTriggeredInsideUrl()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("https:"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Slash);
        QVERIFY(!editor.isSlashMenuVisible());
    }

    void viewModeIgnoresSlash()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("text"));
        editor.setEditing(false);
        const QString before = editor.toPlainText();
        QTest::keyClick(&editor, Qt::Key_Slash);
        QVERIFY(!editor.isSlashMenuVisible());
        QCOMPARE(editor.toPlainText(), before);
    }

    // One undo must take back the whole command, leaving the typed "/1".
    void slashCommandUndoesInOneStep()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        QTest::keyClick(&editor, Qt::Key_Slash);
        QTest::keyClick(&editor, Qt::Key_1);
        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.headingLevel(), 1);

        editor.undo();
        QCOMPARE(editor.headingLevel(), 0);
        QCOMPARE(editor.toPlainText(), QStringLiteral("/1"));
    }

    // Enter inside a heading must start a body paragraph: no heading level and
    // no inherited bold/large character format.
    void headingEnterCreatesBodyParagraph()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("title"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        editor.setHeadingLevel(1);
        QVERIFY(editor.bold());

        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.textCursor().blockFormat().headingLevel(), 0);
        QVERIFY(!editor.bold());
    }

    // Ctrl+Enter leaves a code block and starts a body paragraph below it.
    void ctrlEnterLeavesCodeBlock()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("code"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        editor.toggleCodeBlock();
        QVERIFY(editor.inCodeBlock());

        QTest::keyClick(&editor, Qt::Key_Return, Qt::ControlModifier);
        QVERIFY(!editor.inCodeBlock());
        QCOMPARE(editor.document()->blockCount(), 2);
    }

    // A Markdown prefix must fire inside a list item too.
    void markdownPrefixWorksInsideListItem()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("item"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::StartOfBlock);
        editor.setTextCursor(cursor);
        editor.toggleBulletList();
        QTest::keyClicks(&editor, QStringLiteral("#"));
        QTest::keyClick(&editor, Qt::Key_Space);
        QCOMPARE(editor.headingLevel(), 1);
    }

    // "- " and "1. " must consume the prefix, and the resulting empty list
    // item must not bring the placeholder back.
    void markdownPrefixConsumesTextAndHidesPlaceholder()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        QVERIFY(editor.showsPlaceholder());

        QTest::keyClicks(&editor, QStringLiteral("-"));
        QVERIFY(!editor.showsPlaceholder()); // typed text hides the hint
        QTest::keyClick(&editor, Qt::Key_Space);
        QVERIFY(editor.inList());
        QCOMPARE(editor.toPlainText(), QString());
        QVERIFY(!editor.showsPlaceholder()); // an empty list item is not a hint

        NoteEditor numbered;
        numbered.resize(400, 300);
        numbered.show();
        QTest::keyClicks(&numbered, QStringLiteral("1."));
        QTest::keyClick(&numbered, Qt::Key_Space);
        QVERIFY(numbered.inList());
        QCOMPARE(numbered.toPlainText(), QString());
        QVERIFY(!numbered.showsPlaceholder());
    }

    // An empty quote or code block must not show the placeholder either.
    void placeholderHiddenOnEmptyStyledBlock()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.toggleQuote();
        QVERIFY(editor.inQuote());
        QVERIFY(!editor.showsPlaceholder());

        NoteEditor code;
        code.resize(400, 300);
        code.show();
        code.toggleCodeBlock();
        QVERIFY(code.inCodeBlock());
        QVERIFY(!code.showsPlaceholder());
    }

    // Deleting the text of an indented paragraph must bring the cursor back to
    // the very beginning instead of leaving the indent behind.
    void emptiedParagraphDropsLeftoverIndent()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("☐ task"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::StartOfBlock);
        editor.setTextCursor(cursor);
        for (int i = 0; i < 5; ++i)
            QTest::keyClick(&editor, Qt::Key_Tab);
        // The fold gutter (12) plus five 24px levels.
        QCOMPARE(editor.textCursor().blockFormat().leftMargin(), 132.0);

        editor.selectAll();
        QTest::keyClick(&editor, Qt::Key_Delete);
        QVERIFY(editor.document()->isEmpty());
        QCOMPARE(editor.textCursor().blockFormat().leftMargin(), 0.0);
        QVERIFY(editor.showsPlaceholder());
    }

    static void paste(NoteEditor &editor, const QString &text)
    {
        auto *mime = new QMimeData;
        mime->setText(text);
        QApplication::clipboard()->setMimeData(mime);
        QTest::keyClick(&editor, Qt::Key_V, Qt::ControlModifier);
    }

    // Pasting Markdown source must produce real blocks, not literal markers.
    void pasteMarkdownConvertsBlocks()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("# 标题\n- 甲\n- 乙"));

        const QTextDocument *document = editor.document();
        QCOMPARE(document->blockCount(), 3);
        QCOMPARE(document->firstBlock().blockFormat().headingLevel(), 1);
        QCOMPARE(document->firstBlock().text(), QStringLiteral("标题"));

        const QTextBlock second = document->findBlockByNumber(1);
        const QTextBlock third = document->findBlockByNumber(2);
        QCOMPARE(second.text(), QStringLiteral("甲"));
        QCOMPARE(third.text(), QStringLiteral("乙"));
        QVERIFY(second.textList());
        QCOMPARE(second.textList(), third.textList()); // one list, not two
    }

    void pasteMarkdownConvertsQuoteTodoAndCode()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("> 引用\n[ ] 任务\n```\nlet x = 1;\n```"));

        const QTextDocument *document = editor.document();
        QCOMPARE(document->blockCount(), 3);
        QCOMPARE(document->findBlockByNumber(0).blockFormat().leftMargin(), 16.0); // quote
        QCOMPARE(document->findBlockByNumber(1).text(), QStringLiteral("☐ 任务"));
        const QTextBlock code = document->findBlockByNumber(2);
        QCOMPARE(code.text(), QStringLiteral("let x = 1;"));
        QVERIFY(code.blockFormat().background().color().alpha() > 0);
    }

    void pasteMarkdownConvertsInlineMarks()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("**粗** 与 `代码` 与 [链接](https://example.com)"));

        QCOMPARE(editor.toPlainText(), QStringLiteral("粗 与 代码 与 链接"));
        const QTextBlock block = editor.document()->firstBlock();

        QTextCursor bold(block);
        bold.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor); // 粗
        QVERIFY(bold.charFormat().fontWeight() >= QFont::Bold);

        QTextCursor code(block);
        code.setPosition(block.position() + 4); // 代
        code.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        const QStringList families = code.charFormat().fontFamilies().toStringList();
        QVERIFY(!families.isEmpty());
        QVERIFY(families.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));

        QTextCursor link(block);
        link.setPosition(block.position() + 9); // 链
        link.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(link.charFormat().isAnchor());
        QCOMPARE(link.charFormat().anchorHref(), QStringLiteral("https://example.com"));
    }

    // Ordinary text must be pasted untouched, even when it contains asterisks.
    void pastePlainTextStaysLiteral()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        const QString text = QStringLiteral("普通文本 2*3*4 与 a*b");
        paste(editor, text);
        QCOMPARE(editor.toPlainText(), text);
        QCOMPARE(editor.document()->firstBlock().blockFormat().headingLevel(), 0);
    }

    // An unsafe link scheme must stay literal instead of becoming a link.
    void pasteMarkdownKeepsUnsafeLinkLiteral()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("[点我](file:///etc/passwd)"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("[点我](file:///etc/passwd)"));
        QTextCursor cursor(editor.document()->firstBlock());
        cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(!cursor.charFormat().isAnchor());
    }

    // The editor models three heading levels; "####" must not leave literal
    // hashes behind.
    void pasteMarkdownSupportsDeepHeadings()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("#### V20 主线（张丁元）"));
        const QTextBlock block = editor.document()->firstBlock();
        QCOMPARE(block.blockFormat().headingLevel(), 3);
        QCOMPARE(block.text(), QStringLiteral("V20 主线（张丁元）"));
    }

    // A blank line separates blocks; it must not become an empty paragraph.
    void pasteMarkdownSkipsBlankLines()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("# 标题\n\n- 甲\n\n正文"));
        const QTextDocument *document = editor.document();
        QCOMPARE(document->blockCount(), 3);
        QCOMPARE(document->findBlockByNumber(0).blockFormat().headingLevel(), 1);
        QVERIFY(document->findBlockByNumber(1).textList());
        QCOMPARE(document->findBlockByNumber(2).text(), QStringLiteral("正文"));
    }

    // Blank lines inside a fenced code block are content and must survive.
    void pasteMarkdownKeepsBlankLinesInsideCodeFence()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("```\na\n\nb\n```"));
        QCOMPARE(editor.document()->blockCount(), 3);
        QCOMPARE(editor.document()->findBlockByNumber(1).text(), QString());
    }

    // insertBlock() inherits the previous block's indent, so a paste must reset
    // it or the indentation accumulates down the document.
    void pasteMarkdownDoesNotAccumulateIndent()
    {
        NoteEditor editor;
        editor.resize(600, 400);
        editor.show();
        paste(editor, QStringLiteral("# 标题\n\n- 无\n\n## 二级\n\n- 甲\n- 乙\n\n正文"));

        const QTextDocument *document = editor.document();
        QCOMPARE(document->blockCount(), 6);
        for (int i = 0; i < document->blockCount(); ++i) {
            const QTextBlock block = document->findBlockByNumber(i);
            QCOMPARE(block.blockFormat().indent(), 0);
            QCOMPARE(block.blockFormat().leftMargin(), 0.0);
        }
        // Consecutive items still share one list.
        QCOMPARE(document->findBlockByNumber(3).textList(), document->findBlockByNumber(4).textList());
        QVERIFY(document->findBlockByNumber(3).textList());
    }

    // A slash in the middle of a word must not open the palette.
    void slashCommandIgnoredInsideWord()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("a"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Slash);
        QTest::keyClick(&editor, Qt::Key_1);
        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.headingLevel(), 0);
        QCOMPARE(editor.document()->firstBlock().text(), QStringLiteral("a/1"));
    }

    void quoteBlockToggles()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("quote"));
        QVERIFY(!editor.inQuote());
        editor.toggleQuote();
        QVERIFY(editor.inQuote());
        QCOMPARE(editor.textCursor().blockFormat().leftMargin(), 16.0);
        editor.toggleQuote();
        QVERIFY(!editor.inQuote());
        QCOMPARE(editor.textCursor().blockFormat().leftMargin(), 0.0);
    }

    void quoteContinuesAndEndsOnEnter()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("quote"));
        editor.toggleQuote();
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);

        QTest::keyClick(&editor, Qt::Key_Return);
        QVERIFY(editor.inQuote()); // the new paragraph continues the quote

        QTest::keyClick(&editor, Qt::Key_Return); // empty quote line leaves it
        QVERIFY(!editor.inQuote());
    }

    // Heading sizes must follow the body size so the hierarchy never inverts.
    void headingSizeFollowsBodySize()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("title"));
        editor.setBaseFontPointSize(20);
        editor.setHeadingLevel(1);
        QTextCursor cursor(editor.document()->firstBlock());
        cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(cursor.charFormat().fontPointSize(), qRound(20 * 1.46));
    }

    // A Markdown prefix must fire even when the paragraph is indented, and
    // only the prefix itself may be removed.
    void markdownPrefixWorksWithIndent()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("  #"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Space);
        QCOMPARE(editor.headingLevel(), 1);
        QCOMPARE(editor.toPlainText(), QStringLiteral("  "));
    }

    static void setLevel(NoteEditor &editor, int blockNumber, int level)
    {
        QTextCursor cursor(editor.document()->findBlockByNumber(blockNumber));
        QTextBlockFormat format = cursor.blockFormat();
        format.setLeftMargin(level * 24);
        cursor.setBlockFormat(format);
    }

    static void moveCursorToBlock(NoteEditor &editor, int blockNumber)
    {
        QTextCursor cursor(editor.document()->findBlockByNumber(blockNumber));
        editor.setTextCursor(cursor);
    }

    // Indenting an item must carry its whole subtree, otherwise a collapsed
    // parent would hide children that no longer belong to it.
    void todoIndentMovesSubtree()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("☐ a\n☐ b\n☐ c"));
        setLevel(editor, 1, 1);
        setLevel(editor, 2, 2);
        moveCursorToBlock(editor, 0);

        QTest::keyClick(&editor, Qt::Key_Tab);

        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(0)), 1);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(1)), 2);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(2)), 3);
    }

    // An item may only become a child of the block above it: two Tabs in a row
    // must not create a level that has no parent.
    void todoIndentCannotSkipALevel()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("☐ a\n☐ b"));
        moveCursorToBlock(editor, 1);

        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(1)), 1);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(1)), 1);
    }

    void todoCollapseHidesDescendantsAndSurvivesReload()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("☐ a\n☐ b\n☐ c"));
        setLevel(editor, 1, 1);
        setLevel(editor, 2, 2);
        moveCursorToBlock(editor, 0);
        QApplication::processEvents();
        const qreal expandedHeight = editor.document()->size().height();

        QTest::keyClick(&editor, Qt::Key_Period, Qt::ControlModifier);
        QApplication::processEvents();

        QVERIFY(editor.document()->findBlockByNumber(0).isVisible());
        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());
        QVERIFY(!editor.document()->findBlockByNumber(2).isVisible());
        QCOMPARE(editor.collapsedTodoIndexes(), QStringList{QStringLiteral("0")});
        // Folding has to give the space back, not only hide the painting.
        QVERIFY(editor.document()->size().height() < expandedHeight);

        // The fold state is not part of the HTML, so it is restored separately.
        const QString html = editor.noteHtml();
        NoteEditor restored;
        restored.loadHtml(html);
        // Indentation must survive the HTML round trip, otherwise the level
        // and with it the parent/child relationship is lost after a restart.
        QCOMPARE(restored.todoLevel(restored.document()->findBlockByNumber(1)), 1);
        QCOMPARE(restored.todoLevel(restored.document()->findBlockByNumber(2)), 2);
        QVERIFY(restored.document()->findBlockByNumber(1).isVisible());
        restored.applyCollapsedTodos(editor.collapsedTodoIndexes());
        QVERIFY(!restored.document()->findBlockByNumber(1).isVisible());
        QVERIFY(!restored.document()->findBlockByNumber(2).isVisible());
    }

    // Undo may revert a fold without running the fold command, so visibility
    // has to follow the document state, not only the commands.
    void todoCollapseUndoRestoresVisibility()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("☐ a\n☐ b"));
        setLevel(editor, 1, 1);
        moveCursorToBlock(editor, 0);

        QTest::keyClick(&editor, Qt::Key_Period, Qt::ControlModifier);
        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());

        editor.undo();
        QVERIFY(editor.document()->findBlockByNumber(1).isVisible());
    }

    // A stale ordinal must never fold an unrelated item.
    void applyCollapsedTodosIgnoresStaleOrdinals()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("☐ a\n☐ b"));

        editor.applyCollapsedTodos({QStringLiteral("0"), QStringLiteral("7"), QStringLiteral("x")});

        QVERIFY(editor.document()->findBlockByNumber(1).isVisible());
        QCOMPARE(editor.collapsedTodoIndexes(), QStringList());
    }

    void emptyNestedTodoStepsBackOnEnter()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("☐ a\n☐ "));
        setLevel(editor, 1, 2);
        moveCursorToBlock(editor, 1);

        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(1)), 1);
        QVERIFY(editor.inTodo());
        // Enter must leave the caret after the checkbox, not before it.
        QCOMPARE(editor.textCursor().positionInBlock(), 2);

        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(1)), 0);
        QVERIFY(editor.inTodo());

        // A top-level empty item still leaves the list.
        QTest::keyClick(&editor, Qt::Key_Return);
        QVERIFY(!editor.inTodo());
    }

    // The fold triangle lives in the gutter left of the checkbox; clicking it
    // must fold, clicking the checkbox itself must only check the item.
    void todoTriangleClickFolds()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("☐ a\n☐ b"));
        setLevel(editor, 1, 1);
        moveCursorToBlock(editor, 0);
        QApplication::processEvents();

        const QTextBlock parent = editor.document()->findBlockByNumber(0);
        const QRect rect = editor.cursorRect(QTextCursor(parent));
        const QPoint triangle(rect.left() - 6, rect.top() + rect.height() / 2);
        sendMouse(editor, QEvent::MouseButtonPress, triangle, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, triangle, Qt::LeftButton, Qt::NoButton);

        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());
        QCOMPARE(editor.collapsedTodoIndexes(), QStringList{QStringLiteral("0")});
        // The checkbox itself must remain a checkbox.
        QCOMPARE(parent.text(), QStringLiteral("☐ a"));
    }

    // Enter on a parent must put the new sibling after the whole subtree, and a
    // folded parent must stay folded with its children still attached.
    void todoEnterOnParentInsertsAfterSubtree()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("☐ a\n☐ b"));
        setLevel(editor, 1, 1);
        moveCursorToBlock(editor, 0);

        QTest::keyClick(&editor, Qt::Key_Period, Qt::ControlModifier); // fold parent
        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());

        QTest::keyClick(&editor, Qt::Key_Return, Qt::NoModifier);

        QCOMPARE(editor.document()->blockCount(), 3);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(1)), 1); // old child
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(2)), 0); // new sibling
        QVERIFY(editor.isTodoCollapsed(editor.document()->findBlockByNumber(0)));
        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());
        QVERIFY(editor.document()->findBlockByNumber(2).isVisible());
        QCOMPARE(editor.textCursor().block().blockNumber(), 2);
    }

    // Folding while the caret sits in a child must not leave the caret inside
    // hidden text, where typing would modify something invisible.
    void todoCollapseMovesCaretOutOfHiddenSubtree()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("☐ a\n☐ b"));
        setLevel(editor, 1, 1);
        moveCursorToBlock(editor, 1);
        QApplication::processEvents();

        const QTextBlock parent = editor.document()->findBlockByNumber(0);
        const QRect rect = editor.cursorRect(QTextCursor(parent));
        const QPoint triangle(rect.left() - 6, rect.top() + rect.height() / 2);
        sendMouse(editor, QEvent::MouseButtonPress, triangle, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, triangle, Qt::LeftButton, Qt::NoButton);

        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());
        QVERIFY(editor.textCursor().block().isVisible());
        QCOMPARE(editor.textCursor().block().blockNumber(), 0);
    }

    static QTextCursor findImageCursor(NoteEditor &editor)
    {
        for (QTextBlock block = editor.document()->firstBlock(); block.isValid(); block = block.next()) {
            for (int i = 0; i < block.length(); ++i) {
                QTextCursor candidate(block);
                candidate.setPosition(block.position() + i);
                QTextCursor probe = candidate;
                if (!probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
                    continue;
                if (probe.charFormat().isImageFormat())
                    return candidate;
            }
        }
        return QTextCursor();
    }

    static QTextImageFormat imageFormatOf(const QTextCursor &imageCursor)
    {
        QTextCursor probe = imageCursor;
        probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        return probe.charFormat().toImageFormat();
    }

    static void sendMouse(NoteEditor &editor, QEvent::Type type, const QPoint &position,
                          Qt::MouseButton button, Qt::MouseButtons buttons)
    {
        QMouseEvent event(type, position, position, button, buttons, Qt::NoModifier);
        // QAbstractScrollArea forwards viewport events to the editor.
        QApplication::sendEvent(editor.viewport(), &event);
    }

    // Dragging a corner handle must resize the image, keep its aspect ratio and
    // never leave the editor width.
    void imageResizeByCornerHandle()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage image(200, 100, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(path));

        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.insertImagePath(path);
        QApplication::processEvents();

        const QTextCursor imageCursor = findImageCursor(editor);
        QVERIFY(!imageCursor.isNull());
        const QTextImageFormat before = imageFormatOf(imageCursor);
        QCOMPARE(qRound(before.width()), 200);
        QCOMPARE(qRound(before.height()), 100);

        const QRect line = editor.cursorRect(imageCursor);
        const QPoint corner(line.left() + qRound(before.width()) - 1,
                            line.top() + qRound(before.height()) - 1);

        sendMouse(editor, QEvent::MouseButtonPress, corner, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseMove, corner + QPoint(40, 0), Qt::NoButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, corner + QPoint(40, 0), Qt::LeftButton, Qt::NoButton);

        const QTextImageFormat after = imageFormatOf(findImageCursor(editor));
        QCOMPARE(qRound(after.width()), 240);
        QCOMPARE(qRound(after.height()), 120); // the aspect ratio is locked

        // One drag must be one undo step.
        editor.undo();
        QCOMPARE(qRound(imageFormatOf(findImageCursor(editor)).width()), 200);
    }

    void imageResizeClampsToMinimumWidth()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage image(200, 100, QImage::Format_ARGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(path));

        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.insertImagePath(path);
        QApplication::processEvents();

        const QTextCursor imageCursor = findImageCursor(editor);
        QVERIFY(!imageCursor.isNull());
        const QTextImageFormat before = imageFormatOf(imageCursor);
        const QRect line = editor.cursorRect(imageCursor);
        const QPoint corner(line.left() + qRound(before.width()) - 1,
                            line.top() + qRound(before.height()) - 1);

        sendMouse(editor, QEvent::MouseButtonPress, corner, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseMove, corner - QPoint(1000, 0), Qt::NoButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, corner - QPoint(1000, 0), Qt::LeftButton, Qt::NoButton);

        const QTextImageFormat after = imageFormatOf(findImageCursor(editor));
        QCOMPARE(qRound(after.width()), 48); // 24px minimum height, 2:1 ratio
        QCOMPARE(qRound(after.height()), 24);
    }

    void imageLeftHandleKeepsRightEdge()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage image(200, 100, QImage::Format_ARGB32);
        image.fill(Qt::green);
        QVERIFY(image.save(path));

        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.insertImagePath(path);
        QApplication::processEvents();

        const QTextCursor imageCursor = findImageCursor(editor);
        QVERIFY(!imageCursor.isNull());
        const QTextImageFormat before = imageFormatOf(imageCursor);
        QTextCursor imageAfter = imageCursor;
        QVERIFY(imageAfter.movePosition(QTextCursor::Right));
        const QRect line = editor.cursorRect(imageAfter);
        const int leftBefore = line.left() - qRound(before.width());
        const int rightBefore = line.left();
        QCOMPARE(imageAfter.block().blockFormat().leftMargin(), 0.0);

        const QPoint topLeft(leftBefore, line.top());
        sendMouse(editor, QEvent::MouseButtonPress, topLeft, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseMove, topLeft + QPoint(40, 0), Qt::NoButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, topLeft + QPoint(40, 0), Qt::LeftButton, Qt::NoButton);

        const QTextCursor resizedCursor = findImageCursor(editor);
        const QTextImageFormat after = imageFormatOf(resizedCursor);
        QCOMPARE(qRound(after.width()), 160);
        QCOMPARE(qRound(after.height()), 80);
        QTextCursor resizedAfter = resizedCursor;
        QVERIFY(resizedAfter.movePosition(QTextCursor::Right));
        QCOMPARE(qRound(resizedAfter.block().blockFormat().leftMargin()), 40);
        const QRect resizedLine = editor.cursorRect(resizedAfter);
        const int rightAfter = resizedLine.left();
        QVERIFY2(std::abs(rightAfter - rightBefore) <= 2,
                 qPrintable(QStringLiteral("right edge moved from %1 to %2")
                                .arg(rightBefore).arg(rightAfter)));
    }

    void insertedImageOwnsItsParagraph()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage image(120, 80, QImage::Format_ARGB32);
        image.fill(Qt::yellow);
        QVERIFY(image.save(path));

        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("before"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        editor.insertImagePath(path);
        QApplication::processEvents();

        const QTextCursor imageCursor = findImageCursor(editor);
        QVERIFY(!imageCursor.isNull());
        QTextCursor imageAfter = imageCursor;
        QVERIFY(imageAfter.movePosition(QTextCursor::Right));
        const QTextBlock imageBlock = imageAfter.block();
        QString blockText = imageBlock.text();
        blockText.remove(QChar::ObjectReplacementCharacter);
        QVERIFY2(blockText.trimmed().isEmpty(),
                 qPrintable(blockText.toUtf8().toHex()));
        QVERIFY(imageBlock.previous().text().contains(QStringLiteral("before")));
        QVERIFY(imageBlock.next().isValid());
        QVERIFY(imageBlock.next().text().isEmpty());
    }

    void blockImageGeometrySurvivesHtmlRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage image(200, 100, QImage::Format_ARGB32);
        image.fill(Qt::cyan);
        QVERIFY(image.save(path));

        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.insertImagePath(path);
        QApplication::processEvents();

        const QTextCursor imageCursor = findImageCursor(editor);
        QVERIFY(!imageCursor.isNull());
        QTextCursor imageAfter = imageCursor;
        QVERIFY(imageAfter.movePosition(QTextCursor::Right));
        const QRect line = editor.cursorRect(imageAfter);
        const QPoint topLeft(line.left() - 200, line.top());
        sendMouse(editor, QEvent::MouseButtonPress, topLeft, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseMove, topLeft + QPoint(40, 0), Qt::NoButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, topLeft + QPoint(40, 0), Qt::LeftButton, Qt::NoButton);

        NoteEditor restored;
        restored.loadHtml(editor.noteHtml());
        const QTextCursor restoredCursor = findImageCursor(restored);
        QVERIFY(!restoredCursor.isNull());
        const QTextImageFormat format = imageFormatOf(restoredCursor);
        QCOMPARE(qRound(format.width()), 160);
        QTextCursor restoredAfter = restoredCursor;
        QVERIFY(restoredAfter.movePosition(QTextCursor::Right));
        QCOMPARE(qRound(restoredAfter.block().blockFormat().leftMargin()), 40);
    }

    void inlineImageWithWrappedTextKeepsResizeHandles()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage image(200, 100, QImage::Format_ARGB32);
        image.fill(Qt::magenta);
        QVERIFY(image.save(path));

        NoteEditor editor;
        editor.resize(210, 300);
        editor.show();
        const QString html = QStringLiteral("<p><img src=\"%1\" width=\"200\" height=\"100\">"
                                            "这是一段会换行的后续文字，用来验证内联图片的几何位置。</p>")
                                 .arg(QUrl::fromLocalFile(path).toString());
        editor.loadHtml(html);
        QApplication::processEvents();

        const QTextCursor imageCursor = findImageCursor(editor);
        QVERIFY(!imageCursor.isNull());
        const QTextImageFormat before = imageFormatOf(imageCursor);
        const QRect line = editor.cursorRect(imageCursor);
        const QPoint corner(line.left() + qRound(before.width()) - 1,
                            line.top() + qRound(before.height()) - 1);
        sendMouse(editor, QEvent::MouseButtonPress, corner, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseMove, corner - QPoint(20, 0), Qt::NoButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, corner - QPoint(20, 0), Qt::LeftButton, Qt::NoButton);

        QCOMPARE(qRound(imageFormatOf(findImageCursor(editor)).width()), 180);
    }

    static QTextTable *findTable(NoteEditor &editor)
    {
        for (QTextFrame *frame : editor.document()->rootFrame()->childFrames()) {
            if (auto *table = qobject_cast<QTextTable *>(frame))
                return table;
        }
        return nullptr;
    }

    void defaultFontFallsBackAndNoteOverrideWins()
    {
        NoteEditor editor;
        editor.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));

        editor.setNoteFontFamily(QStringLiteral("Noto Sans"));
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("Noto Sans"));

        editor.setBaseFontPointSize(16);
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("Noto Sans"));

        editor.setNoteFontFamily(QString());
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
    }

    // toHtml() writes the body font as an explicit character family, so simply
    // setting the document default again would leave loaded notes unchanged.
    void defaultFontReachesLoadedCharacterFormats()
    {
        NoteEditor original;
        original.setPlainText(QStringLiteral("hello"));
        original.setNoteFontFamily(QStringLiteral("DejaVu Sans"));

        NoteEditor restored;
        restored.loadHtml(original.noteHtml());
        restored.setDefaultFontFamily(QStringLiteral("Noto Sans"));
        QTextCursor probe(restored.document());
        probe.setPosition(1);
        QCOMPARE(probe.charFormat().fontFamilies().toStringList().value(0),
                 QStringLiteral("Noto Sans"));
    }

    void defaultFontKeepsCodeRunsMonospaced()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("code"));
        editor.selectAll();
        editor.toggleCodeBlock();
        editor.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
        QTextCursor probe(editor.document());
        probe.setPosition(1);
        const QStringList families = probe.charFormat().fontFamilies().toStringList();
        QVERIFY(!families.isEmpty());
        QVERIFY(families.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    }

    // Re-applying the same family must not append another invisible undo step;
    // NoteWindow calls it after every size change.
    void repeatedFontFamilyDoesNotAddUndoSteps()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("abc"));
        const int before = editor.document()->availableUndoSteps();
        editor.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
        QCOMPARE(editor.document()->availableUndoSteps(), before);
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));

        editor.setBaseFontPointSize(16);
        const int afterSize = editor.document()->availableUndoSteps();
        editor.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
        QCOMPARE(editor.document()->availableUndoSteps(), afterSize);
    }

    // Opening a saved table must not leave a palette-refresh command on the
    // undo stack.
    void tablePaletteRefreshDoesNotAddUndoOnLoad()
    {
        NoteEditor source;
        source.insertTable(2, 2);
        NoteEditor editor;
        editor.loadHtml(source.noteHtml());
        editor.setNoteColor(NoteColor::Blue);
        QCOMPARE(editor.document()->availableUndoSteps(), 0);
        QCOMPARE(editor.document()->isModified(), false);

        NoteEditor sameColor;
        sameColor.loadHtml(source.noteHtml());
        sameColor.setNoteColor(NoteColor::Yellow);
        QCOMPARE(sameColor.document()->availableUndoSteps(), 0);
        QCOMPARE(sameColor.document()->isModified(), false);
    }

    void alignmentAppliesAndSurvivesHtmlRoundTrip()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("first\nsecond"));
        editor.selectAll();
        editor.setTextAlignment(Qt::AlignHCenter);
        QCOMPARE(editor.textAlignment(), Qt::AlignHCenter);
        for (QTextBlock block = editor.document()->firstBlock(); block.isValid(); block = block.next())
            QCOMPARE(block.blockFormat().alignment(), Qt::AlignHCenter);

        NoteEditor restored;
        restored.loadHtml(editor.noteHtml());
        restored.setTextCursor(QTextCursor(restored.document()->firstBlock()));
        QCOMPARE(restored.textAlignment(), Qt::AlignHCenter);
    }

    void tableInsertEditAndDelete()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("before"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);

        editor.insertTable(3, 3);
        QVERIFY(editor.inTable());
        QTextTable *table = findTable(editor);
        QVERIFY(table);
        QCOMPARE(table->rows(), 3);
        QCOMPARE(table->columns(), 3);
        QCOMPARE(table->format().toTableFormat().headerRowCount(), 1);

        editor.addTableRowAfter();
        QCOMPARE(table->rows(), 4);
        editor.addTableColumnAfter();
        QCOMPARE(table->columns(), 4);
        editor.toggleTableHeaderRow();
        QCOMPARE(table->format().toTableFormat().headerRowCount(), 0);
        editor.deleteTableRow();
        QCOMPARE(table->rows(), 3);
        editor.deleteTableColumn();
        QCOMPARE(table->columns(), 3);

        QTextCursor cell = table->cellAt(1, 1).firstCursorPosition();
        editor.setTextCursor(cell);
        editor.insertPlainText(QStringLiteral("cell"));

        const QString html = editor.noteHtml();
        QVERIFY(html.contains(QStringLiteral("<table")));
        NoteEditor restored;
        restored.loadHtml(html);
        QTextTable *restoredTable = findTable(restored);
        QVERIFY(restoredTable);
        QCOMPARE(restoredTable->rows(), 3);
        QCOMPARE(restoredTable->columns(), 3);
        QCOMPARE(restoredTable->cellAt(1, 1).firstCursorPosition().block().text(),
                 QStringLiteral("cell"));

        restored.setTextCursor(restoredTable->cellAt(1, 1).firstCursorPosition());
        restored.deleteTable();
        QVERIFY(!restored.inTable());
        QVERIFY(!findTable(restored));
    }

    void pasteMarkdownTable()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("| 名称 | 数量 |\n| --- | ---: |\n| 苹果 | 3 |\n| 梨 | 5 |"));

        QTextTable *table = findTable(editor);
        QVERIFY(table);
        QCOMPARE(table->rows(), 3);
        QCOMPARE(table->columns(), 2);
        QCOMPARE(table->cellAt(0, 0).firstCursorPosition().block().text(), QStringLiteral("名称"));
        QCOMPARE(table->cellAt(2, 1).firstCursorPosition().block().text(), QStringLiteral("5"));
        QCOMPARE(table->cellAt(1, 1).firstCursorPosition().block().blockFormat().alignment(),
                 Qt::AlignRight);

        QTextCursor header = table->cellAt(0, 0).firstCursorPosition();
        header.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(header.charFormat().fontWeight() >= QFont::Bold);

        NoteEditor restored;
        restored.loadHtml(editor.noteHtml());
        QTextTable *restoredTable = findTable(restored);
        QVERIFY(restoredTable);
        QCOMPARE(restoredTable->format().toTableFormat().headerRowCount(), 1);
        QCOMPARE(restoredTable->cellAt(1, 1).firstCursorPosition().block().blockFormat().alignment()
                     & (Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter | Qt::AlignJustify),
                 Qt::AlignRight);
    }

    void pasteMarkdownTableKeepsSurroundingText()
    {
        NoteEditor editor;
        editor.resize(500, 400);
        editor.show();
        paste(editor, QStringLiteral("前面\n| A | B |\n| --- | --- |\n| 1 | 2 |\n后面"));
        QTextTable *table = findTable(editor);
        QVERIFY(table);
        QCOMPARE(table->rows(), 2);
        QCOMPARE(table->columns(), 2);
        const QString text = editor.toPlainText();
        QVERIFY(text.contains(QStringLiteral("前面")));
        QVERIFY(text.contains(QStringLiteral("后面")));
        QCOMPARE(editor.document()->lastBlock().text(), QStringLiteral("后面"));
    }

    void pasteMarkdownTableAtParagraphMiddleKeepsText()
    {
        NoteEditor editor;
        editor.resize(500, 400);
        editor.show();
        editor.setPlainText(QStringLiteral("abcdef"));
        QTextCursor cursor = editor.textCursor();
        cursor.setPosition(3); // between "abc" and "def"
        editor.setTextCursor(cursor);
        paste(editor, QStringLiteral("| A | B |\n| --- | --- |\n| 1 | 2 |"));

        QTextTable *table = findTable(editor);
        QVERIFY(table);
        QCOMPARE(editor.toPlainText().contains(QStringLiteral("abcdef")), true);
        QCOMPARE(table->cellAt(0, 0).firstCursorPosition().block().text(), QStringLiteral("A"));
    }

    void tableDeleteKeepsLastRowAndColumn()
    {
        NoteEditor editor;
        editor.insertTable(1, 1);
        QTextTable *table = findTable(editor);
        QVERIFY(table);
        editor.deleteTableRow();
        editor.deleteTableColumn();
        QCOMPARE(table->rows(), 1);
        QCOMPARE(table->columns(), 1);
    }

    void tableInsertReplacesSelection()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("selected"));
        editor.selectAll();
        editor.insertTable(2, 2);
        QVERIFY(findTable(editor));
        QVERIFY(!editor.toPlainText().contains(QStringLiteral("selected")));
    }

    void tableInsertIsOneUndoStep()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("before"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        editor.insertTable(3, 3);
        QVERIFY(findTable(editor));
        editor.undo();
        QVERIFY(!findTable(editor));
        QCOMPARE(editor.toPlainText().trimmed(), QStringLiteral("before"));
    }

    void manualInsertMenuFiltersAndInsertsTable()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setFocus();
        editor.openInsertMenu();
        QVERIFY(editor.isSlashMenuVisible());
        QCOMPARE(editor.slashMenuRowCount(), 16);

        SlashMenu *menu = editor.viewport()->findChild<SlashMenu *>();
        QVERIFY(menu);
        auto *search = menu->findChild<QLineEdit *>();
        QVERIFY(search);
        search->setFocus();
        QApplication::processEvents();
        QVERIFY(editor.isSlashMenuVisible());
        search->setText(QStringLiteral("表格"));
        QCOMPARE(editor.slashMenuRowCount(), 1);
        QTest::keyClick(search, Qt::Key_Return);
        QVERIFY(!editor.isSlashMenuVisible());
        QVERIFY(editor.inTable());
    }

    void ctrlSlashOpensInsertMenu()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setFocus();
        QTest::keyClick(&editor, Qt::Key_Slash, Qt::ControlModifier);
        QVERIFY(editor.isSlashMenuVisible());
        QTest::keyClick(&editor, Qt::Key_Escape);
        QVERIFY(!editor.isSlashMenuVisible());
    }

    void manualInsertMenuClosesWhenEditingStops()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.openInsertMenu();
        QVERIFY(editor.isSlashMenuVisible());
        editor.setEditing(false);
        QVERIFY(!editor.isSlashMenuVisible());
        editor.openInsertMenu();
        QVERIFY(!editor.isSlashMenuVisible()); // read-only must not open it
    }

    void ctrlSlashRemovesTypedSlashCommand()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setFocus();
        QTest::keyClick(&editor, Qt::Key_Slash);
        QTest::keyClick(&editor, Qt::Key_1);
        QVERIFY(editor.isSlashMenuVisible());
        QTest::keyClick(&editor, Qt::Key_Slash, Qt::ControlModifier);
        QVERIFY(editor.isSlashMenuVisible());
        QCOMPARE(editor.toPlainText(), QString());
    }

    void selectionToolBarShowsForSelection()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        editor.setEditing(true);
        editor.setFocus();
        editor.setPlainText(QStringLiteral("hello"));
        editor.selectAll();
        QApplication::processEvents();

        QWidget *bar = editor.viewport()->findChild<QWidget *>(QStringLiteral("selectionToolBar"));
        QVERIFY(bar);
        QVERIFY(bar->isVisible());

        QTextCursor cursor = editor.textCursor();
        cursor.clearSelection();
        editor.setTextCursor(cursor);
        QApplication::processEvents();
        QVERIFY(!bar->isVisible());
    }

    void typedUrlAndEmailBecomeLinks()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        QTest::keyClicks(&editor, QStringLiteral("https://example.com"));
        QTest::keyClick(&editor, Qt::Key_Space);

        const QString text = editor.toPlainText();
        const int urlPosition = text.indexOf(QStringLiteral("example"));
        QVERIFY(urlPosition >= 0);
        QTextCursor probe(editor.document());
        probe.setPosition(urlPosition + 1);
        QVERIFY(probe.charFormat().isAnchor());
        QCOMPARE(probe.charFormat().anchorHref(), QStringLiteral("https://example.com"));

        QTest::keyClicks(&editor, QStringLiteral("mail@example.com"));
        QTest::keyClick(&editor, Qt::Key_Space);
        const int mailPosition = editor.toPlainText().indexOf(QStringLiteral("mail@example.com"));
        QVERIFY(mailPosition >= 0);
        QTextCursor mailProbe(editor.document());
        mailProbe.setPosition(mailPosition + 1);
        QVERIFY(mailProbe.charFormat().isAnchor());
        QCOMPARE(mailProbe.charFormat().anchorHref(), QStringLiteral("mailto:mail@example.com"));

        QTest::keyClicks(&editor, QStringLiteral(" next"));
        const int nextPosition = editor.toPlainText().indexOf(QStringLiteral("next"));
        QVERIFY(nextPosition >= 0);
        QTextCursor nextProbe(editor.document());
        nextProbe.setPosition(nextPosition + 1);
        QVERIFY(!nextProbe.charFormat().isAnchor());
    }
};

QTEST_MAIN(TestNoteEditor)
#include "tst_editor.moc"
