#include <QtTest>

#include "NoteEditor.h"
#include "SlashMenu.h"

#include <QClipboard>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextCursor>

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
        QCOMPARE(editor.slashMenuRowCount(), 15);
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
        QCOMPARE(editor.textCursor().blockFormat().leftMargin(), 120.0);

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
};

QTEST_MAIN(TestNoteEditor)
#include "tst_editor.moc"
