#include <QtTest>

#include "IconFactory.h"
#include "NoteEditor.h"
#include "SlashMenu.h"
#include "Theme.h"

#include <QClipboard>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGlyphRun>
#include <QImage>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextFrame>
#include <QTextLayout>
#include <QTextList>
#include <QTextImageFormat>
#include <QTextTable>

#include <algorithm>
#include <cmath>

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

void commitImeText(QWidget *widget, const QString &text)
{
    QInputMethodEvent ime;
    ime.setCommitString(text);
    QApplication::sendEvent(widget, &ime);
    QApplication::processEvents();
}

bool hasVisibleBackgroundForTest(const QBrush &brush)
{
    return brush.style() != Qt::NoBrush && brush.color().alpha() > 0;
}

bool charIsInlineCode(const NoteEditor &editor, int index)
{
    QTextCursor probe(editor.document());
    probe.setPosition(index + 1);
    return probe.charFormat().fontFixedPitch();
}

qreal minimumLineHeight(const QTextBlock &block)
{
    const QTextBlockFormat format = block.blockFormat();
    return format.lineHeightType() == QTextBlockFormat::MinimumHeight
            || format.lineHeightType() == QTextBlockFormat::FixedHeight
        ? format.lineHeight()
        : -1.0;
}

QImage iconImage(IconType type, const QColor &color, int size, qreal dpr = 1.0)
{
    return IconFactory::make(type, color, size)
        .pixmap(QSize(size, size), dpr)
        .toImage()
        .convertToFormat(QImage::Format_ARGB32);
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
        QCOMPARE(qRound(probe.charFormat().fontPointSize()), 11);
        QCOMPARE(qRound(editor.currentTextPointSize()), 11);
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
        QCOMPARE(probe.charFormat().foreground().color(), palette.ink);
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

    void selectionColorsDeriveFromPaperWithReadableContrast()
    {
        auto linear = [](qreal channel) {
            return channel <= 0.04045 ? channel / 12.92
                                      : std::pow((channel + 0.055) / 1.055, 2.4);
        };
        auto luminance = [&linear](const QColor &color) {
            return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
                + 0.0722 * linear(color.blueF());
        };
        auto contrast = [&luminance](const QColor &left, const QColor &right) {
            const qreal a = luminance(left);
            const qreal b = luminance(right);
            return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
        };

        for (NoteColor color : {NoteColor::Yellow, NoteColor::Mint,
                                NoteColor::Blue, NoteColor::Pink}) {
            const Theme::NotePalette palette = Theme::notePalette(color);
            QVERIFY(palette.selection != palette.paper);
            QVERIFY2(contrast(palette.selection, palette.paper) >= 1.5,
                     qPrintable(Theme::colorName(color)));
            QVERIFY2(contrast(palette.selectionText, palette.selection) >= 7.0,
                     qPrintable(Theme::colorName(color)));
            QVERIFY(contrast(palette.selectionText, palette.paper)
                    > contrast(palette.ink, palette.paper));
        }

        const QStringList customColors = {
            QStringLiteral("#3E4254"), QStringLiteral("#777777"),
            QStringLiteral("#757575"), QStringLiteral("#7F7F7F"),
            QStringLiteral("#808080"), QStringLiteral("#0000A0"),
            QStringLiteral("#000000"), QStringLiteral("#FFFFFF"),
        };
        for (const QString &custom : customColors) {
            const Theme::NotePalette palette = Theme::notePalette(NoteColor::Yellow, custom);
            QVERIFY2(contrast(palette.selection, palette.paper) >= 1.5,
                     qPrintable(custom));
            QVERIFY2(contrast(palette.selectionText, palette.selection) >= 4.5,
                     qPrintable(custom));
        }
        const Theme::NotePalette dark =
            Theme::notePalette(NoteColor::Yellow, QStringLiteral("#3E4254"));
        QCOMPARE(dark.selectionText, QColor(Qt::white));

        NoteEditor editor;
        const Theme::NotePalette yellow = Theme::notePalette(NoteColor::Yellow);
        QCOMPARE(editor.palette().color(QPalette::Highlight), yellow.selection);
        QCOMPARE(editor.palette().color(QPalette::HighlightedText), yellow.selectionText);
        editor.setNoteColor(NoteColor::Pink);
        const Theme::NotePalette pink = Theme::notePalette(NoteColor::Pink);
        QCOMPARE(editor.palette().color(QPalette::Highlight), pink.selection);
        QCOMPARE(editor.palette().color(QPalette::HighlightedText), pink.selectionText);
        editor.setNoteColor(NoteColor::Yellow, QStringLiteral("#3E4254"));
        QCOMPARE(editor.palette().color(QPalette::Highlight), dark.selection);
        QCOMPARE(editor.palette().color(QPalette::HighlightedText), dark.selectionText);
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

    void enterCreatesMultipleBlankLines()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        QApplication::processEvents();

        QTest::keyClicks(&editor, QStringLiteral("line1"));
        for (int i = 0; i < 3; ++i)
            QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(editor.document()->blockCount(), 4);
        QCOMPARE(editor.toPlainText(), QStringLiteral("line1\n\n\n"));
        for (QTextBlock block = editor.document()->firstBlock();
             block.isValid(); block = block.next()) {
            QVERIFY(block.isVisible());
            QCOMPARE(minimumLineHeight(block), 26.1);
        }
        QTest::keyClicks(&editor, QStringLiteral("line2"));
        QApplication::processEvents();
        QCOMPARE(editor.toPlainText(), QStringLiteral("line1\n\n\nline2"));
        QCOMPARE(editor.document()->blockCount(), 4);

        NoteEditor empty;
        empty.resize(400, 300);
        empty.show();
        empty.setEditing(true);
        empty.setFocus();
        QApplication::processEvents();
        QTest::keyClick(&empty, Qt::Key_Return);
        QTest::keyClick(&empty, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(empty.document()->blockCount(), 3);
        QCOMPARE(empty.toPlainText(), QStringLiteral("\n\n"));
        empty.undo();
        QApplication::processEvents();
        QCOMPARE(empty.document()->blockCount(), 2);
    }

    void shiftEnterOnEmptyParagraphInsertsSoftBreak()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        QApplication::processEvents();
        QTest::keyClicks(&editor, QStringLiteral("line1"));
        QTest::keyClick(&editor, Qt::Key_Return);
        QTest::keyClick(&editor, Qt::Key_Return, Qt::ShiftModifier);
        QApplication::processEvents();

        QCOMPARE(editor.document()->blockCount(), 2);
        const QTextBlock line = editor.document()->findBlockByNumber(1);
        QVERIFY(line.isValid());
        QCOMPARE(line.text(), QString(QChar(0x2028)));

        QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(editor.document()->blockCount(), 3);
    }

    // Ctrl+I is reserved for the global memory recall window, not italic.
    void ctrlIIsNotItalicShortcut()
    {
        NoteEditor editor;
        editor.loadHtml(QStringLiteral("<p>hello</p>"));
        editor.setEditing(true);
        editor.selectAll();
        editor.setFocus();
        QTest::keyClick(&editor, Qt::Key_I, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!editor.italic());
        QCOMPARE(editor.toPlainText(), QStringLiteral("hello"));
        QTest::keyClick(&editor, Qt::Key_B, Qt::ControlModifier);
        QVERIFY(editor.bold());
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

    // Inline code pills must be vertically centered on the code glyph box in
    // the natural line box instead of being pushed down by the block line
    // height, including wrapped lines.
    void inlineCodePillCentersOnCodeText()
    {
        NoteEditor editor;
        editor.resize(300, 220);
        editor.setPlainText(QStringLiteral(
            "doc/Phase3_1_单路MediaPipeline抽取实现报告.md、"
            "doc/Phase3_2_多路管理实现报告.md"));
        editor.selectAll();
        editor.toggleInlineCode();
        editor.show();
        QApplication::processEvents();
        editor.viewport()->update();
        QApplication::processEvents();

        const QColor paper = Theme::notePalette(NoteColor::Yellow).paper;
        QImage image(editor.viewport()->size(), QImage::Format_ARGB32);
        image.fill(paper);
        editor.viewport()->render(&image);
        QCOMPARE(image.pixelColor(0, 0), paper);

        const QTextBlock block = editor.document()->firstBlock();
        QVERIFY(block.layout());
        QVERIFY(block.layout()->lineCount() >= 2);
        QTextFragment fragment;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && it.fragment().charFormat().fontFixedPitch()) {
                fragment = it.fragment();
                break;
            }
        }
        QVERIFY(fragment.isValid());
        const QFontMetricsF metrics(fragment.charFormat().font());
        const qreal pillHeight = QFontInfo(Theme::editorFont(11)).pixelSize() + 4.0;
        const int fragmentStart = fragment.position() - block.position();
        const int fragmentEnd = fragmentStart + fragment.length();

        for (int lineIndex = 0;
             lineIndex < std::min(2, block.layout()->lineCount()); ++lineIndex) {
            const QTextLine line = block.layout()->lineAt(lineIndex);
            const int lineStart = line.textStart();
            const int lineEnd = lineStart + line.textLength();
            const int segStart = std::max(fragmentStart, lineStart);
            const int segEnd = std::min(fragmentEnd, lineEnd);
            if (segStart >= segEnd)
                continue;
            QTextCursor startCursor(block);
            startCursor.setPosition(block.position() + lineStart);
            const QRect lineRect = editor.cursorRect(startCursor);
            const qreal baseX = lineRect.x() - line.cursorToX(lineStart);
            const qreal x2 = baseX + line.cursorToX(segEnd);
            // The pill extends 5px past the code text; +2px lands in its right
            // padding where the column contains only the pill background.
            const int x = qRound(x2 + 2.0);
            QVERIFY(x >= 0 && x < image.width());

            int top = -1;
            int bottom = -1;
            const int yMin = std::max(0, lineRect.top() - 2);
            const int yMax = std::min(image.height() - 1, lineRect.bottom() + 4);
            for (int y = yMin; y <= yMax; ++y) {
                const QColor pixel = image.pixelColor(x, y);
                if (qAbs(pixel.red() - paper.red()) > 4
                    || qAbs(pixel.green() - paper.green()) > 4
                    || qAbs(pixel.blue() - paper.blue()) > 4) {
                    if (top < 0)
                        top = y;
                    bottom = y;
                }
            }
            QVERIFY2(top >= 0 && bottom > top,
                     qPrintable(QStringLiteral("pill not found on line %1").arg(lineIndex)));

            const qreal expectedCenter = lineRect.top() + line.ascent()
                + (metrics.descent() - metrics.ascent()) / 2.0;
            const qreal measuredCenter = (top + bottom) / 2.0;
            QVERIFY2(qAbs(measuredCenter - expectedCenter) <= 1.2,
                     qPrintable(QStringLiteral("line %1 pill center %2 expected %3")
                                    .arg(lineIndex).arg(measuredCenter).arg(expectedCenter)));
            QVERIFY2((bottom - top + 1) >= static_cast<int>(pillHeight) - 1,
                     qPrintable(QStringLiteral("line %1 pill height %2")
                                    .arg(lineIndex).arg(bottom - top + 1)));
        }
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

    void numberedHeadingCoexistsWithOrderedLists()
    {
        // Markdown heading followed by a manual number must keep the number as
        // heading text instead of converting it into an ordered list.
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        QTest::keyClicks(&editor, QStringLiteral("#"));
        QTest::keyClick(&editor, Qt::Key_Space);
        QCOMPARE(editor.headingLevel(), 1);
        QTest::keyClicks(&editor, QStringLiteral("1. "));
        typeText(&editor, QStringLiteral("项目概述"));
        QCOMPARE(editor.headingLevel(), 1);
        QVERIFY(!editor.inList());
        QCOMPARE(editor.toPlainText(), QStringLiteral("1. 项目概述"));

        // The slash-command heading path also preserves manual numbering.
        NoteEditor slashEditor;
        slashEditor.resize(400, 300);
        slashEditor.show();
        slashEditor.setEditing(true);
        slashEditor.setFocus();
        QTest::keyClick(&slashEditor, Qt::Key_Slash);
        QTest::keyClick(&slashEditor, Qt::Key_2);
        QTest::keyClick(&slashEditor, Qt::Key_Return);
        QCOMPARE(slashEditor.headingLevel(), 2);
        QTest::keyClicks(&slashEditor, QStringLiteral("1. "));
        typeText(&slashEditor, QStringLiteral("标题"));
        QCOMPARE(slashEditor.headingLevel(), 2);
        QVERIFY(!slashEditor.inList());
        QCOMPARE(slashEditor.toPlainText(), QStringLiteral("1. 标题"));

        // Ordinary body paragraphs still convert "1. " into an ordered list.
        NoteEditor listEditor;
        listEditor.resize(400, 300);
        listEditor.show();
        listEditor.setEditing(true);
        listEditor.setFocus();
        QTest::keyClicks(&listEditor, QStringLiteral("1."));
        QTest::keyClick(&listEditor, Qt::Key_Space);
        QVERIFY(listEditor.inList());
        QCOMPARE(listEditor.textCursor().currentList()->format().style(),
                 QTextListFormat::ListDecimal);
        typeText(&listEditor, QStringLiteral("第一项"));
        QCOMPARE(listEditor.toPlainText(), QStringLiteral("第一项"));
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
        // The fold gutter (12) plus five 30px levels.
        QCOMPARE(editor.textCursor().blockFormat().leftMargin(), 162.0);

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

    // External Markdown often arrives with styled HTML on the clipboard. The
    // plain Markdown source must win and external formatting must be dropped.
    void pasteRichClipboardPrefersMarkdownText()
    {
        NoteEditor editor;
        editor.resize(500, 400);
        editor.show();
        auto *mime = new QMimeData;
        mime->setHtml(QStringLiteral(
            "<h2 style=\"color:#ff0000\">HTML 标题</h2>"
            "<p><span style=\"color:#ff0000\">HTML 文本</span></p>"));
        mime->setText(QStringLiteral(
            "# Markdown 标题\n\n- 甲\n- 乙\n\n**粗体**\n\n"
            "| A | B |\n| --- | --- |\n| 1 | 2 |\n\n"
            "```cpp\nint x = 1;\n```"));
        QApplication::clipboard()->setMimeData(mime);
        QTest::keyClick(&editor, Qt::Key_V, Qt::ControlModifier);
        QApplication::processEvents();

        const QTextDocument *document = editor.document();
        QCOMPARE(document->firstBlock().text(), QStringLiteral("Markdown 标题"));
        QCOMPARE(document->firstBlock().blockFormat().headingLevel(), 1);
        QVERIFY(!editor.toPlainText().contains(QStringLiteral("HTML 标题")));
        QVERIFY(!editor.toPlainText().contains(QStringLiteral("```")));
        QVERIFY(!editor.toPlainText().contains(QStringLiteral("| ---")));

        bool foundList = false;
        bool foundBold = false;
        bool foundCode = false;
        for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next()) {
            if (block.text() == QStringLiteral("甲") && block.textList())
                foundList = true;
            if (block.text() == QStringLiteral("粗体")) {
                QTextCursor probe(block);
                probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                foundBold = probe.charFormat().fontWeight() >= QFont::Bold;
                QCOMPARE(probe.charFormat().foreground().color(),
                         Theme::notePalette(NoteColor::Yellow).ink);
            }
            if (block.text() == QStringLiteral("int x = 1;")) {
                QTextCursor probe(block);
                probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                foundCode = probe.charFormat().fontFixedPitch();
            }
        }
        QVERIFY(foundList);
        QVERIFY(foundBold);
        QVERIFY(foundCode);

        QTextTable *table = findTable(editor);
        QVERIFY(table);
        QCOMPARE(table->rows(), 2);
        QCOMPARE(table->columns(), 2);
        QCOMPARE(table->cellAt(1, 0).firstCursorPosition().block().text(), QStringLiteral("1"));
        QCOMPARE(table->cellAt(1, 1).firstCursorPosition().block().text(), QStringLiteral("2"));

        editor.undo();
        QVERIFY(editor.toPlainText().isEmpty());
    }

    void noteMarkdownExportsBlocksAndInlineFormatting()
    {
        NoteEditor editor;
        editor.resize(500, 400);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, QStringLiteral(
            "# 标题\n\n"
            "**粗体** 与 [链接](https://example.com)\n\n"
            "- 甲\n- 乙\n\n"
            "> 引用\n\n"
            "- [ ] 待办\n- [x] 完成\n\n"
            "| 名称 | 值 |\n| --- | --- |\n| A | 1 |\n\n"
            "```cpp\nint x = 1;\n```\n\n"
            "---"));
        QCOMPARE(editor.noteMarkdown(), QStringLiteral(
            "# 标题\n\n"
            "**粗体** 与 [链接](https://example.com)\n\n"
            "- 甲\n- 乙\n\n"
            "> 引用\n\n"
            "- [ ] 待办\n- [x] 完成\n\n"
            "| 名称 | 值 |\n| --- | --- |\n| A | 1 |\n\n"
            "```\nint x = 1;\n```\n\n"
            "---"));

        NoteEditor ordered;
        ordered.resize(400, 300);
        ordered.show();
        paste(ordered, QStringLiteral("1. 一\n2. 二"));
        QCOMPARE(ordered.noteMarkdown(), QStringLiteral("1. 一\n2. 二"));

        NoteEditor nested;
        nested.resize(400, 300);
        nested.show();
        paste(nested, QStringLiteral("- 父\n- 子"));
        moveCursorToBlock(nested, 1);
        QTest::keyClick(&nested, Qt::Key_Tab);
        QCOMPARE(nested.noteMarkdown(), QStringLiteral("- 父\n    - 子"));

        NoteEditor inlineEditor;
        inlineEditor.resize(500, 300);
        inlineEditor.setPlainText(QStringLiteral("粗体 斜体 删除 下划线 链接"));
        for (int start : {0, 3, 6, 9, 13}) {
            const int length = start == 9 ? 3 : 2;
            QTextCursor cursor(inlineEditor.document());
            cursor.setPosition(start);
            cursor.setPosition(start + length, QTextCursor::KeepAnchor);
            inlineEditor.setTextCursor(cursor);
            switch (start) {
            case 0: inlineEditor.toggleBold(); break;
            case 3: inlineEditor.toggleItalic(); break;
            case 6: inlineEditor.toggleStrike(); break;
            case 9: inlineEditor.toggleUnderline(); break;
            case 13: {
                QTextCharFormat link;
                link.setAnchor(true);
                link.setAnchorHref(QStringLiteral("https://example.com"));
                link.setForeground(Theme::notePalette(NoteColor::Yellow).link);
                link.setFontUnderline(true);
                cursor.mergeCharFormat(link);
                break;
            }
            default: break;
            }
        }
        QCOMPARE(inlineEditor.noteMarkdown(),
                 QStringLiteral("**粗体** *斜体* ~~删除~~ <u>下划线</u> "
                                "[链接](https://example.com)"));

        NoteEditor codeEditor;
        codeEditor.resize(400, 300);
        codeEditor.show();
        codeEditor.setEditing(true);
        codeEditor.setPlainText(QStringLiteral("前 代码 后"));
        QTextCursor codeSelection(codeEditor.document());
        codeSelection.setPosition(2);
        codeSelection.setPosition(4, QTextCursor::KeepAnchor);
        codeEditor.setTextCursor(codeSelection);
        codeEditor.toggleInlineCode();
        QCOMPARE(codeEditor.noteMarkdown(), QStringLiteral("前 `代码` 后"));
    }

    void noteMarkdownExportsImageSoftBreakAndFoldedTodos()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString imagePath = directory.path() + QStringLiteral("/image.png");
        QImage image(20, 20, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(imagePath));
        NoteEditor imageEditor;
        imageEditor.resize(400, 300);
        imageEditor.show();
        imageEditor.insertImagePath(imagePath);
        QCOMPARE(imageEditor.noteMarkdown(),
                 QStringLiteral("![](%1)").arg(imagePath));

        NoteEditor softEditor;
        softEditor.resize(400, 300);
        softEditor.show();
        softEditor.setEditing(true);
        softEditor.setFocus();
        softEditor.setPlainText(QStringLiteral("第一行"));
        QTextCursor end = softEditor.textCursor();
        end.movePosition(QTextCursor::End);
        softEditor.setTextCursor(end);
        QTest::keyClick(&softEditor, Qt::Key_Return, Qt::ShiftModifier);
        typeText(&softEditor, QStringLiteral("第二行"));
        QCOMPARE(softEditor.noteMarkdown(), QStringLiteral("第一行  \n第二行"));

        NoteEditor softHeading;
        softHeading.resize(400, 300);
        softHeading.show();
        softHeading.setEditing(true);
        softHeading.setFocus();
        softHeading.setPlainText(QStringLiteral("第一行"));
        QTextCursor softEnd = softHeading.textCursor();
        softEnd.movePosition(QTextCursor::End);
        softHeading.setTextCursor(softEnd);
        QTest::keyClick(&softHeading, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClicks(&softHeading, QStringLiteral("# "));
        typeText(&softHeading, QStringLiteral("标题"));
        QCOMPARE(softHeading.noteMarkdown(), QStringLiteral("第一行  \n\\# 标题"));

        NoteEditor softOrdered;
        softOrdered.resize(400, 300);
        softOrdered.show();
        softOrdered.setEditing(true);
        softOrdered.setFocus();
        softOrdered.setPlainText(QStringLiteral("第一行"));
        softEnd = softOrdered.textCursor();
        softEnd.movePosition(QTextCursor::End);
        softOrdered.setTextCursor(softEnd);
        QTest::keyClick(&softOrdered, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClicks(&softOrdered, QStringLiteral("1. "));
        typeText(&softOrdered, QStringLiteral("说明"));
        QCOMPARE(softOrdered.noteMarkdown(), QStringLiteral("第一行  \n1\\. 说明"));

        NoteEditor todoEditor;
        todoEditor.resize(400, 300);
        todoEditor.show();
        todoEditor.setEditing(true);
        todoEditor.setFocus();
        todoEditor.setPlainText(QStringLiteral("☐ 父\n☐ 子\n普通"));
        setLevel(todoEditor, 1, 1);
        moveCursorToBlock(todoEditor, 0);
        QTest::keyClick(&todoEditor, Qt::Key_Period, Qt::ControlModifier);
        QVERIFY(!todoEditor.document()->findBlockByNumber(1).isVisible());
        QCOMPARE(todoEditor.noteMarkdown(),
                 QStringLiteral("- [ ] 父\n    - [ ] 子\n\n普通"));
    }

    void noteMarkdownEscapesEdgeCases()
    {
        NoteEditor empty;
        QVERIFY(empty.noteMarkdown().isEmpty());

        NoteEditor blockStart;
        blockStart.resize(400, 300);
        blockStart.setPlainText(QStringLiteral("2. 说明\n2) 说明\n---"));
        QCOMPARE(blockStart.noteMarkdown(),
                 QStringLiteral("2\\. 说明\n\n2\\) 说明\n\n\\---"));

        NoteEditor boldWithSpace;
        boldWithSpace.resize(400, 300);
        boldWithSpace.setPlainText(QStringLiteral("粗体 "));
        boldWithSpace.selectAll();
        boldWithSpace.toggleBold();
        QCOMPARE(boldWithSpace.noteMarkdown(), QStringLiteral("**粗体** "));

        NoteEditor quoteMarker;
        quoteMarker.resize(400, 300);
        quoteMarker.setPlainText(QStringLiteral("2. 说明"));
        QTextCursor quoteCursor(quoteMarker.document()->firstBlock());
        quoteMarker.setTextCursor(quoteCursor);
        quoteMarker.toggleQuote();
        QCOMPARE(quoteMarker.noteMarkdown(), QStringLiteral("> 2\\. 说明"));

        NoteEditor headingBreak;
        headingBreak.resize(400, 300);
        headingBreak.show();
        headingBreak.setEditing(true);
        headingBreak.setFocus();
        QTest::keyClicks(&headingBreak, QStringLiteral("#"));
        QTest::keyClick(&headingBreak, Qt::Key_Space);
        typeText(&headingBreak, QStringLiteral("第一行"));
        QTest::keyClick(&headingBreak, Qt::Key_Return, Qt::ShiftModifier);
        typeText(&headingBreak, QStringLiteral("第二行"));
        QCOMPARE(headingBreak.noteMarkdown(), QStringLiteral("# 第一行<br>第二行"));

        NoteEditor tableEditor;
        tableEditor.resize(400, 300);
        tableEditor.show();
        tableEditor.insertTable(2, 2);
        QTextTable *table = findTable(tableEditor);
        QVERIFY(table);
        QTextCursor c00 = table->cellAt(0, 0).firstCursorPosition();
        c00.insertText(QStringLiteral("A|B"));
        c00.insertBlock();
        c00.insertText(QStringLiteral("第二行"));
        table->cellAt(0, 1).firstCursorPosition().insertText(QStringLiteral("H2"));
        table->cellAt(1, 0).firstCursorPosition().insertText(QStringLiteral("1"));
        table->cellAt(1, 1).firstCursorPosition().insertText(QStringLiteral("2"));
        QTextCursor headerRight = table->cellAt(0, 1).firstCursorPosition();
        QTextBlockFormat headerFormat = headerRight.blockFormat();
        headerFormat.setAlignment(Qt::AlignHCenter);
        headerRight.setBlockFormat(headerFormat);
        const QString tableMarkdown = tableEditor.noteMarkdown();
        QVERIFY(tableMarkdown.contains(QStringLiteral("| A\\|B<br>第二行 | H2 |")));
        QVERIFY(tableMarkdown.contains(QStringLiteral("| --- | :---: |")));
        QVERIFY(tableMarkdown.contains(QStringLiteral("| 1 | 2 |")));

        NoteEditor tailMarker;
        tailMarker.resize(400, 300);
        tailMarker.setPlainText(QStringLiteral("-"));
        QCOMPARE(tailMarker.noteMarkdown(), QStringLiteral("\\-"));
        tailMarker.setPlainText(QStringLiteral("+"));
        QCOMPARE(tailMarker.noteMarkdown(), QStringLiteral("\\+"));
        tailMarker.setPlainText(QStringLiteral("1."));
        QCOMPARE(tailMarker.noteMarkdown(), QStringLiteral("1\\."));
        tailMarker.setPlainText(QStringLiteral("~~x~~"));
        QCOMPARE(tailMarker.noteMarkdown(), QStringLiteral("\\~\\~x\\~\\~"));

        NoteEditor listMarker;
        listMarker.resize(400, 300);
        listMarker.show();
        paste(listMarker, QStringLiteral("- 2. 说明"));
        QCOMPARE(listMarker.noteMarkdown(), QStringLiteral("- 2\\. 说明"));

        NoteEditor todoMarker;
        todoMarker.resize(400, 300);
        todoMarker.show();
        paste(todoMarker, QStringLiteral("- [ ] + 说明"));
        QCOMPARE(todoMarker.noteMarkdown(), QStringLiteral("- [ ] \\+ 说明"));

        NoteEditor listBreak;
        listBreak.resize(400, 300);
        listBreak.show();
        listBreak.setEditing(true);
        listBreak.setFocus();
        paste(listBreak, QStringLiteral("- 项目"));
        QTextCursor listEnd = listBreak.textCursor();
        listEnd.movePosition(QTextCursor::End);
        listBreak.setTextCursor(listEnd);
        QTest::keyClick(&listBreak, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClicks(&listBreak, QStringLiteral("2. "));
        typeText(&listBreak, QStringLiteral("续行"));
        QCOMPARE(listBreak.noteMarkdown(), QStringLiteral("- 项目  \n  2\\. 续行"));
    }

    void replaceSelectionWithMarkdownIsSingleUndo()
    {
        NoteEditor editor;
        editor.resize(460, 320);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        editor.setPlainText(QStringLiteral("旧内容"));
        QTextCursor selection(editor.document());
        selection.select(QTextCursor::Document);
        editor.setTextCursor(selection);

        editor.replaceSelectionWithMarkdown(QStringLiteral("- **第一项**\n- 第二项"));
        QVERIFY(editor.toPlainText().contains(QStringLiteral("第一项")));
        QVERIFY(editor.toPlainText().contains(QStringLiteral("第二项")));
        QVERIFY(!editor.toPlainText().contains(QStringLiteral("旧内容")));
        QVERIFY(editor.document()->availableUndoSteps() >= 1);

        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("旧内容"));
    }

    void pasteMarkdownConvertsQuoteTodoAndCode()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        paste(editor, QStringLiteral("> 引用\n[ ] 任务\n```\nlet x = 1;\n```"));

        const QTextDocument *document = editor.document();
        QCOMPARE(document->blockCount(), 3);
        QCOMPARE(document->findBlockByNumber(0).blockFormat().leftMargin(), 10.0); // quote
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
        QCOMPARE(editor.textCursor().blockFormat().leftMargin(), 10.0);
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
        QCOMPARE(cursor.charFormat().fontPointSize(), qRound(20 * 28.0 / 15.0));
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
        format.setLeftMargin(12 + level * 30);
        cursor.setBlockFormat(format);
    }

    static void moveCursorToBlock(NoteEditor &editor, int blockNumber)
    {
        QTextCursor cursor(editor.document()->findBlockByNumber(blockNumber));
        editor.setTextCursor(cursor);
    }

    void autoSpaceBetweenChineseAndLatin()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();

        typeText(&editor, QStringLiteral("中文"));
        QTest::keyClicks(&editor, QStringLiteral("abc"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文 abc"));

        // Existing spaces and consecutive characters of the same script do
        // not add another space.
        QTest::keyClicks(&editor, QStringLiteral(" def"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文 abc def"));
        typeText(&editor, QStringLiteral("中文"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文 abc def 中文"));

        // The space is inserted at the caret, including in the middle of a line.
        editor.setPlainText(QStringLiteral("中文abc"));
        QTextCursor middle(editor.document());
        middle.setPosition(2);
        editor.setTextCursor(middle);
        QTest::keyClicks(&editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文 xabc"));

        // Key input and IME commits are each one undo step with the space.
        editor.setPlainText(QStringLiteral("中文"));
        QTextCursor end(editor.document());
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        QTest::keyClicks(&editor, QStringLiteral("a"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文 a"));
        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文"));
        editor.redo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文 a"));

        editor.setPlainText(QStringLiteral("abc"));
        end = editor.textCursor();
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        commitImeText(&editor, QStringLiteral("中文"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc 中文"));
        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc"));
        editor.redo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc 中文"));

        editor.setPlainText(QStringLiteral("中文"));
        end = editor.textCursor();
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        commitImeText(&editor, QStringLiteral("abc"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文 abc"));

        // An in-progress preedit does not add a space until it is committed.
        editor.setPlainText(QStringLiteral("abc"));
        end = editor.textCursor();
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        QInputMethodEvent preedit(QStringLiteral("zhong"), {});
        QApplication::sendEvent(&editor, &preedit);
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc"));
        QInputMethodEvent longerPreedit(QStringLiteral("zhongwen"), {});
        QApplication::sendEvent(&editor, &longerPreedit);
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc"));
        commitImeText(&editor, QStringLiteral("中文"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc 中文"));
        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc"));
        editor.redo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc 中文"));

        // Supplementary-plane Han characters are surrogate pairs in UTF-16.
        editor.setPlainText(QStringLiteral("abc"));
        end = editor.textCursor();
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        commitImeText(&editor, QStringLiteral("𠮷"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc 𠮷"));
        QTest::keyClicks(&editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("abc 𠮷 x"));

        // Replacing a selection stays literal; no space is injected.
        editor.setPlainText(QStringLiteral("中文abc"));
        QTextCursor selection(editor.document());
        selection.setPosition(2);
        selection.setPosition(5, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        QTest::keyClicks(&editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文x"));
    }

    void autoSpaceSkipsCodeBlocks()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        editor.setPlainText(QStringLiteral("中文"));
        QTextCursor end(editor.document());
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        editor.toggleCodeBlock();
        QTest::keyClicks(&editor, QStringLiteral("abc"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文abc"));

        NoteEditor imeEditor;
        imeEditor.resize(500, 300);
        imeEditor.show();
        imeEditor.setEditing(true);
        imeEditor.setFocus();
        imeEditor.setPlainText(QStringLiteral("abc"));
        end = imeEditor.textCursor();
        end.movePosition(QTextCursor::End);
        imeEditor.setTextCursor(end);
        imeEditor.toggleCodeBlock();
        commitImeText(&imeEditor, QStringLiteral("中文"));
        QCOMPARE(imeEditor.toPlainText(), QStringLiteral("abc中文"));

        NoteEditor inlineEditor;
        inlineEditor.resize(500, 300);
        inlineEditor.show();
        inlineEditor.setEditing(true);
        inlineEditor.setFocus();
        inlineEditor.setPlainText(QStringLiteral("中文"));
        inlineEditor.selectAll();
        inlineEditor.toggleInlineCode();
        QCOMPARE(inlineEditor.toPlainText(), QStringLiteral(" 中文 "));
        end = QTextCursor(inlineEditor.document());
        end.setPosition(3);
        inlineEditor.setTextCursor(end);
        QTest::keyClicks(&inlineEditor, QStringLiteral("abc"));
        QCOMPARE(inlineEditor.toPlainText(), QStringLiteral(" 中文 abc "));
        QVERIFY(inlineEditor.currentCharFormat().fontFixedPitch());
        QVERIFY(!charIsInlineCode(inlineEditor, 0));
        for (int i = 1; i < inlineEditor.toPlainText().size() - 1; ++i)
            QVERIFY(charIsInlineCode(inlineEditor, i));
        QVERIFY(!charIsInlineCode(inlineEditor, inlineEditor.toPlainText().size() - 1));

        NoteEditor inlineImeEditor;
        inlineImeEditor.resize(500, 300);
        inlineImeEditor.show();
        inlineImeEditor.setEditing(true);
        inlineImeEditor.setFocus();
        inlineImeEditor.setPlainText(QStringLiteral("abc"));
        inlineImeEditor.selectAll();
        inlineImeEditor.toggleInlineCode();
        QCOMPARE(inlineImeEditor.toPlainText(), QStringLiteral(" abc "));
        end = QTextCursor(inlineImeEditor.document());
        end.setPosition(4);
        inlineImeEditor.setTextCursor(end);
        commitImeText(&inlineImeEditor, QStringLiteral("中文"));
        QCOMPARE(inlineImeEditor.toPlainText(), QStringLiteral(" abc 中文 "));
        QVERIFY(inlineImeEditor.currentCharFormat().fontFixedPitch());
        QVERIFY(!charIsInlineCode(inlineImeEditor, 0));
        for (int i = 1; i < inlineImeEditor.toPlainText().size() - 1; ++i)
            QVERIFY(charIsInlineCode(inlineImeEditor, i));
        QVERIFY(!charIsInlineCode(inlineImeEditor, inlineImeEditor.toPlainText().size() - 1));
    }

    void inlineCodeExitBoundaryResetsTypingFormat()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        QApplication::processEvents();
        editor.setEditing(true);
        editor.setFocus();
        editor.setPlainText(QStringLiteral("code"));
        QTextCursor selection(editor.document());
        selection.setPosition(0);
        selection.setPosition(4, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        editor.toggleInlineCode();
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code "));
        QCOMPARE(editor.textCursor().selectedText(), QStringLiteral("code"));
        QVERIFY(editor.currentCharFormat().fontFixedPitch());
        QVERIFY(!charIsInlineCode(editor, 0));
        for (int i = 1; i <= 4; ++i)
            QVERIFY(charIsInlineCode(editor, i));
        QVERIFY(!charIsInlineCode(editor, 5));

        // Protected spaces cannot be deleted from either side or by selection.
        QTextCursor cursor(editor.document());
        cursor.setPosition(1);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Backspace);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code "));
        cursor.setPosition(0);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Delete);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code "));
        cursor.setPosition(5);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Delete);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code "));
        cursor.setPosition(6);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Backspace);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code "));
        cursor.setPosition(0);
        cursor.setPosition(1, QTextCursor::KeepAnchor);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Delete);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code "));

        // Right at the end of inline code moves past the trailing space.
        cursor = QTextCursor(editor.document());
        cursor.setPosition(5);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Right);
        QCOMPARE(editor.textCursor().position(), 6);
        QVERIFY(!editor.currentCharFormat().fontFixedPitch());
        QTest::keyClicks(&editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code x"));
        QVERIFY(!charIsInlineCode(editor, 6));
        for (int i = 1; i <= 4; ++i)
            QVERIFY(charIsInlineCode(editor, i));

        // Clicking blank space to the right of the inline code also exits.
        NoteEditor clickEditor;
        clickEditor.resize(500, 300);
        clickEditor.show();
        QApplication::processEvents();
        clickEditor.setEditing(true);
        clickEditor.setFocus();
        clickEditor.setPlainText(QStringLiteral("code"));
        selection = QTextCursor(clickEditor.document());
        selection.setPosition(0);
        selection.setPosition(4, QTextCursor::KeepAnchor);
        clickEditor.setTextCursor(selection);
        clickEditor.toggleInlineCode();
        QTextCursor clickEnd(clickEditor.document());
        clickEnd.setPosition(6);
        const QRect caret = clickEditor.cursorRect(clickEnd);
        QTest::mouseClick(clickEditor.viewport(), Qt::LeftButton, Qt::NoModifier,
                          QPoint(caret.left() + 20, caret.center().y()));
        QApplication::processEvents();
        QCOMPARE(clickEditor.toPlainText(), QStringLiteral(" code "));
        QVERIFY(!clickEditor.currentCharFormat().fontFixedPitch());
        QTest::keyClicks(&clickEditor, QStringLiteral("y"));
        QCOMPARE(clickEditor.toPlainText(), QStringLiteral(" code y"));
        QVERIFY(!charIsInlineCode(clickEditor, 6));
        for (int i = 1; i <= 4; ++i)
            QVERIFY(charIsInlineCode(clickEditor, i));

        // Toggling inline code off removes the auto-inserted separators.
        NoteEditor toggleEditor;
        toggleEditor.resize(500, 300);
        toggleEditor.show();
        QApplication::processEvents();
        toggleEditor.setEditing(true);
        toggleEditor.setFocus();
        toggleEditor.setPlainText(QStringLiteral("code"));
        selection = QTextCursor(toggleEditor.document());
        selection.setPosition(0);
        selection.setPosition(4, QTextCursor::KeepAnchor);
        toggleEditor.setTextCursor(selection);
        toggleEditor.toggleInlineCode();
        QCOMPARE(toggleEditor.toPlainText(), QStringLiteral(" code "));
        toggleEditor.toggleInlineCode();
        QCOMPARE(toggleEditor.toPlainText(), QStringLiteral("code"));
        for (int i = 0; i < 4; ++i)
            QVERIFY(!charIsInlineCode(toggleEditor, i));

        // Toggling and its separator edits undo and redo as one step.
        NoteEditor undoEditor;
        undoEditor.resize(500, 300);
        undoEditor.show();
        QApplication::processEvents();
        undoEditor.setEditing(true);
        undoEditor.setFocus();
        undoEditor.setPlainText(QStringLiteral("code"));
        selection = QTextCursor(undoEditor.document());
        selection.setPosition(0);
        selection.setPosition(4, QTextCursor::KeepAnchor);
        undoEditor.setTextCursor(selection);
        undoEditor.toggleInlineCode();
        QCOMPARE(undoEditor.toPlainText(), QStringLiteral(" code "));
        undoEditor.undo();
        QCOMPARE(undoEditor.toPlainText(), QStringLiteral("code"));
        undoEditor.redo();
        QCOMPARE(undoEditor.toPlainText(), QStringLiteral(" code "));

        // Typing with inline-code typing format inserts separators and keeps
        // the caret inside the code span.
        NoteEditor typingEditor;
        typingEditor.resize(500, 300);
        typingEditor.show();
        QApplication::processEvents();
        typingEditor.setEditing(true);
        typingEditor.setFocus();
        typingEditor.setPlainText(QString());
        typingEditor.toggleInlineCode();
        QTest::keyClicks(&typingEditor, QStringLiteral("abc"));
        QCOMPARE(typingEditor.toPlainText(), QStringLiteral(" abc "));
        QVERIFY(typingEditor.currentCharFormat().fontFixedPitch());
        QVERIFY(!charIsInlineCode(typingEditor, 0));
        for (int i = 1; i <= 3; ++i)
            QVERIFY(charIsInlineCode(typingEditor, i));
        QVERIFY(!charIsInlineCode(typingEditor, 4));

        // Loading HTML with inline code restores the forced separators.
        NoteEditor legacy;
        legacy.resize(500, 300);
        QTextDocument source;
        QTextCharFormat codeFormat;
        codeFormat.setFontFamilies(Theme::codeFontFamilies());
        codeFormat.setFontFixedPitch(true);
        codeFormat.setBackground(QColor(0, 0, 0, 1));
        QTextCursor sourceCursor(&source);
        sourceCursor.insertText(QStringLiteral("code"), codeFormat);
        legacy.loadHtml(source.toHtml());
        QCOMPARE(legacy.toPlainText(), QStringLiteral(" code "));
    }

    void inlineCodeForcedSpacesEditing()
    {
        // Typing Markdown inline code converts the markers without corrupting
        // the code text or leaving a closing backtick behind.
        NoteEditor markdownEditor;
        markdownEditor.resize(500, 300);
        markdownEditor.show();
        QApplication::processEvents();
        markdownEditor.setEditing(true);
        markdownEditor.setFocus();
        QTest::keyClicks(&markdownEditor, QStringLiteral("`code`"));
        QCOMPARE(markdownEditor.toPlainText(), QStringLiteral(" code "));
        QVERIFY(!charIsInlineCode(markdownEditor, 0));
        for (int i = 1; i <= 4; ++i)
            QVERIFY(charIsInlineCode(markdownEditor, i));
        QVERIFY(!charIsInlineCode(markdownEditor, 5));

        // Spaces inside inline code are content and remain deletable.
        NoteEditor innerEditor;
        innerEditor.resize(500, 300);
        innerEditor.show();
        QApplication::processEvents();
        innerEditor.setEditing(true);
        innerEditor.setFocus();
        innerEditor.setPlainText(QStringLiteral("a b"));
        innerEditor.selectAll();
        innerEditor.toggleInlineCode();
        QCOMPARE(innerEditor.toPlainText(), QStringLiteral(" a b "));
        QTextCursor inner(innerEditor.document());
        inner.setPosition(3);
        innerEditor.setTextCursor(inner);
        QTest::keyClick(&innerEditor, Qt::Key_Backspace);
        QCOMPARE(innerEditor.toPlainText(), QStringLiteral(" ab "));
        QVERIFY(charIsInlineCode(innerEditor, 1));
        QVERIFY(charIsInlineCode(innerEditor, 2));
        QVERIFY(!charIsInlineCode(innerEditor, 0));
        QVERIFY(!charIsInlineCode(innerEditor, 3));

        // Deleting the whole inline code run removes auto separators too.
        NoteEditor deleteEditor;
        deleteEditor.resize(500, 300);
        deleteEditor.show();
        QApplication::processEvents();
        deleteEditor.setEditing(true);
        deleteEditor.setFocus();
        deleteEditor.setPlainText(QStringLiteral("a"));
        deleteEditor.selectAll();
        deleteEditor.toggleInlineCode();
        QCOMPARE(deleteEditor.toPlainText(), QStringLiteral(" a "));
        QTest::keyClick(&deleteEditor, Qt::Key_Delete);
        QVERIFY(deleteEditor.toPlainText().isEmpty());

        // Enter at the end of inline code leaves no orphan separator space in
        // the new paragraph.
        NoteEditor enterEditor;
        enterEditor.resize(500, 300);
        enterEditor.show();
        QApplication::processEvents();
        enterEditor.setEditing(true);
        enterEditor.setFocus();
        enterEditor.setPlainText(QString());
        enterEditor.toggleInlineCode();
        QTest::keyClicks(&enterEditor, QStringLiteral("abc"));
        QCOMPARE(enterEditor.toPlainText(), QStringLiteral(" abc "));
        QTest::keyClick(&enterEditor, Qt::Key_Return);
        QTest::keyClicks(&enterEditor, QStringLiteral("x"));
        QCOMPARE(enterEditor.toPlainText(), QStringLiteral(" abc \nx"));

        // Pasting Markdown inline code and its separators undo as one step.
        NoteEditor pasteEditor;
        pasteEditor.resize(500, 300);
        pasteEditor.show();
        paste(pasteEditor, QStringLiteral("`code`"));
        QCOMPARE(pasteEditor.toPlainText(), QStringLiteral(" code "));
        pasteEditor.undo();
        QVERIFY(pasteEditor.toPlainText().isEmpty());
        pasteEditor.redo();
        QCOMPARE(pasteEditor.toPlainText(), QStringLiteral(" code "));

        // Cutting a protected separator leaves the document unchanged.
        QTextCursor cutSelection(pasteEditor.document());
        cutSelection.setPosition(0);
        cutSelection.setPosition(1, QTextCursor::KeepAnchor);
        pasteEditor.setTextCursor(cutSelection);
        QTest::keyClick(&pasteEditor, Qt::Key_X, Qt::ControlModifier);
        QCOMPARE(pasteEditor.toPlainText(), QStringLiteral(" code "));

        // The separator marker must not leak into ordinary typing after the
        // trailing space when moving with Right or clicking past it.
        NoteEditor rightEditor;
        rightEditor.resize(500, 300);
        rightEditor.show();
        QApplication::processEvents();
        rightEditor.setEditing(true);
        rightEditor.setFocus();
        rightEditor.setPlainText(QStringLiteral("code"));
        rightEditor.selectAll();
        rightEditor.toggleInlineCode();
        QTextCursor rightEnd(rightEditor.document());
        rightEnd.setPosition(5);
        rightEditor.setTextCursor(rightEnd);
        QTest::keyClick(&rightEditor, Qt::Key_Right);
        QCOMPARE(rightEditor.textCursor().position(), 6);
        QTest::keyClicks(&rightEditor, QStringLiteral("x y"));
        QCOMPARE(rightEditor.toPlainText(), QStringLiteral(" code x y"));

        NoteEditor clickSpaceEditor;
        clickSpaceEditor.resize(500, 300);
        clickSpaceEditor.show();
        QApplication::processEvents();
        clickSpaceEditor.setEditing(true);
        clickSpaceEditor.setFocus();
        clickSpaceEditor.setPlainText(QStringLiteral("code"));
        clickSpaceEditor.selectAll();
        clickSpaceEditor.toggleInlineCode();
        QTextCursor blankEnd(clickSpaceEditor.document());
        blankEnd.setPosition(6);
        const QRect blankCaret = clickSpaceEditor.cursorRect(blankEnd);
        QTest::mouseClick(clickSpaceEditor.viewport(), Qt::LeftButton, Qt::NoModifier,
                          QPoint(blankCaret.left() + 20, blankCaret.center().y()));
        QApplication::processEvents();
        QTest::keyClicks(&clickSpaceEditor, QStringLiteral("x y"));
        QCOMPARE(clickSpaceEditor.toPlainText(), QStringLiteral(" code x y"));

        NoteEditor enterSpaceEditor;
        enterSpaceEditor.resize(500, 300);
        enterSpaceEditor.show();
        QApplication::processEvents();
        enterSpaceEditor.setEditing(true);
        enterSpaceEditor.setFocus();
        enterSpaceEditor.setPlainText(QString());
        enterSpaceEditor.toggleInlineCode();
        QTest::keyClicks(&enterSpaceEditor, QStringLiteral("abc"));
        QTest::keyClick(&enterSpaceEditor, Qt::Key_Return);
        QTest::keyClicks(&enterSpaceEditor, QStringLiteral(" x"));
        QCOMPARE(enterSpaceEditor.toPlainText(), QStringLiteral(" abc \n x"));

        // Selecting code plus the trailing separator and using non-edit keys
        // must not modify document text or inline code formatting.
        NoteEditor selectionEditor;
        selectionEditor.resize(500, 300);
        selectionEditor.show();
        QApplication::processEvents();
        selectionEditor.setEditing(true);
        selectionEditor.setFocus();
        selectionEditor.setPlainText(QStringLiteral("code"));
        selectionEditor.selectAll();
        selectionEditor.toggleInlineCode();
        QTextCursor selectionWithSpace(selectionEditor.document());
        selectionWithSpace.setPosition(1);
        selectionWithSpace.setPosition(6, QTextCursor::KeepAnchor);
        selectionEditor.setTextCursor(selectionWithSpace);
        const QString selectionHtml = selectionEditor.noteHtml();
        QTest::keyClick(&selectionEditor, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(selectionEditor.noteHtml(), selectionHtml);
        QCOMPARE(selectionEditor.toPlainText(), QStringLiteral(" code "));
        for (int i = 1; i <= 4; ++i)
            QVERIFY(charIsInlineCode(selectionEditor, i));
        QTest::keyClick(&selectionEditor, Qt::Key_B, Qt::ControlModifier);
        QCOMPARE(selectionEditor.toPlainText(), QStringLiteral(" code "));
        for (int i = 1; i <= 4; ++i)
            QVERIFY(charIsInlineCode(selectionEditor, i));
        QTest::keyClick(&selectionEditor, Qt::Key_Backspace);
        QVERIFY(selectionEditor.toPlainText().isEmpty());

        // Inserting a horizontal rule while a protected separator is selected
        // restores the separator around the remaining inline code.
        NoteEditor ruleEditor;
        ruleEditor.resize(500, 300);
        ruleEditor.show();
        QApplication::processEvents();
        ruleEditor.setEditing(true);
        ruleEditor.setFocus();
        ruleEditor.setPlainText(QStringLiteral("code"));
        ruleEditor.selectAll();
        ruleEditor.toggleInlineCode();
        QTextCursor ruleSelection(ruleEditor.document());
        ruleSelection.setPosition(0);
        ruleSelection.setPosition(1, QTextCursor::KeepAnchor);
        ruleEditor.setTextCursor(ruleSelection);
        ruleEditor.insertHorizontalRule();
        QVERIFY(ruleEditor.toPlainText().contains(QStringLiteral(" code ")));
    }

    void inlineCodePillDoesNotOverlapFollowingText()
    {
        NoteEditor editor;
        editor.resize(400, 200);
        editor.setPlainText(QStringLiteral("code。"));
        editor.show();
        QApplication::processEvents();
        editor.setEditing(true);
        QTextCursor selection(editor.document());
        selection.setPosition(0);
        selection.setPosition(4, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        editor.toggleInlineCode();
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code 。"));
        QApplication::processEvents();
        editor.viewport()->update();
        QApplication::processEvents();

        const QColor paper = Theme::notePalette(NoteColor::Yellow).paper;
        QImage image(editor.viewport()->size(), QImage::Format_ARGB32);
        image.fill(paper);
        editor.viewport()->render(&image);

        const QTextBlock block = editor.document()->firstBlock();
        QVERIFY(block.layout());
        const QTextLine line = block.layout()->lineAt(0);
        QTextFragment fragment;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && it.fragment().charFormat().fontFixedPitch()) {
                fragment = it.fragment();
                break;
            }
        }
        QVERIFY(fragment.isValid());
        const QFontMetricsF codeMetrics(fragment.charFormat().font());
        const QRect lineRect = editor.cursorRect(QTextCursor(block));
        QTextCursor codeEnd(block);
        codeEnd.setPosition(fragment.position() + fragment.length());
        QTextCursor periodStart(block);
        periodStart.setPosition(fragment.position() + fragment.length() + 1);
        const qreal pillRight = editor.cursorRect(codeEnd).x() + 5.0;
        QVERIFY2(pillRight <= editor.cursorRect(periodStart).x(),
                 "pill padding must stay inside the forced separator space");
        const qreal pillHeight = QFontInfo(Theme::editorFont(11)).pixelSize() + 4.0;
        const qreal codeCenter = lineRect.top() + line.ascent()
            + (codeMetrics.descent() - codeMetrics.ascent()) / 2.0;
        const int sampleY = qRound(codeCenter - pillHeight / 2.0 + 3.0);
        const int periodX = editor.cursorRect(periodStart).x();
        // Sample the gap between the painted pill's edge and the following
        // punctuation position. The punctuation glyph's left side bearing is
        // font-specific, so only the layout gap is guaranteed to be paper.
        const int firstGapX = qFloor(pillRight) + 1;
        for (int x = firstGapX; x <= periodX; ++x) {
            QVERIFY(x >= 0 && x < image.width());
            const QColor pixel = image.pixelColor(x, sampleY);
            QVERIFY2(qAbs(pixel.red() - paper.red()) <= 4
                         && qAbs(pixel.green() - paper.green()) <= 4
                         && qAbs(pixel.blue() - paper.blue()) <= 4,
                     qPrintable(QStringLiteral("pill overlaps following text at x=%1, pixel=(%2,%3,%4)")
                                    .arg(x).arg(pixel.red()).arg(pixel.green()).arg(pixel.blue())));
        }
    }

    void autoSpaceRespectsReadOnly()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("中文"));
        editor.setEditing(false);
        commitImeText(&editor, QStringLiteral("abc"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("中文"));
    }

    void autoSpaceAfterUrlKeepsAnchor()
    {
        const QString url = QStringLiteral("https://example.com");
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, url);
        QTextCursor end = editor.textCursor();
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        commitImeText(&editor, QStringLiteral("中文"));
        QCOMPARE(editor.toPlainText(), url + QStringLiteral(" 中文"));
        for (int i = 0; i < url.size(); ++i) {
            QTextCursor probe(editor.document());
            probe.setPosition(i + 1);
            QVERIFY(probe.charFormat().isAnchor());
        }
        for (int i = url.size(); i < editor.toPlainText().size(); ++i) {
            QTextCursor probe(editor.document());
            probe.setPosition(i + 1);
            QVERIFY(!probe.charFormat().isAnchor());
        }
        editor.undo();
        QCOMPARE(editor.toPlainText(), url);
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

    static int listIndentAt(const NoteEditor &editor, int blockNumber)
    {
        const QTextBlock block = editor.document()->findBlockByNumber(blockNumber);
        return block.textList() ? block.textList()->format().indent() : 0;
    }

    void listTabIndentsAndShiftTabOutdents()
    {
        for (const QString &markdown : {QStringLiteral("- one\n- two\n- three"),
                                        QStringLiteral("1. one\n2. two\n3. three")}) {
            NoteEditor editor;
            editor.resize(400, 300);
            editor.show();
            editor.setEditing(true);
            editor.setFocus();
            paste(editor, markdown);
            QVERIFY(editor.document()->findBlockByNumber(0).textList());
            QCOMPARE(listIndentAt(editor, 0), 1);
            QCOMPARE(listIndentAt(editor, 1), 1);
            QCOMPARE(editor.document()->findBlockByNumber(1).textList(),
                     editor.document()->findBlockByNumber(0).textList());

            moveCursorToBlock(editor, 1);
            QTest::keyClick(&editor, Qt::Key_Tab);
            QCOMPARE(listIndentAt(editor, 0), 1);
            QCOMPARE(listIndentAt(editor, 1), 2);
            QCOMPARE(listIndentAt(editor, 2), 1);
            QVERIFY(editor.document()->findBlockByNumber(1).textList()
                    != editor.document()->findBlockByNumber(0).textList());
            QCOMPARE(editor.document()->findBlockByNumber(2).textList(),
                     editor.document()->findBlockByNumber(0).textList());
            QCOMPARE(editor.toPlainText(), QStringLiteral("one\ntwo\nthree"));

            // Undo restores the flat list in one step.
            editor.undo();
            QCOMPARE(listIndentAt(editor, 1), 1);
            QCOMPARE(editor.document()->findBlockByNumber(1).textList(),
                     editor.document()->findBlockByNumber(0).textList());

            moveCursorToBlock(editor, 1);
            QTest::keyClick(&editor, Qt::Key_Tab);
            QCOMPARE(listIndentAt(editor, 1), 2);
            QTest::keyClick(&editor, Qt::Key_Backtab);
            QCOMPARE(listIndentAt(editor, 1), 1);
            QCOMPARE(editor.document()->findBlockByNumber(1).textList(),
                     editor.document()->findBlockByNumber(0).textList());
        }
    }

    void listIndentMovesNestedSubtree()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, QStringLiteral("- a\n- b\n- c\n- d"));
        moveCursorToBlock(editor, 2);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 2), 2);

        moveCursorToBlock(editor, 1);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 0), 1);
        QCOMPARE(listIndentAt(editor, 1), 2);
        QCOMPARE(listIndentAt(editor, 2), 3);
        QCOMPARE(listIndentAt(editor, 3), 1);

        // Whole-subtree indentation is one undo step.
        editor.undo();
        QCOMPARE(listIndentAt(editor, 0), 1);
        QCOMPARE(listIndentAt(editor, 1), 1);
        QCOMPARE(listIndentAt(editor, 2), 2);
        QCOMPARE(listIndentAt(editor, 3), 1);

        moveCursorToBlock(editor, 1);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 1), 2);
        QCOMPARE(listIndentAt(editor, 2), 3);
        QTest::keyClick(&editor, Qt::Key_Backtab);
        QCOMPARE(listIndentAt(editor, 0), 1);
        QCOMPARE(listIndentAt(editor, 1), 1);
        QCOMPARE(listIndentAt(editor, 2), 2);
        QCOMPARE(listIndentAt(editor, 3), 1);
    }

    void listIndentStopsAtMaximumLevel()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("a\nb\nc"));
        QTextListFormat format;
        format.setStyle(QTextListFormat::ListDisc);
        format.setIndent(8);
        QTextCursor first(editor.document()->firstBlock());
        QTextList *outer = first.createList(format);
        QTextBlock second = editor.document()->findBlockByNumber(1);
        outer->add(second);
        QTextCursor third(editor.document()->findBlockByNumber(2));
        QTextListFormat deep = format;
        deep.setIndent(9);
        third.createList(deep);
        // The second block has a level-9 child, so indenting it exceeds the cap.
        moveCursorToBlock(editor, 1);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 1), 8);
        QCOMPARE(listIndentAt(editor, 2), 9);

        NoteEditor maxEditor;
        maxEditor.setPlainText(QStringLiteral("x\ny"));
        QTextCursor mx(maxEditor.document()->firstBlock());
        QTextListFormat maxFormat;
        maxFormat.setStyle(QTextListFormat::ListDisc);
        maxFormat.setIndent(9);
        QTextList *maxList = mx.createList(maxFormat);
        QTextBlock my = maxEditor.document()->findBlockByNumber(1);
        maxList->add(my);
        moveCursorToBlock(maxEditor, 1);
        QTest::keyClick(&maxEditor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(maxEditor, 1), 9);
    }

    void listIndentRespectsTableCellBoundaries()
    {
        NoteEditor editor;
        editor.resize(500, 400);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        editor.insertTable(2, 2);
        QTextTable *table = findTable(editor);
        QVERIFY(table);

        QTextCursor cell = table->cellAt(1, 0).firstCursorPosition();
        cell.insertText(QStringLiteral("a"));
        cell.insertBlock();
        cell.insertText(QStringLiteral("b"));
        QTextListFormat listFormat;
        listFormat.setStyle(QTextListFormat::ListDisc);
        listFormat.setIndent(1);
        QTextCursor first(table->cellAt(1, 0).firstCursorPosition());
        QTextList *cellList = first.createList(listFormat);
        QTextBlock second = table->cellAt(1, 0).firstCursorPosition().block().next();
        cellList->add(second);

        QTextCursor other(table->cellAt(1, 1).firstCursorPosition());
        other.insertText(QStringLiteral("x"));
        QTextList *otherList = other.createList(listFormat);
        QTextBlock otherBlock = table->cellAt(1, 1).firstCursorPosition().block();
        editor.setTextCursor(QTextCursor(otherBlock));
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(otherBlock.textList()->format().indent(), 1);

        QTextListFormat deep = otherList->format();
        deep.setIndent(2);
        otherList->setFormat(deep);
        QTextBlock shifted = table->cellAt(1, 0).firstCursorPosition().block().next();
        editor.setTextCursor(QTextCursor(shifted));
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(table->cellAt(1, 0).firstCursorPosition().block().next()
                     .textList()->format().indent(), 2);
        QCOMPARE(table->cellAt(1, 1).firstCursorPosition().block()
                     .textList()->format().indent(), 2);
    }

    void listTabRequiresPreviousItemAndHandlesTopLevel()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, QStringLiteral("- a\n- b"));
        moveCursorToBlock(editor, 0);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 0), 1);
        QCOMPARE(editor.toPlainText(), QStringLiteral("a\nb"));

        moveCursorToBlock(editor, 1);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 1), 2);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 1), 2);

        moveCursorToBlock(editor, 0);
        QTest::keyClick(&editor, Qt::Key_Backtab);
        QCOMPARE(listIndentAt(editor, 0), 1);
    }

    void listIndentSurvivesHtmlRoundTrip()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, QStringLiteral("- a\n- b"));
        moveCursorToBlock(editor, 1);
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 1), 2);

        NoteEditor restored;
        restored.loadHtml(editor.noteHtml());
        QCOMPARE(listIndentAt(restored, 0), 1);
        QCOMPARE(listIndentAt(restored, 1), 2);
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

    void todoCollapseArrowKeysCrossHiddenSubtree()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setPlainText(QStringLiteral("☐ a\n☐ b\nbelow"));
        setLevel(editor, 1, 1);
        moveCursorToBlock(editor, 0);
        editor.setEditing(true);
        editor.setFocus();
        QApplication::processEvents();

        QTest::keyClick(&editor, Qt::Key_Period, Qt::ControlModifier);
        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());

        const QTextBlock parent = editor.document()->findBlockByNumber(0);
        const QTextBlock below = editor.document()->findBlockByNumber(2);
        const int parentEnd = parent.position() + parent.length() - 1;
        QTextCursor cursor(parent);
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);

        // Right at the end of a folded parent must reach the next visible block.
        QTest::keyClick(&editor, Qt::Key_Right);
        QCOMPARE(editor.textCursor().block(), below);
        QCOMPARE(editor.textCursor().position(), below.position());

        // Left at the start of that block returns to the end of the parent.
        QTest::keyClick(&editor, Qt::Key_Left);
        QCOMPARE(editor.textCursor().block(), parent);
        QCOMPARE(editor.textCursor().position(), parentEnd);

        // Vertical movement still lands on visible blocks only.
        QTest::keyClick(&editor, Qt::Key_Down);
        QCOMPARE(editor.textCursor().block(), below);
        QTest::keyClick(&editor, Qt::Key_Up);
        QCOMPARE(editor.textCursor().block(), parent);

        // Shift+Right keeps selecting across the folded subtree.
        cursor = QTextCursor(parent);
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(cursor);
        QTest::keyClick(&editor, Qt::Key_Right, Qt::ShiftModifier);
        QVERIFY(editor.textCursor().hasSelection());
        QCOMPARE(editor.textCursor().anchor(), parentEnd);
        QCOMPARE(editor.textCursor().position(), below.position());

        // Without a following visible block Right stays on the folded line.
        NoteEditor tail;
        tail.setPlainText(QStringLiteral("☐ a\n☐ b"));
        setLevel(tail, 1, 1);
        moveCursorToBlock(tail, 0);
        QTest::keyClick(&tail, Qt::Key_Period, Qt::ControlModifier);
        QVERIFY(!tail.document()->findBlockByNumber(1).isVisible());
        QTextCursor tailEnd = tail.textCursor();
        tailEnd.movePosition(QTextCursor::EndOfBlock);
        tail.setTextCursor(tailEnd);
        QTest::keyClick(&tail, Qt::Key_Right);
        QCOMPARE(tail.textCursor().block().blockNumber(), 0);
        QCOMPARE(tail.textCursor().position(), 3);
    }

    void arrowKeysMoveAcrossSoftWrappedLines()
    {
        NoteEditor editor;
        editor.resize(300, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        editor.setPlainText(QString(240, QLatin1Char('a')));
        QApplication::processEvents();

        const QTextLayout *layout = editor.document()->firstBlock().layout();
        QVERIFY(layout);
        QVERIFY(layout->lineCount() >= 3);
        const int secondLinePosition = layout->lineAt(1).textStart() + 4;
        const int thirdLinePosition = layout->lineAt(2).textStart() + 4;
        QTextCursor cursor(editor.document());
        cursor.setPosition(secondLinePosition);
        editor.setTextCursor(cursor);
        const int startTop = editor.cursorRect().top();

        QTest::keyClick(&editor, Qt::Key_Down);
        const QTextCursor afterDown = editor.textCursor();
        const int downTop = editor.cursorRect().top();
        QCOMPARE(afterDown.position(), thirdLinePosition);
        QVERIFY(downTop > startTop);

        QTest::keyClick(&editor, Qt::Key_Up);
        QCOMPARE(editor.textCursor().position(), secondLinePosition);
        QVERIFY(editor.cursorRect().top() < downTop);
    }

    void modifiedEnterUndoStaysOneStep()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        editor.setPlainText(QStringLiteral("☐ a"));
        QTextCursor cursor = editor.textCursor();
        cursor.movePosition(QTextCursor::End);
        editor.setTextCursor(cursor);
        QApplication::processEvents();

        const int before = editor.document()->availableUndoSteps();
        QTest::keyClick(&editor, Qt::Key_Return, Qt::ControlModifier);
        const QString edited = editor.toPlainText();
        QVERIFY(edited != QStringLiteral("☐ a"));
        QVERIFY(editor.document()->availableUndoSteps() > before);

        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("☐ a"));
    }

    void enterKeepsCursorVisibleInLongDocument()
    {
        NoteEditor editor;
        editor.resize(420, 220);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        QApplication::processEvents();
        QStringList lines;
        for (int i = 0; i < 40; ++i)
            lines.append(QStringLiteral("Line %1 of a long note").arg(i));
        editor.setPlainText(lines.join(QLatin1Char('\n')));
        QApplication::processEvents();

        QScrollBar *bar = editor.verticalScrollBar();
        QVERIFY(bar->maximum() > 0);
        QTextCursor middle(editor.document()->findBlockByNumber(20));
        middle.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(middle);
        editor.ensureCursorVisible();
        QApplication::processEvents();
        QVERIFY(bar->value() > 0);
        // Leave a visible line below the caret so a jump to the viewport
        // bottom is detectable.
        const int lineHeight = editor.cursorRect().height();
        bar->setValue(std::min(bar->maximum(), bar->value() + lineHeight * 2));
        QApplication::processEvents();
        QVERIFY(editor.viewport()->rect().contains(editor.cursorRect().center()));
        const int scrollBefore = bar->value();
        QVERIFY(editor.cursorRect().bottom() + lineHeight < editor.viewport()->height());

        QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(bar->value(), scrollBefore);
        QVERIFY(editor.viewport()->rect().contains(editor.cursorRect().center()));

        // Second Enter on the new empty plain paragraph uses the manual block path.
        bar->setValue(std::min(bar->maximum(), bar->value() + lineHeight * 2));
        QApplication::processEvents();
        QVERIFY(editor.viewport()->rect().contains(editor.cursorRect().center()));
        const int scrollBeforeSecond = bar->value();
        QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(bar->value(), scrollBeforeSecond);
        QVERIFY(editor.viewport()->rect().contains(editor.cursorRect().center()));

        // Enter on the last visible line may scroll, but only by the new line.
        QTextCursor lastVisible(editor.document()->findBlockByNumber(
            editor.cursorForPosition(
                QPoint(4, editor.viewport()->height() - 2)).block().blockNumber()));
        lastVisible.movePosition(QTextCursor::EndOfBlock);
        editor.setTextCursor(lastVisible);
        editor.ensureCursorVisible();
        QApplication::processEvents();
        const int scrollBeforeBottom = bar->value();
        QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();
        QVERIFY(bar->value() > scrollBeforeBottom);
        QVERIFY(bar->value() - scrollBeforeBottom <= lineHeight * 2);
        QVERIFY(editor.viewport()->rect().contains(editor.cursorRect().center()));

        QTextCursor end(editor.document());
        end.movePosition(QTextCursor::End);
        editor.setTextCursor(end);
        editor.ensureCursorVisible();
        QApplication::processEvents();
        QVERIFY(bar->value() > 0);
        QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();
        QVERIFY(bar->value() > 0);
        QVERIFY(editor.viewport()->rect().contains(editor.cursorRect().center()));
    }

    void chromeVisibilityKeepsViewportWidthAndWrapping()
    {
        const QString longText = [] {
            QString text;
            for (int i = 0; i < 30; ++i) {
                text += QStringLiteral(
                            "这是一个比较长的中文段落，用来验证隐藏和显示滚动条时不会改变视口宽度或重新换行。第%1段。\n")
                            .arg(i);
            }
            return text;
        }();
        auto layoutSignature = [](const NoteEditor &editor) {
            QStringList signature;
            for (QTextBlock block = editor.document()->firstBlock(); block.isValid();
                 block = block.next()) {
                QStringList lineWidths;
                if (block.layout()) {
                    for (int i = 0; i < block.layout()->lineCount(); ++i)
                        lineWidths.append(QString::number(block.layout()->lineAt(i).width(), 'f', 2));
                }
                signature.append(QStringLiteral("%1:%2").arg(block.layout()
                                                                 ? block.layout()->lineCount()
                                                                 : 0)
                                     .arg(lineWidths.join(QLatin1Char(','))));
            }
            return signature;
        };

        NoteEditor editor;
        editor.resize(500, 320);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        editor.setPlainText(longText);
        QApplication::processEvents();
        QVERIFY(editor.verticalScrollBar()->isVisible());
        const int activeWidth = editor.viewport()->width();
        const QStringList activeLayout = layoutSignature(editor);

        editor.setChromeVisible(false);
        QApplication::processEvents();
        QVERIFY(!editor.verticalScrollBar()->isVisible());
        QCOMPARE(editor.viewport()->width(), activeWidth);
        QCOMPARE(layoutSignature(editor), activeLayout);

        editor.setChromeVisible(true);
        QApplication::processEvents();
        QVERIFY(editor.verticalScrollBar()->isVisible());
        QCOMPARE(editor.viewport()->width(), activeWidth);
        QCOMPARE(layoutSignature(editor), activeLayout);

        // Content loaded while chrome is hidden must also keep its width when
        // editing becomes visible later.
        NoteEditor lazy;
        lazy.resize(500, 320);
        lazy.show();
        lazy.setChromeVisible(false);
        lazy.setPlainText(longText);
        QApplication::processEvents();
        QVERIFY(lazy.verticalScrollBar()->maximum() > 0);
        const int hiddenWidth = lazy.viewport()->width();
        const QStringList hiddenLayout = layoutSignature(lazy);
        lazy.setChromeVisible(true);
        QApplication::processEvents();
        QVERIFY(lazy.verticalScrollBar()->isVisible());
        QCOMPARE(lazy.viewport()->width(), hiddenWidth);
        QCOMPARE(layoutSignature(lazy), hiddenLayout);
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

    void onlyBottomRightImageHandleResizes()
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
        const QRect line = editor.cursorRect(imageCursor);
        const QRect frame(line.left(), line.top(),
                          qRound(before.width()), qRound(before.height()));
        QCOMPARE(frame.width(), 200);
        QCOMPARE(frame.height(), 100);

        const auto selectImage = [&editor, frame] {
            sendMouse(editor, QEvent::MouseButtonPress, frame.center(),
                      Qt::LeftButton, Qt::LeftButton);
            sendMouse(editor, QEvent::MouseButtonRelease, frame.center(),
                      Qt::LeftButton, Qt::NoButton);
            QApplication::processEvents();
        };

        const QPoint unsupportedCorners[] = {
            frame.topLeft(), frame.topRight(), frame.bottomLeft()
        };
        for (const QPoint &corner : unsupportedCorners) {
            selectImage();
            sendMouse(editor, QEvent::MouseButtonPress, corner,
                      Qt::LeftButton, Qt::LeftButton);
            sendMouse(editor, QEvent::MouseMove, corner + QPoint(40, 20),
                      Qt::NoButton, Qt::LeftButton);
            sendMouse(editor, QEvent::MouseButtonRelease, corner + QPoint(40, 20),
                      Qt::LeftButton, Qt::NoButton);
            QApplication::processEvents();

            const QTextCursor current = findImageCursor(editor);
            QVERIFY(!current.isNull());
            const QTextImageFormat after = imageFormatOf(current);
            QCOMPARE(qRound(after.width()), 200);
            QCOMPARE(qRound(after.height()), 100);
            QCOMPARE(current.block().blockFormat().leftMargin(), 0.0);
        }
    }

    // While the mouse is still held down the image must grow from its fixed
    // top-left corner; an open edit block used to leave Qt's line layout stale
    // so the image drifted vertically opposite to its selection frame.
    void imageResizeKeepsTopLeftFixedDuringDragAndUndo()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage source(120, 120, QImage::Format_ARGB32);
        source.fill(Qt::red);
        QVERIFY(source.save(path));

        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.insertImagePath(path);
        QApplication::processEvents();

        const auto redBox = [&editor]() {
            const QImage shot = editor.viewport()->grab().toImage()
                                    .convertToFormat(QImage::Format_ARGB32);
            int minX = shot.width();
            int minY = shot.height();
            int maxX = -1;
            int maxY = -1;
            for (int y = 0; y < shot.height(); ++y) {
                for (int x = 0; x < shot.width(); ++x) {
                    const QColor color = shot.pixelColor(x, y);
                    if (color.red() > 200 && color.green() < 80 && color.blue() < 80) {
                        minX = std::min(minX, x);
                        minY = std::min(minY, y);
                        maxX = std::max(maxX, x);
                        maxY = std::max(maxY, y);
                    }
                }
            }
            return QRect(QPoint(minX, minY), QPoint(maxX, maxY));
        };

        const QRect initialImage = redBox();
        QVERIFY(initialImage.isValid());
        sendMouse(editor, QEvent::MouseButtonPress, initialImage.center(),
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, initialImage.center(),
                  Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();

        const QRect selectedImage = redBox();
        QVERIFY(selectedImage.isValid());
        const QPoint fixedTopLeft = selectedImage.topLeft();

        const QTextCursor imageCursor = findImageCursor(editor);
        QVERIFY(!imageCursor.isNull());
        const QTextImageFormat format = imageFormatOf(imageCursor);
        const QRect line = editor.cursorRect(imageCursor);
        QCOMPARE(qRound(format.width()), 120);
        QCOMPARE(qRound(format.height()), 120);
        // Click the outer part of the bottom-right handle, outside the image
        // pixels, to ensure the whole handle area starts a resize.
        const QPoint handle = QPoint(line.left() + 119, line.top() + 119)
            + QPoint(4, 4);

        sendMouse(editor, QEvent::MouseButtonPress, handle,
                  Qt::LeftButton, Qt::LeftButton);
        QApplication::processEvents();
        for (int step = 1; step <= 3; ++step) {
            sendMouse(editor, QEvent::MouseMove, handle + QPoint(step * 10, step * 10),
                      Qt::NoButton, Qt::LeftButton);
            QApplication::processEvents();
            const QTextImageFormat current = imageFormatOf(findImageCursor(editor));
            QCOMPARE(qRound(current.width()), 120 + step * 10);
            QCOMPARE(qRound(current.height()), 120 + step * 10);
            const QRect box = redBox();
            QVERIFY(box.isValid());
            QCOMPARE(box.topLeft(), fixedTopLeft);
        }
        sendMouse(editor, QEvent::MouseButtonRelease, handle + QPoint(30, 30),
                  Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();

        const QTextImageFormat resized = imageFormatOf(findImageCursor(editor));
        QCOMPARE(qRound(resized.width()), 150);
        QCOMPARE(qRound(resized.height()), 150);
        QCOMPARE(redBox().topLeft(), fixedTopLeft);

        editor.undo();
        QApplication::processEvents();
        const QTextImageFormat undone = imageFormatOf(findImageCursor(editor));
        QCOMPARE(qRound(undone.width()), 120);
        QCOMPARE(qRound(undone.height()), 120);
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
        const QTextImageFormat before = imageFormatOf(imageCursor);
        const QRect line = editor.cursorRect(imageCursor);
        const QPoint bottomRight(line.left() + qRound(before.width()) - 1,
                                 line.top() + qRound(before.height()) - 1);
        sendMouse(editor, QEvent::MouseButtonPress, bottomRight, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseMove, bottomRight + QPoint(40, 0), Qt::NoButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, bottomRight + QPoint(40, 0), Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();

        NoteEditor restored;
        restored.loadHtml(editor.noteHtml());
        const QTextCursor restoredCursor = findImageCursor(restored);
        QVERIFY(!restoredCursor.isNull());
        const QTextImageFormat format = imageFormatOf(restoredCursor);
        QCOMPARE(qRound(format.width()), 240);
        QCOMPARE(qRound(format.height()), 120);
        QTextCursor restoredAfter = restoredCursor;
        QVERIFY(restoredAfter.movePosition(QTextCursor::Right));
        QCOMPARE(restoredAfter.block().blockFormat().leftMargin(), 0.0);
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
        // Yuque tables use the same body style for the first row.
        QCOMPARE(header.charFormat().fontWeight(), int(QFont::Normal));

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
        QCOMPARE(editor.document()->lastBlock().blockFormat().topMargin(), 7.83);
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

    void selectionDoesNotShowFloatingToolBar()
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

        QVERIFY(editor.viewport()->findChild<QWidget *>(QStringLiteral("selectionToolBar"))
                == nullptr);

        QTextCursor cursor = editor.textCursor();
        cursor.clearSelection();
        editor.setTextCursor(cursor);
        QApplication::processEvents();
        QVERIFY(editor.viewport()->findChild<QWidget *>(QStringLiteral("selectionToolBar"))
                == nullptr);
    }

    void firstViewModeClickPlacesCaretAtClick()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.setPlainText(QStringLiteral("hello world\nsecond line"));
        editor.show();
        QApplication::processEvents();
        editor.setEditing(false);
        connect(&editor, &NoteEditor::editRequested, &editor, [&editor] {
            editor.setEditing(true);
        });

        QTextCursor probe(editor.document()->firstBlock());
        probe.setPosition(probe.position() + 6);
        const QRect rect = editor.cursorRect(probe);
        const QPoint click(rect.center().x() + 2, rect.center().y());
        const int expected = editor.cursorForPosition(click).position();
        QVERIFY(expected > 0);
        QVERIFY(expected < editor.document()->firstBlock().length() - 1);

        sendMouse(editor, QEvent::MouseButtonPress, click, Qt::LeftButton, Qt::LeftButton);
        sendMouse(editor, QEvent::MouseButtonRelease, click, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();

        QVERIFY(!editor.isReadOnly());
        QCOMPARE(editor.textCursor().position(), expected);
        QVERIFY(!editor.textCursor().hasSelection());
    }

    void firstViewModeClickOnBlankAreaGoesToLineOrDocumentEnd()
    {
        NoteEditor lineEditor;
        lineEditor.resize(400, 300);
        lineEditor.setPlainText(QStringLiteral("hello world\nsecond line"));
        lineEditor.show();
        QApplication::processEvents();
        lineEditor.setEditing(false);
        connect(&lineEditor, &NoteEditor::editRequested, &lineEditor, [&lineEditor] {
            lineEditor.setEditing(true);
        });

        const QTextBlock firstBlock = lineEditor.document()->firstBlock();
        QTextCursor firstLineProbe(firstBlock);
        firstLineProbe.movePosition(QTextCursor::EndOfBlock);
        const QRect firstLineRect = lineEditor.cursorRect(firstLineProbe);
        const QPoint lineEndClick(lineEditor.viewport()->width() - 20,
                                  firstLineRect.center().y());
        const int expectedLineEnd = lineEditor.cursorForPosition(lineEndClick).position();
        QCOMPARE(expectedLineEnd, firstBlock.position() + firstBlock.length() - 1);

        sendMouse(lineEditor, QEvent::MouseButtonPress, lineEndClick,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(lineEditor, QEvent::MouseButtonRelease, lineEndClick,
                  Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        QVERIFY(!lineEditor.isReadOnly());
        QCOMPARE(lineEditor.textCursor().position(), expectedLineEnd);

        NoteEditor belowEditor;
        belowEditor.resize(400, 300);
        belowEditor.setPlainText(QStringLiteral("hello\nworld"));
        belowEditor.show();
        QApplication::processEvents();
        belowEditor.setEditing(false);
        connect(&belowEditor, &NoteEditor::editRequested, &belowEditor, [&belowEditor] {
            belowEditor.setEditing(true);
        });

        QTextCursor endProbe(belowEditor.document());
        endProbe.movePosition(QTextCursor::End);
        const int documentEnd = endProbe.position();
        const QPoint belowClick(belowEditor.viewport()->width() / 2,
                                belowEditor.viewport()->height() - 30);
        QCOMPARE(belowEditor.cursorForPosition(belowClick).position(), documentEnd);

        sendMouse(belowEditor, QEvent::MouseButtonPress, belowClick,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(belowEditor, QEvent::MouseButtonRelease, belowClick,
                  Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        QVERIFY(!belowEditor.isReadOnly());
        QCOMPARE(belowEditor.textCursor().position(), documentEnd);

        NoteEditor emptyEditor;
        emptyEditor.resize(400, 300);
        emptyEditor.setPlainText(QString());
        emptyEditor.show();
        QApplication::processEvents();
        emptyEditor.setEditing(false);
        connect(&emptyEditor, &NoteEditor::editRequested, &emptyEditor, [&emptyEditor] {
            emptyEditor.setEditing(true);
        });
        const QPoint emptyClick(emptyEditor.viewport()->width() / 2,
                                emptyEditor.viewport()->height() / 2);
        sendMouse(emptyEditor, QEvent::MouseButtonPress, emptyClick,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(emptyEditor, QEvent::MouseButtonRelease, emptyClick,
                  Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        QVERIFY(!emptyEditor.isReadOnly());
        QCOMPARE(emptyEditor.textCursor().position(), 0);
    }

    void pastedUrlAndEmailBecomeLinks()
    {
        auto pastedProbe = [](NoteEditor &editor, const QString &text) {
            paste(editor, text);
            QTextCursor probe(editor.document()->firstBlock());
            probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            return probe;
        };

        NoteEditor httpsEditor;
        httpsEditor.resize(400, 300);
        httpsEditor.show();
        const QString url = QStringLiteral("https://example.com/path");
        const QTextCursor httpsProbe = pastedProbe(httpsEditor, url);
        QCOMPARE(httpsEditor.toPlainText(), url);
        QVERIFY(httpsProbe.charFormat().isAnchor());
        QCOMPARE(httpsProbe.charFormat().anchorHref(), url);
        QVERIFY(httpsProbe.charFormat().fontUnderline());
        QCOMPARE(httpsProbe.charFormat().foreground().color(),
                 Theme::notePalette(NoteColor::Yellow).link);
        QCOMPARE(httpsEditor.document()->availableUndoSteps(), 1);
        httpsEditor.undo();
        QVERIFY(httpsEditor.document()->isEmpty());

        NoteEditor wwwEditor;
        wwwEditor.resize(400, 300);
        wwwEditor.show();
        const QTextCursor wwwProbe = pastedProbe(wwwEditor, QStringLiteral("www.example.com/docs"));
        QCOMPARE(wwwEditor.toPlainText(), QStringLiteral("www.example.com/docs"));
        QVERIFY(wwwProbe.charFormat().isAnchor());
        QCOMPARE(wwwProbe.charFormat().anchorHref(), QStringLiteral("https://www.example.com/docs"));

        NoteEditor mailEditor;
        mailEditor.resize(400, 300);
        mailEditor.show();
        const QTextCursor mailProbe = pastedProbe(mailEditor, QStringLiteral("mail@example.com"));
        QCOMPARE(mailEditor.toPlainText(), QStringLiteral("mail@example.com"));
        QVERIFY(mailProbe.charFormat().isAnchor());
        QCOMPARE(mailProbe.charFormat().anchorHref(), QStringLiteral("mailto:mail@example.com"));

        NoteEditor unsafeEditor;
        unsafeEditor.resize(400, 300);
        unsafeEditor.show();
        const QTextCursor unsafeProbe = pastedProbe(unsafeEditor, QStringLiteral("file:///etc/passwd"));
        QCOMPARE(unsafeEditor.toPlainText(), QStringLiteral("file:///etc/passwd"));
        QVERIFY(!unsafeProbe.charFormat().isAnchor());

        NoteEditor proseEditor;
        proseEditor.resize(400, 300);
        proseEditor.show();
        const QString prose = QStringLiteral("https://example.com and more text");
        pastedProbe(proseEditor, prose);
        QCOMPARE(proseEditor.toPlainText(), prose);
        QTextCursor proseLink(proseEditor.document());
        proseLink.setPosition(1);
        QVERIFY(proseLink.charFormat().isAnchor());
        QCOMPARE(proseLink.charFormat().anchorHref(), QStringLiteral("https://example.com"));
        QTextCursor proseText(proseEditor.document());
        proseText.setPosition(prose.indexOf(QStringLiteral("and")) + 1);
        QVERIFY(!proseText.charFormat().isAnchor());

        NoteEditor codeEditor;
        codeEditor.resize(400, 300);
        codeEditor.show();
        codeEditor.toggleCodeBlock();
        const QTextCursor codeProbe = pastedProbe(codeEditor, url);
        QVERIFY(codeEditor.inCodeBlock());
        QCOMPARE(codeEditor.toPlainText(), url);
        QVERIFY(!codeProbe.charFormat().isAnchor());

        NoteEditor typingEditor;
        typingEditor.resize(400, 300);
        typingEditor.show();
        typingEditor.setEditing(true);
        typingEditor.setFocus();
        paste(typingEditor, url);
        QTest::keyClicks(&typingEditor, QStringLiteral(" next"));
        const int nextPosition = typingEditor.toPlainText().indexOf(QStringLiteral("next"));
        QVERIFY(nextPosition >= 0);
        QTextCursor nextProbe(typingEditor.document());
        nextProbe.setPosition(nextPosition + 1);
        QVERIFY(!nextProbe.charFormat().isAnchor());
        QVERIFY(!nextProbe.charFormat().fontUnderline());
        QCOMPARE(nextProbe.charFormat().foreground().color(),
                 Theme::notePalette(NoteColor::Yellow).ink);
    }

    void pastedLinkTrimReplaceAndRichHtml()
    {
        NoteEditor trimmedEditor;
        trimmedEditor.resize(400, 300);
        trimmedEditor.show();
        paste(trimmedEditor, QStringLiteral("  http://example.com  "));
        QCOMPARE(trimmedEditor.toPlainText(), QStringLiteral("http://example.com"));
        QTextCursor trimmedProbe(trimmedEditor.document()->firstBlock());
        trimmedProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(trimmedProbe.charFormat().isAnchor());
        QCOMPARE(trimmedProbe.charFormat().anchorHref(), QStringLiteral("http://example.com"));

        const QString url = QStringLiteral("https://example.com/path");
        NoteEditor replaceEditor;
        replaceEditor.resize(400, 300);
        replaceEditor.show();
        replaceEditor.setPlainText(QStringLiteral("old"));
        replaceEditor.selectAll();
        paste(replaceEditor, url);
        QCOMPARE(replaceEditor.toPlainText(), url);
        QTextCursor replaceProbe(replaceEditor.document()->firstBlock());
        replaceProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(replaceProbe.charFormat().isAnchor());
        replaceEditor.undo();
        QCOMPARE(replaceEditor.toPlainText(), QStringLiteral("old"));
        QCOMPARE(replaceEditor.document()->availableUndoSteps(), 0);
        QTextCursor restoredProbe(replaceEditor.document()->firstBlock());
        restoredProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(!restoredProbe.charFormat().isAnchor());

        // Rich HTML must keep its own href/format instead of the plain-text path.
        NoteEditor htmlEditor;
        htmlEditor.resize(400, 300);
        htmlEditor.show();
        auto *richMime = new QMimeData;
        richMime->setHtml(QStringLiteral(
            "<a href=\"https://example.com/target\"><b>https://example.com</b></a>"));
        richMime->setText(QStringLiteral("https://example.com"));
        QApplication::clipboard()->setMimeData(richMime);
        QTest::keyClick(&htmlEditor, Qt::Key_V, Qt::ControlModifier);
        QTextCursor htmlProbe(htmlEditor.document()->firstBlock());
        htmlProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(htmlProbe.charFormat().isAnchor());
        QCOMPARE(htmlProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));
    }

    void pastedLinksRespectTokenAndBracketBoundaries()
    {
        NoteEditor editor;
        editor.resize(600, 300);
        editor.show();
        const QString unsupported = QStringLiteral(
            "file:///home/user@example.com mailto:user@example.com "
            "git@github.com:org/repo.git ssh://git@github.com/org/repo "
            "file:///home/www.example.com/index.html ftp://www.example.com/file");
        const QString mail = QStringLiteral("mail@example.com");
        paste(editor, unsupported + QStringLiteral(" ") + mail);
        auto formatAt = [&editor](int position) {
            QTextCursor probe(editor.document());
            probe.setPosition(position + 1);
            return probe.charFormat();
        };
        const QStringList hiddenTokens = {
            QStringLiteral("user@example.com"),
            QStringLiteral("git@github.com"),
            QStringLiteral("org/repo"),
            QStringLiteral("www.example.com"),
            QStringLiteral("www.example.com/file"),
        };
        for (const QString &token : hiddenTokens) {
            int from = 0;
            while (true) {
                const int position = editor.toPlainText().indexOf(token, from);
                if (position < 0)
                    break;
                QVERIFY(!formatAt(position).isAnchor());
                from = position + token.size();
            }
        }
        const int mailPosition = editor.toPlainText().indexOf(mail);
        QVERIFY(mailPosition >= 0);
        QVERIFY(formatAt(mailPosition).isAnchor());
        QCOMPARE(formatAt(mailPosition).anchorHref(), QStringLiteral("mailto:mail@example.com"));

        NoteEditor bracketEditor;
        bracketEditor.resize(600, 300);
        bracketEditor.show();
        const QString bracketed = QStringLiteral(
            "参见 https://en.wikipedia.org/wiki/Foo_(bar). 说明");
        paste(bracketEditor, bracketed);
        const int urlPosition = bracketed.indexOf(QStringLiteral("https://"));
        QTextCursor bracketedProbe(bracketEditor.document());
        bracketedProbe.setPosition(urlPosition + 1);
        QVERIFY(bracketedProbe.charFormat().isAnchor());
        QCOMPARE(bracketedProbe.charFormat().anchorHref(),
                 QStringLiteral("https://en.wikipedia.org/wiki/Foo_(bar)"));
        QTextCursor periodProbe(bracketEditor.document());
        periodProbe.setPosition(bracketed.indexOf(QStringLiteral(").")) + 2);
        QVERIFY(!periodProbe.charFormat().isAnchor());
    }

    void codeBlockMarkdownPasteStaysLiteral()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.toggleCodeBlock();
        const QString text = QStringLiteral("# https://example.com\n[x](https://example.com)");
        paste(editor, text);
        QCOMPARE(editor.toPlainText(), text);
        for (QTextBlock block = editor.document()->firstBlock(); block.isValid(); block = block.next()) {
            for (int position = block.position();
                 position < block.position() + block.length() - 1; ++position) {
                QTextCursor probe(editor.document());
                probe.setPosition(position + 1);
                QVERIFY(!probe.charFormat().isAnchor());
            }
        }
    }

    void pastingPlainTextKeepsActiveCharacterFormat()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        const QColor color(QStringLiteral("#123456"));
        editor.toggleUnderline();
        editor.setTextColor(color);
        paste(editor, QStringLiteral("hello"));
        QTest::keyClicks(&editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("hellox"));
        QTextCursor probe(editor.document());
        probe.setPosition(editor.toPlainText().size());
        QVERIFY(probe.charFormat().fontUnderline());
        QCOMPARE(probe.charFormat().foreground().color(), color);
        QVERIFY(!probe.charFormat().isAnchor());
    }

    void typingUrlCharAtLinkEndUpdatesTarget()
    {
        const QString url = QStringLiteral("https://example.com/path");
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, url + QStringLiteral(" tail"));
        QTextCursor cursor(editor.document());
        cursor.setPosition(url.size());
        editor.setTextCursor(cursor);
        QTest::keyClicks(&editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), url + QStringLiteral("x tail"));
        QTextCursor linkProbe(editor.document());
        linkProbe.setPosition(1);
        QVERIFY(linkProbe.charFormat().isAnchor());
        QCOMPARE(linkProbe.charFormat().anchorHref(), url + QStringLiteral("x"));
        QTextCursor tailProbe(editor.document());
        tailProbe.setPosition(url.size() + 2);
        QVERIFY(!tailProbe.charFormat().isAnchor());
        QVERIFY(!tailProbe.charFormat().fontUnderline());
    }

    void editingUrlTextUpdatesAnchorTarget()
    {
        const QString oldUrl = QStringLiteral("https://example.com/path/1855");
        const QString newUrl = QStringLiteral("https://example.com/path/1860");
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, oldUrl);
        QTextCursor selection(editor.document());
        const int suffixStart = oldUrl.indexOf(QStringLiteral("1855"));
        selection.setPosition(suffixStart);
        selection.setPosition(suffixStart + 4, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        QTest::keyClicks(&editor, QStringLiteral("1860"));
        QCOMPARE(editor.toPlainText(), newUrl);
        for (int i = 0; i < newUrl.size(); ++i) {
            QTextCursor probe(editor.document());
            probe.setPosition(i + 1);
            QVERIFY(probe.charFormat().isAnchor());
            QCOMPARE(probe.charFormat().anchorHref(), newUrl);
            QVERIFY(probe.charFormat().fontUnderline());
        }
        const QString html = editor.noteHtml();
        QVERIFY(html.contains(QStringLiteral("href=\"https://example.com/path/1860\"")));
        QVERIFY(!html.contains(QStringLiteral("href=\"https://example.com/path/1855\"")));
        NoteEditor reloaded;
        reloaded.loadHtml(html);
        QTextCursor reloadProbe(reloaded.document()->firstBlock());
        reloadProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(reloadProbe.charFormat().isAnchor());
        QCOMPARE(reloadProbe.charFormat().anchorHref(), newUrl);
    }

    void editingUrlAtEndUndoRedoRestoresAnchorTarget()
    {
        const QString original = QStringLiteral("https://example.com/path/1855");
        const QString shortened = QStringLiteral("https://example.com/path/185");
        const QString updated = QStringLiteral("https://example.com/path/1856");
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, original);
        QTest::keyClick(&editor, Qt::Key_Backspace);
        QCOMPARE(editor.toPlainText(), shortened);
        auto checkTarget = [&editor](const QString &text, const QString &href) {
            QCOMPARE(editor.toPlainText(), text);
            for (int i = 0; i < text.size(); ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(i + 1);
                QVERIFY(probe.charFormat().isAnchor());
                QCOMPARE(probe.charFormat().anchorHref(), href);
            }
        };
        checkTarget(shortened, shortened);
        QTest::keyClicks(&editor, QStringLiteral("6"));
        checkTarget(updated, updated);
        editor.undo();
        checkTarget(shortened, shortened);
        editor.undo();
        checkTarget(original, original);
        editor.redo();
        checkTarget(shortened, shortened);
        editor.redo();
        checkTarget(updated, updated);
    }

    void replacingUrlSuffixWithTextUnlinksTailAndUpdatesPrefix()
    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/path/");
        auto checkPrefixAndTail = [&prefix](NoteEditor &editor, const QString &tail) {
            QCOMPARE(editor.toPlainText(), prefix + tail);
            for (int i = 0; i < prefix.size(); ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(i + 1);
                QVERIFY(probe.charFormat().isAnchor());
                QCOMPARE(probe.charFormat().anchorHref(), prefix);
            }
            for (int i = prefix.size(); i < editor.toPlainText().size(); ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(i + 1);
                QVERIFY(!probe.charFormat().isAnchor());
                QVERIFY(!probe.charFormat().fontUnderline());
            }
        };

        NoteEditor spaceEditor;
        spaceEditor.resize(500, 300);
        spaceEditor.show();
        spaceEditor.setEditing(true);
        spaceEditor.setFocus();
        paste(spaceEditor, url);
        QTextCursor spaceSelection(spaceEditor.document());
        spaceSelection.setPosition(prefix.size());
        spaceSelection.setPosition(url.size(), QTextCursor::KeepAnchor);
        spaceEditor.setTextCursor(spaceSelection);
        QTest::keyClick(&spaceEditor, Qt::Key_Space);
        checkPrefixAndTail(spaceEditor, QStringLiteral(" "));

        NoteEditor textEditor;
        textEditor.resize(500, 300);
        textEditor.show();
        textEditor.setEditing(true);
        textEditor.setFocus();
        paste(textEditor, url);
        QTextCursor textSelection(textEditor.document());
        textSelection.setPosition(prefix.size());
        textSelection.setPosition(url.size(), QTextCursor::KeepAnchor);
        textEditor.setTextCursor(textSelection);
        QInputMethodEvent ime;
        ime.setCommitString(QStringLiteral("中文"));
        QApplication::sendEvent(&textEditor, &ime);
        QApplication::processEvents();
        checkPrefixAndTail(textEditor, QStringLiteral("中文"));
    }

    void replacingWholeUrlByTypingUpdatesTarget()
    {
        const QString oldUrl = QStringLiteral("https://example.com/old");
        const QString newUrl = QStringLiteral("https://new.example/path");
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, oldUrl);
        editor.selectAll();
        QTest::keyClicks(&editor, newUrl);
        QCOMPARE(editor.toPlainText(), newUrl);
        for (int i = 0; i < newUrl.size(); ++i) {
            QTextCursor probe(editor.document());
            probe.setPosition(i + 1);
            QVERIFY(probe.charFormat().isAnchor());
            QCOMPARE(probe.charFormat().anchorHref(), newUrl);
        }
    }

    void replacingMiddleUrlTextWithNonUrlUnlinksTail()
    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/");
        const QString tail = QStringLiteral("ath/1855");
        const int replacePosition = url.indexOf(QStringLiteral("path"));
        QVERIFY(replacePosition >= 0);

        auto checkResult = [&prefix, &tail](NoteEditor &editor, const QString &inserted) {
            QCOMPARE(editor.toPlainText(), prefix + inserted + tail);
            for (int i = 0; i < prefix.size(); ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(i + 1);
                QVERIFY(probe.charFormat().isAnchor());
                QCOMPARE(probe.charFormat().anchorHref(), prefix);
            }
            for (int i = prefix.size(); i < prefix.size() + inserted.size() + tail.size(); ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(i + 1);
                QVERIFY(!probe.charFormat().isAnchor());
                QVERIFY(!probe.charFormat().fontUnderline());
            }
        };

        NoteEditor spaceEditor;
        spaceEditor.resize(500, 300);
        spaceEditor.show();
        spaceEditor.setEditing(true);
        spaceEditor.setFocus();
        paste(spaceEditor, url);
        QTextCursor spaceSelection(spaceEditor.document());
        spaceSelection.setPosition(replacePosition);
        spaceSelection.setPosition(replacePosition + 1, QTextCursor::KeepAnchor);
        spaceEditor.setTextCursor(spaceSelection);
        QTest::keyClick(&spaceEditor, Qt::Key_Space);
        checkResult(spaceEditor, QStringLiteral(" "));

        NoteEditor imeEditor;
        imeEditor.resize(500, 300);
        imeEditor.show();
        imeEditor.setEditing(true);
        imeEditor.setFocus();
        paste(imeEditor, url);
        QTextCursor imeSelection(imeEditor.document());
        imeSelection.setPosition(replacePosition);
        imeSelection.setPosition(replacePosition + 1, QTextCursor::KeepAnchor);
        imeEditor.setTextCursor(imeSelection);
        QInputMethodEvent ime;
        ime.setCommitString(QStringLiteral("中文"));
        QApplication::sendEvent(&imeEditor, &ime);
        QApplication::processEvents();
        checkResult(imeEditor, QStringLiteral("中文"));

        NoteEditor deleteEditor;
        deleteEditor.resize(500, 300);
        deleteEditor.show();
        deleteEditor.setEditing(true);
        deleteEditor.setFocus();
        paste(deleteEditor, url);
        QTextCursor deleteSelection(deleteEditor.document());
        deleteSelection.setPosition(0);
        deleteSelection.setPosition(QStringLiteral("https://").size(), QTextCursor::KeepAnchor);
        deleteEditor.setTextCursor(deleteSelection);
        QTest::keyClick(&deleteEditor, Qt::Key_Delete);
        QCOMPARE(deleteEditor.toPlainText(), QStringLiteral("example.com/path/1855"));
        for (int i = 0; i < deleteEditor.toPlainText().size(); ++i) {
            QTextCursor probe(deleteEditor.document());
            probe.setPosition(i + 1);
            QVERIFY(!probe.charFormat().isAnchor());
            QVERIFY(!probe.charFormat().fontUnderline());
        }
    }

    void insertingNonUrlTextInsideUrlUnlinksTailAndUpdatesPrefix()
    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/path/");
        const QString tail = QStringLiteral("1855");
        auto checkPrefixAndTail = [&prefix, &tail](NoteEditor &editor, const QString &inserted) {
            QCOMPARE(editor.toPlainText(), prefix + inserted + tail);
            QTextCursor prefixProbe(editor.document());
            prefixProbe.setPosition(1);
            QVERIFY(prefixProbe.charFormat().isAnchor());
            QCOMPARE(prefixProbe.charFormat().anchorHref(), prefix);
            const int tailStart = editor.toPlainText().indexOf(tail, prefix.size());
            QVERIFY(tailStart >= 0);
            for (int i = prefix.size(); i < editor.toPlainText().size(); ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(i + 1);
                QVERIFY(!probe.charFormat().isAnchor());
                QVERIFY(!probe.charFormat().fontUnderline());
            }
        };

        NoteEditor spaceEditor;
        spaceEditor.resize(500, 300);
        spaceEditor.show();
        spaceEditor.setEditing(true);
        spaceEditor.setFocus();
        paste(spaceEditor, url);
        QTextCursor spaceCursor(spaceEditor.document());
        spaceCursor.setPosition(prefix.size());
        spaceEditor.setTextCursor(spaceCursor);
        QTest::keyClick(&spaceEditor, Qt::Key_Space);
        checkPrefixAndTail(spaceEditor, QStringLiteral(" "));

        NoteEditor imeEditor;
        imeEditor.resize(500, 300);
        imeEditor.show();
        imeEditor.setEditing(true);
        imeEditor.setFocus();
        paste(imeEditor, url);
        QTextCursor imeCursor(imeEditor.document());
        imeCursor.setPosition(prefix.size());
        imeEditor.setTextCursor(imeCursor);
        QInputMethodEvent ime;
        ime.setCommitString(QStringLiteral("中文"));
        QApplication::sendEvent(&imeEditor, &ime);
        QApplication::processEvents();
        checkPrefixAndTail(imeEditor, QStringLiteral("中文"));

        NoteEditor enterEditor;
        enterEditor.resize(500, 300);
        enterEditor.show();
        enterEditor.setEditing(true);
        enterEditor.setFocus();
        paste(enterEditor, url);
        QTextCursor enterCursor(enterEditor.document());
        enterCursor.setPosition(prefix.size());
        enterEditor.setTextCursor(enterCursor);
        QTest::keyClick(&enterEditor, Qt::Key_Return);
        QCOMPARE(enterEditor.document()->blockCount(), 2);
        QCOMPARE(enterEditor.document()->findBlockByNumber(0).text(), prefix);
        QCOMPARE(enterEditor.document()->findBlockByNumber(1).text(), tail);
        QTextCursor splitPrefix(enterEditor.document()->findBlockByNumber(0));
        splitPrefix.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(splitPrefix.charFormat().isAnchor());
        QCOMPARE(splitPrefix.charFormat().anchorHref(), prefix);
        QTextCursor splitTail(enterEditor.document()->findBlockByNumber(1));
        splitTail.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(!splitTail.charFormat().isAnchor());
        QVERIFY(!splitTail.charFormat().fontUnderline());
    }

    void shorterReplacementKeepsFollowingLinkTarget()
    {
        NoteEditor editor;
        editor.resize(600, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        auto *richMime = new QMimeData;
        richMime->setHtml(QStringLiteral(
            "<a href=\"https://example.com/longpath\">https://example.com/longpath</a> "
            "<a href=\"https://target.com\">https://other.com</a>"));
        richMime->setText(QStringLiteral(
            "https://example.com/longpath https://other.com"));
        QApplication::clipboard()->setMimeData(richMime);
        QTest::keyClick(&editor, Qt::Key_V, Qt::ControlModifier);
        QApplication::processEvents();
        const QString prefix = QStringLiteral("https://example.com");
        QTextCursor selection(editor.document());
        selection.setPosition(prefix.size());
        selection.setPosition(prefix.size() + 9, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);
        QTest::keyClicks(&editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("https://example.comx https://other.com"));
        QTextCursor first(editor.document());
        first.setPosition(1);
        QVERIFY(first.charFormat().isAnchor());
        QCOMPARE(first.charFormat().anchorHref(), QStringLiteral("https://example.comx"));
        const int secondStart = editor.toPlainText().indexOf(QStringLiteral("https://other.com"));
        QTextCursor second(editor.document());
        second.setPosition(secondStart + 1);
        QVERIFY(second.charFormat().isAnchor());
        QCOMPARE(second.charFormat().anchorHref(), QStringLiteral("https://target.com"));
    }

    void replacingUrlLabelWithMultilineLabelKeepsTarget()
    {
        NoteEditor chineseEditor;
        chineseEditor.resize(500, 300);
        chineseEditor.show();
        chineseEditor.setEditing(true);
        chineseEditor.setFocus();
        paste(chineseEditor, QStringLiteral("[see https://example.com](https://example.com/target)"));
        chineseEditor.selectAll();
        QInputMethodEvent ime;
        ime.setCommitString(QStringLiteral("新标签"));
        QApplication::sendEvent(&chineseEditor, &ime);
        QApplication::processEvents();
        QCOMPARE(chineseEditor.toPlainText(), QStringLiteral("新标签"));
        for (int i = 0; i < 3; ++i) {
            QTextCursor probe(chineseEditor.document());
            probe.setPosition(i + 1);
            QVERIFY(probe.charFormat().isAnchor());
            QCOMPARE(probe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));
        }

        NoteEditor wordsEditor;
        wordsEditor.resize(500, 300);
        wordsEditor.show();
        wordsEditor.setEditing(true);
        wordsEditor.setFocus();
        paste(wordsEditor, QStringLiteral("[see https://example.com](https://example.com/target)"));
        wordsEditor.selectAll();
        QTest::keyClicks(&wordsEditor, QStringLiteral("new label"));
        QCOMPARE(wordsEditor.toPlainText(), QStringLiteral("new label"));
        for (int i = 0; i < 9; ++i) {
            QTextCursor probe(wordsEditor.document());
            probe.setPosition(i + 1);
            QVERIFY(probe.charFormat().isAnchor());
            QCOMPARE(probe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));
        }
    }

    void unrelatedEditsAndNavigationPreserveCustomTarget()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        auto *richMime = new QMimeData;
        richMime->setHtml(QStringLiteral(
            "<a href=\"https://example.com/target\">https://example.com</a>"));
        richMime->setText(QStringLiteral("https://example.com"));
        QApplication::clipboard()->setMimeData(richMime);
        QTest::keyClick(&editor, Qt::Key_V, Qt::ControlModifier);
        QApplication::processEvents();
        auto checkTarget = [&editor] {
            QTextCursor probe(editor.document());
            probe.setPosition(1);
            QVERIFY(probe.charFormat().isAnchor());
            QCOMPARE(probe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));
        };
        checkTarget();
        QTest::keyClick(&editor, Qt::Key_Left);
        checkTarget();
        QTest::keyClick(&editor, Qt::Key_End);
        QTest::keyClick(&editor, Qt::Key_Space);
        QTest::keyClicks(&editor, QStringLiteral("next"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("https://example.com next"));
        checkTarget();

        NoteEditor labelEditor;
        labelEditor.resize(500, 300);
        labelEditor.show();
        labelEditor.setEditing(true);
        labelEditor.setFocus();
        paste(labelEditor, QStringLiteral("[see https://example.com](https://example.com/target)"));
        QTextCursor labelSelection(labelEditor.document());
        labelSelection.setPosition(0);
        labelSelection.setPosition(3, QTextCursor::KeepAnchor);
        labelEditor.setTextCursor(labelSelection);
        QTest::keyClicks(&labelEditor, QStringLiteral("read"));
        QCOMPARE(labelEditor.toPlainText(), QStringLiteral("read https://example.com"));
        QTextCursor labelProbe(labelEditor.document());
        labelProbe.setPosition(1);
        QVERIFY(labelProbe.charFormat().isAnchor());
        QCOMPARE(labelProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));
    }

    void editingCustomLabelKeepsTargetAndUpdatesWwwEmailTargets()
    {
        NoteEditor labelEditor;
        labelEditor.resize(500, 300);
        labelEditor.show();
        labelEditor.setEditing(true);
        labelEditor.setFocus();
        paste(labelEditor, QStringLiteral("[docs](https://example.com/target)"));
        QCOMPARE(labelEditor.toPlainText(), QStringLiteral("docs"));
        QTextCursor labelSelection(labelEditor.document());
        labelSelection.setPosition(0);
        labelSelection.setPosition(4, QTextCursor::KeepAnchor);
        labelEditor.setTextCursor(labelSelection);
        QTest::keyClicks(&labelEditor, QStringLiteral("guide"));
        QCOMPARE(labelEditor.toPlainText(), QStringLiteral("guide"));
        for (int i = 0; i < 5; ++i) {
            QTextCursor probe(labelEditor.document());
            probe.setPosition(i + 1);
            QVERIFY(probe.charFormat().isAnchor());
            QCOMPARE(probe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));
        }

        NoteEditor wwwEditor;
        wwwEditor.resize(500, 300);
        wwwEditor.show();
        wwwEditor.setEditing(true);
        wwwEditor.setFocus();
        paste(wwwEditor, QStringLiteral("www.example.com/docs"));
        QTextCursor wwwSelection(wwwEditor.document());
        wwwSelection.setPosition(16);
        wwwSelection.setPosition(20, QTextCursor::KeepAnchor);
        wwwEditor.setTextCursor(wwwSelection);
        QTest::keyClicks(&wwwEditor, QStringLiteral("guide"));
        QCOMPARE(wwwEditor.toPlainText(), QStringLiteral("www.example.com/guide"));
        QTextCursor wwwProbe(wwwEditor.document());
        wwwProbe.setPosition(1);
        QVERIFY(wwwProbe.charFormat().isAnchor());
        QCOMPARE(wwwProbe.charFormat().anchorHref(), QStringLiteral("https://www.example.com/guide"));

        NoteEditor mailEditor;
        mailEditor.resize(500, 300);
        mailEditor.show();
        mailEditor.setEditing(true);
        mailEditor.setFocus();
        paste(mailEditor, QStringLiteral("mail@example.com"));
        QTextCursor mailSelection(mailEditor.document());
        mailSelection.setPosition(0);
        mailSelection.setPosition(4, QTextCursor::KeepAnchor);
        mailEditor.setTextCursor(mailSelection);
        QTest::keyClicks(&mailEditor, QStringLiteral("admin"));
        QCOMPARE(mailEditor.toPlainText(), QStringLiteral("admin@example.com"));
        QTextCursor mailProbe(mailEditor.document());
        mailProbe.setPosition(1);
        QVERIFY(mailProbe.charFormat().isAnchor());
        QCOMPARE(mailProbe.charFormat().anchorHref(), QStringLiteral("mailto:admin@example.com"));
    }

    void pastedProseLinksBareUrlsAndKeepsOtherText()
    {
        NoteEditor editor;
        editor.resize(500, 400);
        editor.show();
        const QString first = QStringLiteral("https://github.com/linuxdeepin/treeland/pull/1859");
        const QString second = QStringLiteral("www.example.com/docs");
        const QString mail = QStringLiteral("mail@example.com");
        const QString text = first + QStringLiteral(" 隐藏复制屏幕漏掉的部分\n")
            + second + QStringLiteral(" 与 ") + mail + QStringLiteral(" 以及 file:///etc/passwd");
        paste(editor, text);
        QCOMPARE(editor.toPlainText(), text);

        auto formatAt = [&editor](int position) {
            QTextCursor probe(editor.document());
            probe.setPosition(position + 1);
            return probe.charFormat();
        };
        for (int i = 0; i < first.size(); ++i) {
            const QTextCharFormat format = formatAt(i);
            QVERIFY(format.isAnchor());
            QCOMPARE(format.anchorHref(), first);
        }
        const int descriptionPosition = text.indexOf(QStringLiteral("隐藏"));
        QVERIFY(descriptionPosition > 0);
        QVERIFY(!formatAt(descriptionPosition).isAnchor());
        const int secondPosition = text.indexOf(second);
        QVERIFY(formatAt(secondPosition).isAnchor());
        QCOMPARE(formatAt(secondPosition).anchorHref(),
                 QStringLiteral("https://www.example.com/docs"));
        const int mailPosition = text.indexOf(mail);
        QVERIFY(formatAt(mailPosition).isAnchor());
        QCOMPARE(formatAt(mailPosition).anchorHref(),
                 QStringLiteral("mailto:mail@example.com"));
        const int filePosition = text.indexOf(QStringLiteral("file:///etc/passwd"));
        QVERIFY(!formatAt(filePosition).isAnchor());

        editor.undo();
        QVERIFY(editor.document()->isEmpty());

        NoteEditor codeEditor;
        codeEditor.resize(500, 300);
        codeEditor.show();
        codeEditor.toggleCodeBlock();
        paste(codeEditor, text);
        QVERIFY(codeEditor.inCodeBlock());
        QTextCursor codeProbe(codeEditor.document());
        codeProbe.setPosition(1);
        QVERIFY(!codeProbe.charFormat().isAnchor());

        NoteEditor markdownEditor;
        markdownEditor.resize(500, 300);
        markdownEditor.show();
        paste(markdownEditor, QStringLiteral("# 标题\n参见 https://example.com/docs 说明"));
        QCOMPARE(markdownEditor.document()->blockCount(), 2);
        const QTextBlock body = markdownEditor.document()->findBlockByNumber(1);
        const int urlOffset = body.text().indexOf(QStringLiteral("https://example.com/docs"));
        QVERIFY(urlOffset >= 0);
        QTextCursor bodyProbe(markdownEditor.document());
        bodyProbe.setPosition(body.position() + urlOffset + 1);
        QVERIFY(bodyProbe.charFormat().isAnchor());
        QCOMPARE(bodyProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/docs"));
        QTextCursor bodyTail(markdownEditor.document());
        bodyTail.setPosition(body.position() + urlOffset + 1 + QStringLiteral("https://example.com/docs").size());
        QVERIFY(!bodyTail.charFormat().isAnchor());
    }

    void typingAtEndOfLinkStaysPlain()
    {
        const QString url = QStringLiteral("https://github.com/linuxdeepin/treeland/pull/1855");
        const Theme::NotePalette palette = Theme::notePalette(NoteColor::Yellow);
        auto verifyPlainTail = [&palette](NoteEditor &editor, int linkLength) {
            const QString text = editor.toPlainText();
            for (int i = 0; i < linkLength; ++i) {
                QTextCursor linkProbe(editor.document());
                linkProbe.setPosition(i + 1);
                QVERIFY(linkProbe.charFormat().isAnchor());
            }
            for (int i = linkLength; i < text.size(); ++i) {
                QTextCursor tail(editor.document());
                tail.setPosition(i + 1);
                QVERIFY(!tail.charFormat().isAnchor());
                QVERIFY(!tail.charFormat().fontUnderline());
                QCOMPARE(tail.charFormat().foreground().color(), palette.ink);
            }
        };

        // Moving the caret to the end after paste, then typing space + IME text.
        NoteEditor endEditor;
        endEditor.resize(500, 300);
        endEditor.show();
        endEditor.setEditing(true);
        endEditor.setFocus();
        paste(endEditor, url);
        QTest::keyClick(&endEditor, Qt::Key_End);
        QTest::keyClick(&endEditor, Qt::Key_Space);
        QInputMethodEvent ime;
        ime.setCommitString(QStringLiteral("打字测试"));
        QApplication::sendEvent(&endEditor, &ime);
        QApplication::processEvents();
        QCOMPARE(endEditor.toPlainText(), url + QStringLiteral(" 打字测试"));
        verifyPlainTail(endEditor, url.size());

        // Reopening a saved note, moving to the end, then preedit + commit.
        NoteEditor saved;
        saved.resize(500, 300);
        saved.show();
        paste(saved, url);
        const QString html = saved.noteHtml();
        NoteEditor restored;
        restored.resize(500, 300);
        restored.show();
        restored.setEditing(true);
        restored.setFocus();
        restored.loadHtml(html);
        QTextCursor end = restored.textCursor();
        end.movePosition(QTextCursor::End);
        restored.setTextCursor(end);
        QInputMethodEvent preedit(QStringLiteral("dazi"), {});
        QApplication::sendEvent(&restored, &preedit);
        QInputMethodEvent commit;
        commit.setCommitString(QStringLiteral("打字测试"));
        QApplication::sendEvent(&restored, &commit);
        QApplication::processEvents();
        QCOMPARE(restored.toPlainText(), url + QStringLiteral("打字测试"));
        verifyPlainTail(restored, url.size());

        // Markdown link paste must not extend over following typed text.
        NoteEditor markdown;
        markdown.resize(500, 300);
        markdown.show();
        markdown.setEditing(true);
        markdown.setFocus();
        paste(markdown, QStringLiteral("[x](https://example.com)"));
        QTest::keyClick(&markdown, Qt::Key_Space);
        QInputMethodEvent markdownIme;
        markdownIme.setCommitString(QStringLiteral("打字测试"));
        QApplication::sendEvent(&markdown, &markdownIme);
        QApplication::processEvents();
        QCOMPARE(markdown.toPlainText(), QStringLiteral("x 打字测试"));
        verifyPlainTail(markdown, 1);

        // A pasted prose description followed by typing keeps only the URL linked.
        NoteEditor prose;
        prose.resize(500, 300);
        prose.show();
        prose.setEditing(true);
        prose.setFocus();
        paste(prose, url + QStringLiteral(" 描述"));
        QTextCursor proseEnd = prose.textCursor();
        proseEnd.movePosition(QTextCursor::End);
        prose.setTextCursor(proseEnd);
        QTest::keyClick(&prose, Qt::Key_Space);
        QInputMethodEvent proseIme;
        proseIme.setCommitString(QStringLiteral("追加"));
        QApplication::sendEvent(&prose, &proseIme);
        QApplication::processEvents();
        QCOMPARE(prose.toPlainText(), url + QStringLiteral(" 描述 追加"));
        verifyPlainTail(prose, url.size());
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

    void systemdUnitNamesAreNotLinked()
    {
        NoteEditor editor;
        editor.resize(500, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        QTest::keyClicks(&editor, QStringLiteral("1."));
        QTest::keyClick(&editor, Qt::Key_Space);
        QTest::keyClicks(&editor, QStringLiteral("systemctl --user restart dde-session@x11.service"));
        QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();

        QVERIFY(editor.document()->findBlockByNumber(0).textList());
        const QTextBlock nextBlock = editor.document()->findBlockByNumber(1);
        QVERIFY(nextBlock.isValid());
        QVERIFY(nextBlock.textList());

        const QString token = QStringLiteral("dde-session@x11.service");
        const int position = editor.toPlainText().indexOf(token);
        QVERIFY(position >= 0);
        const QColor linkColor = Theme::notePalette(NoteColor::Yellow).link;
        for (int i = 0; i < token.size(); ++i) {
            QTextCursor probe(editor.document());
            probe.setPosition(position + i + 1);
            const QTextCharFormat format = probe.charFormat();
            QVERIFY(!format.isAnchor());
            QVERIFY(!format.fontUnderline());
            QVERIFY(format.foreground().color() != linkColor);
        }

        // The continued list item must not inherit the link format.
        const QTextCharFormat nextFormat = nextBlock.charFormat();
        QVERIFY(!nextFormat.isAnchor());
        QVERIFY(!nextFormat.fontUnderline());
        QVERIFY(nextFormat.foreground().color() != linkColor);
        QVERIFY(!editor.currentCharFormat().isAnchor());
        QVERIFY(!editor.currentCharFormat().fontUnderline());

        QTest::keyClicks(&editor, QStringLiteral("next"));
        QApplication::processEvents();
        const int nextPosition = editor.toPlainText().indexOf(QStringLiteral("next"));
        QVERIFY(nextPosition >= 0);
        QTextCursor nextProbe(editor.document());
        nextProbe.setPosition(nextPosition + 1);
        QVERIFY(!nextProbe.charFormat().isAnchor());
        QVERIFY(!nextProbe.charFormat().fontUnderline());
        QVERIFY(nextProbe.charFormat().foreground().color() != linkColor);

        // Pasting the same systemd unit command must keep it plain as well.
        NoteEditor pasteEditor;
        pasteEditor.resize(500, 300);
        pasteEditor.show();
        paste(pasteEditor, QStringLiteral("systemctl --user restart dde-session@x11.service"));
        const int pastePosition = pasteEditor.toPlainText().indexOf(token);
        QVERIFY(pastePosition >= 0);
        QTextCursor pasteProbe(pasteEditor.document());
        pasteProbe.setPosition(pastePosition + 1);
        QVERIFY(!pasteProbe.charFormat().isAnchor());
        QVERIFY(!pasteProbe.charFormat().fontUnderline());
    }

    void inlineCodeClearsLinkFormatting()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        paste(editor, QStringLiteral("https://example.com"));
        editor.selectAll();
        QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
        QApplication::processEvents();

        QCOMPARE(editor.toPlainText(), QStringLiteral(" https://example.com "));
        QVERIFY(!charIsInlineCode(editor, 0));
        QTextCursor probe(editor.document());
        probe.setPosition(2);
        const QTextCharFormat format = probe.charFormat();
        QVERIFY(format.fontFixedPitch());
        QVERIFY(!format.isAnchor());
        QVERIFY(!format.fontUnderline());
        QCOMPARE(format.foreground().color(),
                 Theme::notePalette(NoteColor::Yellow).ink);
        QVERIFY(!charIsInlineCode(editor, editor.toPlainText().size() - 1));
    }

    void emailEnterDoesNotLeakLinkFormat()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.show();
        editor.setEditing(true);
        editor.setFocus();
        QTest::keyClicks(&editor, QStringLiteral("mail@example.com"));
        QTest::keyClick(&editor, Qt::Key_Return);
        QApplication::processEvents();

        QTextCursor mailProbe(editor.document());
        mailProbe.setPosition(1);
        QVERIFY(mailProbe.charFormat().isAnchor());
        QCOMPARE(mailProbe.charFormat().anchorHref(), QStringLiteral("mailto:mail@example.com"));

        const QTextBlock secondBlock = editor.document()->findBlockByNumber(1);
        QVERIFY(secondBlock.isValid());
        const QTextCharFormat secondFormat = secondBlock.charFormat();
        QVERIFY(!secondFormat.isAnchor());
        QVERIFY(!secondFormat.fontUnderline());
        QCOMPARE(secondFormat.foreground().color(),
                 Theme::notePalette(NoteColor::Yellow).ink);
        QVERIFY(!editor.currentCharFormat().isAnchor());
        QVERIFY(!editor.currentCharFormat().fontUnderline());

        QTest::keyClicks(&editor, QStringLiteral("next"));
        QApplication::processEvents();
        const int nextPosition = editor.toPlainText().indexOf(QStringLiteral("next"));
        QVERIFY(nextPosition >= 0);
        QTextCursor nextProbe(editor.document());
        nextProbe.setPosition(nextPosition + 1);
        QVERIFY(!nextProbe.charFormat().isAnchor());
        QVERIFY(!nextProbe.charFormat().fontUnderline());
        QCOMPARE(nextProbe.charFormat().foreground().color(),
                 Theme::notePalette(NoteColor::Yellow).ink);
    }

    void bundledFontsRegisterAndProvideCjkFallback()
    {
        QVERIFY(Theme::ensureFontsLoaded());
        QVERIFY(Theme::ensureFontsLoaded()); // idempotent after the first load
        QCOMPARE(Theme::defaultFontFamily(), QStringLiteral("JetBrains Mono"));
        QCOMPARE(Theme::builtinFontDisplayName(), QStringLiteral("JetBrains Mono（内置）"));
#ifdef Q_OS_WIN
        const QStringList expectedFamilies = {
            QStringLiteral("JetBrains Mono"),
            QStringLiteral("Microsoft YaHei UI"),
            QStringLiteral("Microsoft YaHei"),
            QStringLiteral("SimHei"),
        };
#else
        const QStringList expectedFamilies = {
            QStringLiteral("JetBrains Mono"),
            QStringLiteral("WenQuanYi Micro Hei"),
            QStringLiteral("Source Han Sans SC"),
            QStringLiteral("Noto Sans CJK SC"),
        };
#endif
        QCOMPARE(Theme::defaultFontFamilies(), expectedFamilies);

        const QStringList families = QFontDatabase::families();
        QVERIFY(families.contains(QStringLiteral("JetBrains Mono")));
        const QStringList styles = QFontDatabase::styles(QStringLiteral("JetBrains Mono"));
        QVERIFY(styles.contains(QStringLiteral("Regular"), Qt::CaseInsensitive));
        QVERIFY(styles.contains(QStringLiteral("Bold"), Qt::CaseInsensitive));
        QVERIFY(styles.contains(QStringLiteral("Italic"), Qt::CaseInsensitive));
        QVERIFY(styles.contains(QStringLiteral("Bold Italic"), Qt::CaseInsensitive));

        const QFont font = Theme::editorFont(13);
        QCOMPARE(font.families(), Theme::defaultFontFamilies());
        QCOMPARE(QFontInfo(font).family(), QStringLiteral("JetBrains Mono"));
        // The CJK fallbacks are real installed families and can shape text.
        int availableFallbacks = 0;
        for (const QString &family : Theme::defaultFontFamilies().mid(1)) {
            if (families.contains(family))
                ++availableFallbacks;
        }
        QVERIFY(QFontMetricsF(font).horizontalAdvance(QStringLiteral("你好 DNote")) > 0);
        if (availableFallbacks > 0) {
            // Shaping a mixed string must split into separate glyph runs so
            // the CJK characters really come from a fallback family.
            QTextLayout layout(QStringLiteral("A你"), font);
            layout.beginLayout();
            QTextLine line = layout.createLine();
            QVERIFY(line.isValid());
            line.setLineWidth(200);
            layout.endLayout();
            const QList<QGlyphRun> runs = line.glyphRuns();
            QVERIFY(runs.size() >= 2);
            bool usedFallback = false;
            for (const QGlyphRun &run : runs) {
                QVERIFY(!run.glyphIndexes().isEmpty());
                if (run.rawFont().familyName() != Theme::defaultFontFamily())
                    usedFallback = true;
            }
            QVERIFY(usedFallback);
        } else {
            QWARN("No CJK fallback font installed; skipping glyph fallback assertion");
        }

        NoteEditor editor;
        QCOMPARE(editor.document()->defaultFont().families(), Theme::defaultFontFamilies());
        editor.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
        QCOMPARE(editor.document()->defaultFont().families(),
                 Theme::fontFamiliesFor(QStringLiteral("DejaVu Sans")));
        QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
        editor.setBaseFontPointSize(16);
        QCOMPARE(editor.document()->defaultFont().families(),
                 Theme::fontFamiliesFor(QStringLiteral("DejaVu Sans")));
        QVERIFY(Theme::codeFontFamilies().first().contains(QStringLiteral("Mono")));

        // Rewriting loaded runs keeps the complete fallback chain.
        NoteEditor source;
        source.setPlainText(QStringLiteral("hello"));
        source.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
        NoteEditor loaded;
        loaded.loadHtml(source.noteHtml());
        loaded.setDefaultFontFamily(QStringLiteral("Noto Sans"));
        QTextCursor probe(loaded.document());
        probe.setPosition(1);
        QCOMPARE(probe.charFormat().fontFamilies().toStringList(),
                 Theme::fontFamiliesFor(QStringLiteral("Noto Sans")));

        // Code blocks stay fixed-pitch even when HTML drops fontFixedPitch.
        NoteEditor codeSource;
        codeSource.setPlainText(QStringLiteral("code"));
        codeSource.toggleCodeBlock();
        NoteEditor codeLoaded;
        codeLoaded.loadHtml(codeSource.noteHtml());
        codeLoaded.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
        QTextCursor codeProbe(codeLoaded.document());
        codeProbe.setPosition(1);
        const QStringList codeFamilies = codeProbe.charFormat().fontFamilies().toStringList();
        QVERIFY(!codeFamilies.isEmpty());
        QVERIFY(codeFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
        QVERIFY(codeFamilies.first() != QStringLiteral("DejaVu Sans"));

        // Inline code survives the same round trip, while a user highlight
        // keeps following the default font like ordinary text.
        NoteEditor inlineSource;
        inlineSource.setPlainText(QStringLiteral("a code b"));
        QTextCursor inlineSelection(inlineSource.document());
        inlineSelection.setPosition(2);
        inlineSelection.setPosition(6, QTextCursor::KeepAnchor);
        inlineSource.setTextCursor(inlineSelection);
        inlineSource.toggleInlineCode();
        QVERIFY(inlineSource.currentCharFormat().fontFixedPitch());
        NoteEditor inlineLoaded;
        inlineLoaded.loadHtml(inlineSource.noteHtml());
        inlineLoaded.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
        QTextCursor inlineProbe(inlineLoaded.document());
        inlineProbe.setPosition(3);
        const QStringList inlineFamilies = inlineProbe.charFormat().fontFamilies().toStringList();
        QVERIFY(!inlineFamilies.isEmpty());
        QVERIFY(inlineFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
        QVERIFY(inlineFamilies.first() != QStringLiteral("DejaVu Sans"));
        QVERIFY(inlineProbe.charFormat().background().color().alpha() > 0);

        NoteEditor highlightSource;
        highlightSource.setPlainText(QStringLiteral("hello"));
        highlightSource.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
        NoteEditor highlighted;
        highlighted.loadHtml(highlightSource.noteHtml());
        highlighted.selectAll();
        highlighted.setHighlight(QColor(QStringLiteral("#FFE58A")));
        highlighted.setDefaultFontFamily(QStringLiteral("Noto Sans"));
        QTextCursor highlightProbe(highlighted.document());
        highlightProbe.setPosition(1);
        QCOMPARE(highlightProbe.charFormat().fontFamilies().toStringList().value(0),
                 QStringLiteral("Noto Sans"));
        QCOMPARE(highlightProbe.charFormat().background().color(), QColor(QStringLiteral("#FFE58A")));

        // Highlighted text is not inline code: toggling inline code must
        // enter code formatting instead of stripping the highlight.
        NoteEditor highlightCode;
        highlightCode.setPlainText(QStringLiteral("hello"));
        highlightCode.selectAll();
        highlightCode.setHighlight(QColor(QStringLiteral("#FFE58A")));
        QVERIFY(highlightCode.currentCharFormat().background().color().alpha() > 32);
        highlightCode.toggleInlineCode();
        QVERIFY(highlightCode.currentCharFormat().fontFixedPitch());
        QVERIFY(highlightCode.currentCharFormat().fontFamilies().toStringList().first()
                    .contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
        QVERIFY(highlightCode.currentCharFormat().background().color().alpha() <= 32);
        highlightCode.toggleInlineCode();
        QVERIFY(!highlightCode.currentCharFormat().fontFixedPitch());

        // Code + opaque highlight still stays code through HTML and font changes.
        NoteEditor codeHighlightSource;
        codeHighlightSource.setPlainText(QStringLiteral("a code b"));
        QTextCursor codeSelection(codeHighlightSource.document());
        codeSelection.setPosition(2);
        codeSelection.setPosition(6, QTextCursor::KeepAnchor);
        codeHighlightSource.setTextCursor(codeSelection);
        codeHighlightSource.toggleInlineCode();
        QTextCursor highlightSelection(codeHighlightSource.document());
        highlightSelection.setPosition(2);
        highlightSelection.setPosition(6, QTextCursor::KeepAnchor);
        codeHighlightSource.setTextCursor(highlightSelection);
        codeHighlightSource.setHighlight(QColor(QStringLiteral("#FFE58A")));
        NoteEditor codeHighlightLoaded;
        codeHighlightLoaded.loadHtml(codeHighlightSource.noteHtml());
        codeHighlightLoaded.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
        QTextCursor codeHighlightProbe(codeHighlightLoaded.document());
        codeHighlightProbe.setPosition(3);
        const QStringList codeHighlightFamilies =
            codeHighlightProbe.charFormat().fontFamilies().toStringList();
        QVERIFY(!codeHighlightFamilies.isEmpty());
        QVERIFY(codeHighlightFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
        QVERIFY(codeHighlightFamilies.first() != QStringLiteral("DejaVu Sans"));
    }

    void cjkFallbackMatchesLatinLineMetrics()
    {
        auto checkBlocks = [](NoteEditor &editor, int expectedBlocks) {
            QCOMPARE(editor.document()->blockCount(), expectedBlocks);
            const QTextBlock first = editor.document()->firstBlock();
            QVERIFY(first.layout());
            const QTextLine reference = first.layout()->lineAt(0);
            QVERIFY(reference.isValid());
            for (int i = 0; i < expectedBlocks; ++i) {
                const QTextBlock block = editor.document()->findBlockByNumber(i);
                QVERIFY(block.isValid());
                QVERIFY(block.textList());
                QVERIFY(block.layout());
                const QTextLine line = block.layout()->lineAt(0);
                QVERIFY(line.isValid());
                QCOMPARE(line.height(), reference.height());
                QCOMPARE(line.ascent(), reference.ascent());
                QCOMPARE(line.descent(), reference.descent());
                QCOMPARE(line.y(), reference.y());
                const QRect cursor = editor.cursorRect(QTextCursor(block));
                QCOMPARE(cursor.height(), qRound(reference.height()));
            }
        };

        NoteEditor ordered;
        ordered.resize(800, 400);
        ordered.show();
        ordered.setEditing(true);
        ordered.setFocus();
        paste(ordered, QStringLiteral(
            "1. abcdefg\n"
            "2. 中文展示\n"
            "3. https://github.com/linuxdeepin/treeland/pull/1859 中文说明\n"
            "4. zhong'wen'zhan'shi"));
        QApplication::processEvents();
        checkBlocks(ordered, 4);
        const QTextLine reference = ordered.document()->firstBlock().layout()->lineAt(0);
        QVERIFY(reference.height() <= 20.5);
        QVERIFY(reference.ascent() <= 15.5);

        NoteEditor bullet;
        bullet.resize(500, 400);
        bullet.show();
        paste(bullet, QStringLiteral("- aasdb\n- 中文展示\n- 链接说明"));
        QApplication::processEvents();
        checkBlocks(bullet, 3);
    }

    void lineHeightsApplyToBodyHeadingsAndCodeAndSurviveRoundTrip()
    {
        NoteEditor editor;
        // The initial block of a fresh editor must already carry the body height.
        QCOMPARE(minimumLineHeight(editor.document()->firstBlock()), 26.1);

        editor.setPlainText(QStringLiteral("body\nheading\ncode"));
        QCOMPARE(editor.document()->blockCount(), 3);
        for (QTextBlock block = editor.document()->firstBlock(); block.isValid(); block = block.next())
            QCOMPARE(minimumLineHeight(block), 26.1);

        moveCursorToBlock(editor, 1);
        editor.setHeadingLevel(2);
        moveCursorToBlock(editor, 2);
        editor.toggleCodeBlock();
        QCOMPARE(minimumLineHeight(editor.document()->findBlockByNumber(0)), 26.1);
        QCOMPARE(minimumLineHeight(editor.document()->findBlockByNumber(1)), 34.0);
        QCOMPARE(minimumLineHeight(editor.document()->findBlockByNumber(2)), 20.3);

        // HTML round trips must keep the three line heights and stay clean.
        NoteEditor restored;
        restored.loadHtml(editor.noteHtml());
        QVERIFY(restored.document()->blockCount() >= 3);
        QCOMPARE(minimumLineHeight(restored.document()->findBlockByNumber(0)), 26.1);
        QCOMPARE(minimumLineHeight(restored.document()->findBlockByNumber(1)), 34.0);
        QCOMPARE(minimumLineHeight(restored.document()->findBlockByNumber(2)), 20.3);
        QCOMPARE(restored.document()->availableUndoSteps(), 0);
        QCOMPARE(restored.document()->isModified(), false);

        // A saved note with no line-height metadata must be migrated on load.
        NoteEditor legacy;
        legacy.loadHtml(QStringLiteral("<p>old</p><h1>title</h1>"));
        QCOMPARE(minimumLineHeight(legacy.document()->findBlockByNumber(0)), 26.1);
        QCOMPARE(minimumLineHeight(legacy.document()->findBlockByNumber(1)), 38.0);
        QCOMPARE(legacy.document()->availableUndoSteps(), 0);
        QCOMPARE(legacy.document()->isModified(), false);

        NoteEditor empty;
        empty.loadHtml(QString());
        QCOMPARE(minimumLineHeight(empty.document()->firstBlock()), 26.1);
        QCOMPARE(empty.document()->availableUndoSteps(), 0);
        QCOMPARE(empty.document()->isModified(), false);
    }

    void lineHeightsFollowBlockConversionsAndNewBlocks()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("one\ntwo\nthree"));

        moveCursorToBlock(editor, 0);
        editor.toggleCodeBlock();
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 20.3);
        editor.clearFormatting();
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 26.1);

        moveCursorToBlock(editor, 1);
        editor.toggleBulletList();
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 26.1);
        editor.toggleBulletList();
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 26.1);
        editor.toggleTodo();
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 26.1);
        editor.toggleQuote();
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 26.1);

        moveCursorToBlock(editor, 2);
        editor.setHeadingLevel(1);
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 38.0);
        editor.setHeadingLevel(0);
        QCOMPARE(minimumLineHeight(editor.textCursor().block()), 26.1);

        // Enter after a heading starts a body paragraph with the body height.
        NoteEditor headingEnter;
        headingEnter.setPlainText(QStringLiteral("title"));
        QTextCursor headingCursor = headingEnter.textCursor();
        headingCursor.movePosition(QTextCursor::EndOfBlock);
        headingEnter.setTextCursor(headingCursor);
        headingEnter.setHeadingLevel(1);
        QCOMPARE(minimumLineHeight(headingEnter.textCursor().block()), 38.0);
        QTest::keyClick(&headingEnter, Qt::Key_Return);
        QCOMPARE(headingEnter.document()->blockCount(), 2);
        QCOMPARE(minimumLineHeight(headingEnter.document()->findBlockByNumber(0)), 38.0);
        QCOMPARE(minimumLineHeight(headingEnter.document()->findBlockByNumber(1)), 26.1);

        // Enter inside a code block returns to a body paragraph at 162%.
        NoteEditor codeEnter;
        codeEnter.setPlainText(QStringLiteral("code"));
        QTextCursor codeCursor = codeEnter.textCursor();
        codeCursor.movePosition(QTextCursor::EndOfBlock);
        codeEnter.setTextCursor(codeCursor);
        codeEnter.toggleCodeBlock();
        QCOMPARE(minimumLineHeight(codeEnter.textCursor().block()), 20.3);
        QTest::keyClick(&codeEnter, Qt::Key_Return);
        QCOMPARE(codeEnter.document()->blockCount(), 2);
        QCOMPARE(minimumLineHeight(codeEnter.document()->findBlockByNumber(0)), 20.3);
        QCOMPARE(minimumLineHeight(codeEnter.document()->findBlockByNumber(1)), 26.1);

        // Ctrl+Enter and Backspace at block start both return to body height.
        NoteEditor codeExit;
        codeExit.setPlainText(QStringLiteral("code"));
        QTextCursor codeExitCursor = codeExit.textCursor();
        codeExitCursor.movePosition(QTextCursor::EndOfBlock);
        codeExit.setTextCursor(codeExitCursor);
        codeExit.toggleCodeBlock();
        QTest::keyClick(&codeExit, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(codeExit.document()->blockCount(), 2);
        QCOMPARE(minimumLineHeight(codeExit.document()->findBlockByNumber(1)), 26.1);

        NoteEditor headingExit;
        headingExit.setPlainText(QStringLiteral("title"));
        headingExit.setHeadingLevel(2);
        QTextCursor headingStart = headingExit.textCursor();
        headingStart.movePosition(QTextCursor::StartOfBlock);
        headingExit.setTextCursor(headingStart);
        QTest::keyClick(&headingExit, Qt::Key_Backspace);
        QCOMPARE(headingExit.headingLevel(), 0);
        QCOMPARE(minimumLineHeight(headingExit.document()->firstBlock()), 26.1);

        // Deleting an indented todo block resets it to a clean body block.
        NoteEditor cleared;
        cleared.setPlainText(QStringLiteral("☐ task"));
        QTextCursor clearedCursor = cleared.textCursor();
        clearedCursor.movePosition(QTextCursor::StartOfBlock);
        cleared.setTextCursor(clearedCursor);
        QTest::keyClick(&cleared, Qt::Key_Tab);
        QTest::keyClick(&cleared, Qt::Key_Tab);
        QVERIFY(cleared.textCursor().blockFormat().leftMargin() > 0);
        cleared.selectAll();
        QTest::keyClick(&cleared, Qt::Key_Delete);
        QVERIFY(cleared.document()->isEmpty());
        QCOMPARE(cleared.textCursor().blockFormat().leftMargin(), 0.0);
        QCOMPARE(minimumLineHeight(cleared.document()->firstBlock()), 26.1);
    }

    void lineHeightsApplyToTablesImagesAndMarkdownBlocks()
    {
        NoteEditor tableEditor;
        tableEditor.insertTable(2, 2);
        QTextTable *table = findTable(tableEditor);
        QVERIFY(table);
        for (int row = 0; row < table->rows(); ++row) {
            for (int column = 0; column < table->columns(); ++column) {
                const QTextBlock block = table->cellAt(row, column).firstCursorPosition().block();
                QCOMPARE(minimumLineHeight(block), 26.1);
            }
        }
        tableEditor.addTableRowAfter();
        tableEditor.addTableColumnAfter();
        QCOMPARE(table->rows(), 3);
        QCOMPARE(table->columns(), 3);
        for (int row = 0; row < table->rows(); ++row) {
            for (int column = 0; column < table->columns(); ++column) {
                const QTextBlock block = table->cellAt(row, column).firstCursorPosition().block();
                QCOMPARE(minimumLineHeight(block), 26.1);
            }
        }
        NoteEditor restoredTable;
        restoredTable.loadHtml(tableEditor.noteHtml());
        QTextTable *restored = findTable(restoredTable);
        QVERIFY(restored);
        for (int row = 0; row < restored->rows(); ++row) {
            for (int column = 0; column < restored->columns(); ++column) {
                const QTextBlock block = restored->cellAt(row, column).firstCursorPosition().block();
                QCOMPARE(minimumLineHeight(block), 26.1);
            }
        }

        NoteEditor imageEditor;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/image.png");
        QImage image(40, 20, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(path));
        imageEditor.resize(400, 300);
        imageEditor.show();
        imageEditor.insertImagePath(path);
        for (QTextBlock block = imageEditor.document()->firstBlock(); block.isValid(); block = block.next())
            QCOMPARE(minimumLineHeight(block), 26.1);

        NoteEditor markdown;
        markdown.resize(500, 400);
        markdown.show();
        paste(markdown, QStringLiteral("# 标题\n正文\n- 列表\n> 引用\n```\ncode\n```\n"
                                       "| A | B |\n| --- | --- |\n| 1 | 2 |"));
        QVERIFY(markdown.document()->blockCount() >= 8);
        QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(0)), 38.0);
        QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(1)), 26.1);
        QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(2)), 26.1);
        QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(3)), 26.1);
        QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(4)), 20.3);
        QTextTable *markdownTable = findTable(markdown);
        QVERIFY(markdownTable);
        QCOMPARE(minimumLineHeight(markdownTable->cellAt(0, 0).firstCursorPosition().block()), 26.1);
        QCOMPARE(minimumLineHeight(markdownTable->cellAt(1, 0).firstCursorPosition().block()), 26.1);
    }

    void pastedBlocksGetStandardLineHeightsInOneUndoStep()
    {
        NoteEditor richEditor;
        richEditor.resize(500, 400);
        richEditor.show();
        auto *rich = new QMimeData;
        rich->setHtml(QStringLiteral(
            "<h2>heading</h2>"
            "<p style=\"line-height:300%\">body</p>"
            "<p style=\"background-color:rgba(0,0,0,0.06)\">code</p>"));
        rich->setText(QStringLiteral("heading\nbody\ncode"));
        QApplication::clipboard()->setMimeData(rich);
        QTest::keyClick(&richEditor, Qt::Key_V, Qt::ControlModifier);

        auto blockWithText = [&richEditor](const QString &text) {
            for (QTextBlock block = richEditor.document()->firstBlock();
                 block.isValid(); block = block.next()) {
                if (block.text().trimmed() == text)
                    return block;
            }
            return QTextBlock();
        };
        const QTextBlock headingBlock = blockWithText(QStringLiteral("heading"));
        const QTextBlock bodyBlock = blockWithText(QStringLiteral("body"));
        const QTextBlock codeBlock = blockWithText(QStringLiteral("code"));
        QVERIFY(headingBlock.isValid());
        QVERIFY(bodyBlock.isValid());
        QVERIFY(codeBlock.isValid());
        QCOMPARE(minimumLineHeight(headingBlock), 34.0);
        QCOMPARE(minimumLineHeight(bodyBlock), 26.1);
        QCOMPARE(minimumLineHeight(codeBlock), 20.3);
        QVERIFY(richEditor.document()->availableUndoSteps() > 0);
        richEditor.undo();
        QVERIFY(richEditor.toPlainText().isEmpty());

        NoteEditor plainEditor;
        plainEditor.resize(500, 400);
        plainEditor.show();
        paste(plainEditor, QStringLiteral("plain one\nplain two"));
        QCOMPARE(plainEditor.document()->blockCount(), 2);
        QCOMPARE(minimumLineHeight(plainEditor.document()->findBlockByNumber(0)), 26.1);
        QCOMPARE(minimumLineHeight(plainEditor.document()->findBlockByNumber(1)), 26.1);
        QVERIFY(plainEditor.document()->availableUndoSteps() > 0);
        plainEditor.undo();
        QVERIFY(plainEditor.toPlainText().isEmpty());
    }

    // Yuque-aligned layout metrics: body/heading sizes, CSS-like line boxes
    // and collapsed spacing between blocks.
    void yuqueTypographyAndBlockSpacing()
    {
        NoteEditor editor;
        editor.setPlainText(QStringLiteral("Title\nSub\nSection\nBody one\nBody two"));
        moveCursorToBlock(editor, 0);
        editor.setHeadingLevel(1);
        moveCursorToBlock(editor, 1);
        editor.setHeadingLevel(2);
        moveCursorToBlock(editor, 2);
        editor.setHeadingLevel(3);

        QCOMPARE(editor.document()->defaultFont().pointSizeF(), 11.0);
        const QTextBlock h1 = editor.document()->findBlockByNumber(0);
        const QTextBlock h2 = editor.document()->findBlockByNumber(1);
        const QTextBlock h3 = editor.document()->findBlockByNumber(2);
        const QTextBlock body1 = editor.document()->findBlockByNumber(3);
        const QTextBlock body2 = editor.document()->findBlockByNumber(4);
        auto blockFont = [](const QTextBlock &block) {
            QTextCursor probe(block);
            probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            return probe.charFormat();
        };
        QCOMPARE(blockFont(h1).fontPointSize(), 21.0);
        QCOMPARE(blockFont(h2).fontPointSize(), 18.0);
        QCOMPARE(blockFont(h3).fontPointSize(), 15.0);
        QCOMPARE(minimumLineHeight(h1), 38.0);
        QCOMPARE(minimumLineHeight(h2), 34.0);
        QCOMPARE(minimumLineHeight(h3), 30.0);
        QCOMPARE(minimumLineHeight(body1), 26.1);
        QCOMPARE(h1.blockFormat().bottomMargin(), 0.0); // bottom spacing lives on the next top margin
        QCOMPARE(h2.blockFormat().topMargin(), 34.0);
        QCOMPARE(h3.blockFormat().topMargin(), 30.0);
        QCOMPARE(body1.blockFormat().topMargin(), 15.0);
        QCOMPARE(body2.blockFormat().topMargin(), 7.83);
    }

    void yuqueListsTodosQuoteInlineCodeAndRule()
    {
        NoteEditor editor;
        editor.resize(400, 500);
        editor.show();
        QCOMPARE(editor.document()->indentWidth(), 30.0);

        editor.setPlainText(QStringLiteral("☐ task\n☐ done"));
        QTextBlock first = editor.document()->findBlockByNumber(0);
        QCOMPARE(first.blockFormat().leftMargin(), 12.0);
        QCOMPARE(editor.document()->findBlockByNumber(1).blockFormat().topMargin(), 3.915);
        QTextCursor glyphProbe(first);
        glyphProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(glyphProbe.charFormat().foreground().color().alpha(), 0);
        // Checking an item changes only the box, not the text weight/strike.
        const QRect line = editor.cursorRect(QTextCursor(first));
        const QPoint checkPoint(line.left() + 2, line.center().y());
        QMouseEvent press(QEvent::MouseButtonPress, checkPoint, checkPoint,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(editor.viewport(), &press);
        QVERIFY(editor.document()->findBlockByNumber(0).text().startsWith(QStringLiteral("☑ ")));
        QTextCursor bodyProbe(editor.document()->findBlockByNumber(0));
        bodyProbe.setPosition(first.position() + 2);
        QVERIFY(!bodyProbe.charFormat().fontStrikeOut());
        QCOMPARE(bodyProbe.charFormat().foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);

        NoteEditor quoteEditor;
        quoteEditor.setPlainText(QStringLiteral("> quote"));
        quoteEditor.selectAll();
        quoteEditor.toggleQuote();
        QCOMPARE(quoteEditor.document()->firstBlock().blockFormat().leftMargin(), 10.0);
        QCOMPARE(quoteEditor.document()->firstBlock().blockFormat().topMargin(), 10.0);
        QTextCursor quoteProbe(quoteEditor.document()->firstBlock());
        quoteProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(quoteProbe.charFormat().foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);

        NoteEditor inlineEditor;
        inlineEditor.setPlainText(QStringLiteral("code"));
        inlineEditor.selectAll();
        inlineEditor.toggleInlineCode();
        const QTextCharFormat inlineFormat = inlineEditor.currentCharFormat();
        QCOMPARE(inlineFormat.fontPointSize(), 11.0);
        QVERIFY(inlineFormat.fontFixedPitch());
        QCOMPARE(inlineFormat.background().color().alpha(), 1);

        NoteEditor ruleEditor;
        ruleEditor.setPlainText(QStringLiteral("before\n---\nafter"));
        QTextCursor ruleScroll(ruleEditor.document()->findBlockByNumber(1));
        ruleEditor.setTextCursor(ruleScroll);
        ruleEditor.insertHorizontalRule();
        QTextBlock rule;
        for (QTextBlock block = ruleEditor.document()->firstBlock(); block.isValid(); block = block.next()) {
            if (block.text().size() == 32 && block.text().count(QChar(0x2500)) == 32)
                rule = block;
        }
        QVERIFY(rule.isValid());
        QCOMPARE(minimumLineHeight(rule), 31.0);
        QTextCursor ruleProbe(rule);
        ruleProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(ruleProbe.charFormat().foreground().color().alpha(), 0);
    }

    void yuqueCodeBlockAndTableStyling()
    {
        NoteEditor editor;
        editor.resize(500, 500);
        editor.show();
        paste(editor, QStringLiteral("```\nline1\nline2\n```"));
        QCOMPARE(editor.document()->blockCount(), 2);
        for (int i = 0; i < 2; ++i) {
            const QTextBlock block = editor.document()->findBlockByNumber(i);
            QCOMPARE(block.blockFormat().leftMargin(), 48.0);
            QCOMPARE(block.blockFormat().rightMargin(), 0.0);
            QCOMPARE(block.blockFormat().background().color().alpha(), 1);
            QCOMPARE(minimumLineHeight(block), 20.3);
            QTextCursor probe(block);
            probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            QCOMPARE(probe.charFormat().fontPointSize(), 10.5);
            QVERIFY(probe.charFormat().fontFixedPitch());
        }
        QCOMPARE(editor.document()->findBlockByNumber(0).blockFormat().topMargin(), 11.0);
        QCOMPARE(editor.document()->findBlockByNumber(1).blockFormat().bottomMargin(), 9.0);

        NoteEditor tableEditor;
        tableEditor.insertTable(2, 2);
        QTextTable *table = findTable(tableEditor);
        QVERIFY(table);
        const QTextTableFormat tableFormat = table->format().toTableFormat();
        QVERIFY(tableFormat.borderCollapse());
        QCOMPARE(tableFormat.cellPadding(), 0.0);
        QCOMPARE(tableFormat.topMargin(), 7.83);
        QCOMPARE(tableFormat.bottomMargin(), 0.0);
        const QTextTableCellFormat cellFormat =
            table->cellAt(0, 0).format().toTableCellFormat();
        QCOMPARE(cellFormat.topPadding(), 5.0);
        QCOMPARE(cellFormat.bottomPadding(), 5.0);
        QCOMPARE(cellFormat.leftPadding(), 8.0);
        QCOMPARE(cellFormat.rightPadding(), 8.0);
        QCOMPARE(cellFormat.topBorder(), 1.0);
        QVERIFY(cellFormat.background().style() == Qt::NoBrush
                || cellFormat.background().color().alpha() == 0);
        const QTextBlock cellBlock = table->cellAt(0, 0).firstCursorPosition().block();
        QCOMPARE(cellBlock.blockFormat().topMargin(), 0.0);
        QCOMPARE(minimumLineHeight(cellBlock), 26.1);
    }

    void legacyLayoutMigratesFontsAndBlocks()
    {
        NoteEditor editor;
        editor.setLegacyLayout(true);
        editor.loadHtml(QStringLiteral(
            "<p><span style=\"font-size:13pt\">body</span></p>"
            "<h1><span style=\"font-size:19pt\">title</span></h1>"
            "<p style=\"margin-left:16px\">quote</p>"
            "<p style=\"margin-left:60px\">☐ task</p>"
            "<p style=\"background-color:rgba(0,0,0,0.06)\"><span style=\"font-size:11.5pt\">code</span></p>"));
        QCOMPARE(editor.document()->blockCount(), 5);
        QTextCursor body(editor.document()->findBlockByNumber(0));
        body.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(body.charFormat().fontPointSize(), 11.0);
        QCOMPARE(editor.document()->findBlockByNumber(1).blockFormat().leftMargin(), 0.0);
        QTextCursor heading(editor.document()->findBlockByNumber(1));
        heading.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(heading.charFormat().fontPointSize(), 21.0);
        QCOMPARE(editor.document()->findBlockByNumber(2).blockFormat().leftMargin(), 10.0);
        QCOMPARE(editor.todoLevel(editor.document()->findBlockByNumber(3)), 2);
        const QTextBlock code = editor.document()->findBlockByNumber(4);
        QVERIFY(code.blockFormat().boolProperty(QTextFormat::UserProperty + 2));
        QTextCursor codeProbe(code);
        codeProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(codeProbe.charFormat().fontPointSize(), 10.5);
        QVERIFY(codeProbe.charFormat().fontFixedPitch());
    }

    void foldAndUnfoldRenormalizeSpacing()
    {
        NoteEditor editor;
        editor.resize(400, 400);
        editor.show();
        editor.setPlainText(QStringLiteral("☐ parent\nHeading\nbody"));
        moveCursorToBlock(editor, 1);
        editor.setHeadingLevel(2);
        QTextCursor childCursor(editor.document()->findBlockByNumber(1));
        QTextBlockFormat childFormat = childCursor.blockFormat();
        childFormat.setLeftMargin(42.0); // defers to the todo parent above
        childCursor.setBlockFormat(childFormat);
        moveCursorToBlock(editor, 0);
        QApplication::processEvents();
        QCOMPARE(editor.document()->findBlockByNumber(2).blockFormat().topMargin(), 17.0);

        QTest::keyClick(&editor, Qt::Key_Period, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());
        QCOMPARE(editor.document()->findBlockByNumber(2).blockFormat().topMargin(), 3.915);

        QTest::keyClick(&editor, Qt::Key_Period, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(editor.document()->findBlockByNumber(1).isVisible());
        QCOMPARE(editor.document()->findBlockByNumber(1).blockFormat().topMargin(), 34.0);
        QCOMPARE(editor.document()->findBlockByNumber(2).blockFormat().topMargin(), 17.0);
    }

    void layoutNormalizationStaysInOneUndoStep()
    {
        NoteEditor quoteEditor;
        quoteEditor.setPlainText(QStringLiteral("quote"));
        quoteEditor.toggleQuote();
        quoteEditor.undo();
        QVERIFY(!quoteEditor.inQuote());
        QCOMPARE(quoteEditor.document()->availableUndoSteps(), 0);
        QCOMPARE(quoteEditor.document()->firstBlock().blockFormat().leftMargin(), 0.0);
        QCOMPARE(quoteEditor.document()->firstBlock().blockFormat().topMargin(), 0.0);

        NoteEditor codeEditor;
        codeEditor.setPlainText(QStringLiteral("code"));
        codeEditor.toggleCodeBlock();
        codeEditor.undo();
        QVERIFY(!codeEditor.inCodeBlock());
        QCOMPARE(codeEditor.document()->availableUndoSteps(), 0);
        QVERIFY(!hasVisibleBackgroundForTest(codeEditor.document()->firstBlock().blockFormat().background()));
        QCOMPARE(codeEditor.document()->firstBlock().blockFormat().leftMargin(), 0.0);

        NoteEditor ruleEditor;
        ruleEditor.setPlainText(QStringLiteral("text"));
        QTextCursor end = ruleEditor.textCursor();
        end.movePosition(QTextCursor::EndOfBlock);
        ruleEditor.setTextCursor(end);
        const int blocksBefore = ruleEditor.document()->blockCount();
        ruleEditor.insertHorizontalRule();
        ruleEditor.undo();
        QCOMPARE(ruleEditor.document()->blockCount(), blocksBefore);
        QCOMPARE(ruleEditor.document()->availableUndoSteps(), 0);

        NoteEditor fontEditor;
        fontEditor.setPlainText(QStringLiteral("body"));
        QTest::keyClick(&fontEditor, Qt::Key_X);
        QCOMPARE(fontEditor.toPlainText(), QStringLiteral("xbody"));
        fontEditor.setBaseFontPointSize(16);
        QTextCursor fontProbe(fontEditor.document());
        fontProbe.setPosition(2);
        fontProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(fontProbe.charFormat().fontPointSize(), 16.0);
        fontEditor.undo();
        QCOMPARE(fontEditor.toPlainText(), QStringLiteral("xbody"));
        fontProbe.setPosition(2);
        fontProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(fontProbe.charFormat().fontPointSize(), 0.0);
        QCOMPARE(fontEditor.document()->availableUndoSteps(), 1);

        NoteEditor emptyFont;
        QCOMPARE(minimumLineHeight(emptyFont.document()->firstBlock()), 26.1);
        emptyFont.setBaseFontPointSize(16);
        QVERIFY(minimumLineHeight(emptyFont.document()->firstBlock()) > 30.0);
        QCOMPARE(emptyFont.document()->availableUndoSteps(), 0);
        QVERIFY(!emptyFont.document()->isModified());
        emptyFont.show();
        QTest::keyClicks(&emptyFont, QStringLiteral("x"));
        QVERIFY(minimumLineHeight(emptyFont.document()->firstBlock()) > 30.0);

        NoteEditor shortcutUndo;
        shortcutUndo.show();
        shortcutUndo.setPlainText(QStringLiteral("quote"));
        shortcutUndo.toggleQuote();
        QVERIFY(shortcutUndo.inQuote());
        QTest::keyClick(&shortcutUndo, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(!shortcutUndo.inQuote());
        QTest::keyClick(&shortcutUndo, Qt::Key_Y, Qt::ControlModifier);
        QVERIFY(shortcutUndo.inQuote());

        NoteEditor exitEditor;
        exitEditor.setPlainText(QStringLiteral("code"));
        QTextCursor exitCursor = exitEditor.textCursor();
        exitCursor.movePosition(QTextCursor::EndOfBlock);
        exitEditor.setTextCursor(exitCursor);
        exitEditor.toggleCodeBlock();
        QTest::keyClick(&exitEditor, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(exitEditor.document()->blockCount(), 2);
        QVERIFY(!exitEditor.inCodeBlock());
        exitEditor.undo();
        QCOMPARE(exitEditor.document()->blockCount(), 1);
        QVERIFY(exitEditor.inCodeBlock());
    }

    void replacingStructuredTextRenormalizesLayout()
    {
        NoteEditor todoEditor;
        todoEditor.setPlainText(QStringLiteral("☐ task\nbody"));
        QVERIFY(todoEditor.document()->findBlockByNumber(1).blockFormat().topMargin() < 5.0);
        QTextCursor todoSelection(todoEditor.document());
        todoSelection.setPosition(0);
        todoSelection.setPosition(todoEditor.document()->firstBlock().length() - 1,
                                  QTextCursor::KeepAnchor);
        todoEditor.setTextCursor(todoSelection);
        QTest::keyClick(&todoEditor, Qt::Key_X);
        QCOMPARE(todoEditor.document()->firstBlock().text(), QStringLiteral("x"));
        QCOMPARE(todoEditor.document()->findBlockByNumber(1).blockFormat().topMargin(), 7.83);

        NoteEditor ruleEditor;
        ruleEditor.setPlainText(QStringLiteral("before"));
        QTextCursor end = ruleEditor.textCursor();
        end.movePosition(QTextCursor::EndOfBlock);
        ruleEditor.setTextCursor(end);
        ruleEditor.insertHorizontalRule();
        QTextBlock ruleBlock;
        for (QTextBlock block = ruleEditor.document()->firstBlock(); block.isValid(); block = block.next()) {
            if (block.text() == QStringLiteral("────────────────────────────────"))
                ruleBlock = block;
        }
        QVERIFY(ruleBlock.isValid());
        QCOMPARE(minimumLineHeight(ruleBlock), 31.0);
        QTextCursor ruleSelection(ruleBlock);
        ruleSelection.setPosition(ruleBlock.position());
        ruleSelection.setPosition(ruleBlock.position() + ruleBlock.length() - 1,
                                  QTextCursor::KeepAnchor);
        ruleEditor.setTextCursor(ruleSelection);
        QTest::keyClick(&ruleEditor, Qt::Key_X);
        QTextBlock replaced = ruleEditor.document()->findBlockByNumber(ruleBlock.blockNumber());
        QCOMPARE(replaced.text(), QStringLiteral("x"));
        QCOMPARE(minimumLineHeight(replaced), 26.1);

        NoteEditor imeEditor;
        imeEditor.setPlainText(QStringLiteral("☐ task\nbody"));
        QTextCursor imeSelection(imeEditor.document());
        imeSelection.setPosition(0);
        imeSelection.setPosition(imeEditor.document()->firstBlock().length() - 1,
                                  QTextCursor::KeepAnchor);
        imeEditor.setTextCursor(imeSelection);
        QInputMethodEvent ime;
        ime.setCommitString(QStringLiteral("x"));
        QApplication::sendEvent(&imeEditor, &ime);
        QCOMPARE(imeEditor.document()->firstBlock().text(), QStringLiteral("x"));
        QCOMPARE(imeEditor.document()->findBlockByNumber(1).blockFormat().topMargin(), 7.83);
    }

    void monospaceBodyFontIsNotMistakenForInlineCode()
    {
        NoteEditor source;
        source.setNoteFontFamily(QStringLiteral("DejaVu Sans Mono"));
        source.setPlainText(QStringLiteral("hello"));
        NoteEditor loaded;
        loaded.loadHtml(source.noteHtml());
        QTextCursor probe(loaded.document());
        probe.setPosition(2);
        QVERIFY(!probe.charFormat().fontFixedPitch());
        QVERIFY(!hasVisibleBackgroundForTest(probe.charFormat().background()));

        loaded.selectAll();
        loaded.toggleInlineCode();
        QVERIFY(loaded.currentCharFormat().fontFixedPitch());
        QCOMPARE(loaded.currentCharFormat().background().color().alpha(), 1);
        QCOMPARE(loaded.currentCharFormat().fontFamilies().toStringList(), Theme::codeFontFamilies());

        NoteEditor legacy;
        legacy.setLegacyLayout(true);
        legacy.loadHtml(QStringLiteral(
            "<p><span style=\"font-family:'DejaVu Sans Mono'; font-size:13pt\">body</span></p>"));
        QTextCursor legacyProbe(legacy.document()->firstBlock());
        legacyProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(legacyProbe.charFormat().fontPointSize(), 11.0);
        QVERIFY(!legacyProbe.charFormat().fontFixedPitch());
        QVERIFY(legacyProbe.charFormat().fontFamilies().toStringList() != Theme::codeFontFamilies());
    }

    void legacyColoredQuoteAndTableHeaderMigrate()
    {
        const Theme::NotePalette blue = Theme::notePalette(NoteColor::Blue);
        NoteEditor quoteEditor;
        quoteEditor.setNoteColor(NoteColor::Blue);
        quoteEditor.setLegacyLayout(true);
        quoteEditor.loadHtml(QStringLiteral(
            "<p style=\"margin-left:16px; color:%1\">quote</p>").arg(blue.secondary.name()));
        QTextCursor quoteProbe(quoteEditor.document()->firstBlock());
        quoteProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(quoteProbe.charFormat().foreground().color(), blue.ink);

        NoteEditor sourceTable;
        sourceTable.insertTable(2, 2);
        QTextTable *source = findTable(sourceTable);
        QVERIFY(source);
        QTextCursor headerCell = source->cellAt(0, 0).firstCursorPosition();
        headerCell.insertText(QStringLiteral("head"));
        QTextCursor headerSelection(headerCell.block());
        headerSelection.select(QTextCursor::BlockUnderCursor);
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        headerSelection.mergeCharFormat(bold);
        QTextTableCellFormat oldCellFormat =
            source->cellAt(0, 0).format().toTableCellFormat();
        oldCellFormat.setBackground(QColor(QStringLiteral("#DDDDDD")));
        source->cellAt(0, 0).setFormat(oldCellFormat);
        QString html = sourceTable.noteHtml();
        QVERIFY(html.contains(QStringLiteral("dddddd"), Qt::CaseInsensitive));
        NoteEditor migratedTable;
        migratedTable.setLegacyLayout(true);
        migratedTable.loadHtml(html);
        QTextTable *migrated = findTable(migratedTable);
        QVERIFY(migrated);
        const QTextBlock migratedCellBlock = migrated->cellAt(0, 0).firstCursorPosition().block();
        for (int position = migratedCellBlock.position();
             position < migratedCellBlock.position() + migratedCellBlock.length() - 1;
             ++position) {
            QTextCursor ch(migratedCellBlock);
            ch.setPosition(position + 1);
            QCOMPARE(ch.charFormat().fontWeight(), int(QFont::Normal));
        }
        const QBrush cellBackground = migrated->cellAt(0, 0).format().background();
        QVERIFY(cellBackground.style() == Qt::NoBrush
                || cellBackground.color().alpha() == 0);
    }

    void ctrlFSearchHighlightsMatchesYellow()
    {
        NoteEditor editor;
        editor.resize(420, 300);
        editor.setPlainText(QStringLiteral("Alpha beta ALPHA gamma alpha"));
        editor.show();
        editor.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        editor.setEditing(true);
        editor.setFocus();
        QApplication::processEvents();

        int editFinishedCount = 0;
        connect(&editor, &NoteEditor::editFinished, this,
                [&editFinishedCount] { ++editFinishedCount; });
        const QString originalHtml = editor.noteHtml();
        const QString originalText = editor.toPlainText();
        const int undoSteps = editor.document()->availableUndoSteps();
        const bool modified = editor.document()->isModified();

        QTest::keyClick(&editor, Qt::Key_F, Qt::ControlModifier);
        QApplication::processEvents();
        QWidget *bar = editor.viewport()->findChild<QWidget *>(QStringLiteral("findBar"));
        QVERIFY(bar);
        QVERIFY(bar->isVisible());
        auto *query = bar->findChild<QLineEdit *>(QStringLiteral("findEdit"));
        auto *count = bar->findChild<QLabel *>(QStringLiteral("findCount"));
        QVERIFY(query);
        QVERIFY(count);
        QVERIFY(query->hasFocus());

        query->setText(QStringLiteral("alpha"));
        QApplication::processEvents();
        QList<QTextEdit::ExtraSelection> selections = editor.extraSelections();
        QCOMPARE(selections.size(), 3);
        QCOMPARE(selections.at(0).cursor.selectedText(), QStringLiteral("Alpha"));
        QCOMPARE(selections.at(1).cursor.selectedText(), QStringLiteral("ALPHA"));
        QCOMPARE(selections.at(2).cursor.selectedText(), QStringLiteral("alpha"));
        QCOMPARE(count->text(), QStringLiteral("1/3"));
        QCOMPARE(selections.at(0).format.background().color(),
                 QColor(QStringLiteral("#FFD43B")));
        QCOMPARE(selections.at(1).format.background().color(),
                 QColor(QStringLiteral("#FFE58A")));
        QCOMPARE(selections.at(2).format.background().color(),
                 QColor(QStringLiteral("#FFE58A")));
        for (const QTextEdit::ExtraSelection &selection : selections) {
            const QColor background = selection.format.background().color();
            QVERIFY(background.red() > 220 && background.green() > 160
                    && background.blue() < 160);
            QCOMPARE(selection.format.foreground().color(),
                     QColor(QStringLiteral("#2B2B2B")));
        }

        QTest::keyClick(query, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(count->text(), QStringLiteral("2/3"));
        selections = editor.extraSelections();
        QCOMPARE(selections.at(1).format.background().color(),
                 QColor(QStringLiteral("#FFD43B")));
        QCOMPARE(selections.at(0).format.background().color(),
                 QColor(QStringLiteral("#FFE58A")));

        QTest::keyClick(query, Qt::Key_Return, Qt::ShiftModifier);
        QApplication::processEvents();
        QCOMPARE(count->text(), QStringLiteral("1/3"));
        QTest::keyClick(query, Qt::Key_Return, Qt::ShiftModifier);
        QApplication::processEvents();
        QCOMPARE(count->text(), QStringLiteral("3/3"));
        QTest::keyClick(query, Qt::Key_Return);
        QApplication::processEvents();
        QCOMPARE(count->text(), QStringLiteral("1/3"));

        query->setText(QStringLiteral("missing"));
        QApplication::processEvents();
        QVERIFY(editor.extraSelections().isEmpty());
        QCOMPARE(count->text(), QStringLiteral("无匹配"));

        query->setText(QStringLiteral("alpha"));
        QApplication::processEvents();
        QCOMPARE(editor.extraSelections().size(), 3);
        QTest::keyClick(query, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!bar->isVisible());
        QVERIFY(editor.extraSelections().isEmpty());
        QCOMPARE(editFinishedCount, 0);
        QVERIFY(!editor.isReadOnly());
        QVERIFY(editor.hasFocus());
        QCOMPARE(editor.toPlainText(), originalText);
        QCOMPARE(editor.noteHtml(), originalHtml);
        QCOMPARE(editor.document()->availableUndoSteps(), undoSteps);
        QCOMPARE(editor.document()->isModified(), modified);

        editor.setFocus();
        QTest::keyClick(&editor, Qt::Key_F, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(bar->isVisible());
        QVERIFY(query->hasFocus());
        QCOMPARE(query->text(), QStringLiteral("alpha"));
        QCOMPARE(query->selectedText(), QStringLiteral("alpha"));
        QCOMPARE(editor.extraSelections().size(), 3);

        query->deselect();
        query->setCursorPosition(2);
        QTest::keyClick(query, Qt::Key_F, Qt::ControlModifier);
        QCOMPARE(query->selectedText(), QStringLiteral("alpha"));

        QTest::keyClick(query, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!bar->isVisible());
        QVERIFY(editor.extraSelections().isEmpty());

        // Moving focus back to the editor closes the bar and clears highlights.
        editor.setFocus();
        QTest::keyClick(&editor, Qt::Key_F, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(bar->isVisible());
        QCOMPARE(editor.extraSelections().size(), 3);
        editor.setFocus();
        QTRY_VERIFY(!bar->isVisible());
        QVERIFY(editor.extraSelections().isEmpty());
    }

    void ctrlEInsideFindBarDoesNotReachEditor()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.setPlainText(QStringLiteral("hello world"));
        editor.show();
        editor.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        editor.setEditing(true);
        editor.setFocus();
        QTextCursor selection(editor.document());
        selection.setPosition(0);
        selection.setPosition(5, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);

        QTest::keyClick(&editor, Qt::Key_F, Qt::ControlModifier);
        QApplication::processEvents();
        QWidget *bar = editor.viewport()->findChild<QWidget *>(QStringLiteral("findBar"));
        QVERIFY(bar && bar->isVisible());
        auto *query = bar->findChild<QLineEdit *>(QStringLiteral("findEdit"));
        QVERIFY(query);
        QVERIFY(query->hasFocus());

        const QString htmlBefore = editor.noteHtml();
        const int undoBefore = editor.document()->availableUndoSteps();
        const bool modifiedBefore = editor.document()->isModified();
        QTest::keyClick(query, Qt::Key_E, Qt::ControlModifier);
        QTest::keyClick(query, Qt::Key_E, Qt::ControlModifier | Qt::ShiftModifier);
        QApplication::processEvents();
        QCOMPARE(editor.noteHtml(), htmlBefore);
        QCOMPARE(editor.document()->availableUndoSteps(), undoBefore);
        QCOMPARE(editor.document()->isModified(), modifiedBefore);
        QTextCursor probe(editor.document());
        probe.setPosition(1);
        QVERIFY(!probe.charFormat().fontFixedPitch());

        QTest::keyClick(query, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!bar->isVisible());
        // The selection survives and Ctrl+E works normally again in the editor.
        QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
        QApplication::processEvents();
        QCOMPARE(editor.toPlainText(), QStringLiteral(" hello world"));
        probe.setPosition(2);
        QVERIFY(probe.charFormat().fontFixedPitch());
        QVERIFY(!charIsInlineCode(editor, 0));
    }

    void ctrlFSearchWorksInViewMode()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.setPlainText(QStringLiteral("Hello world hello"));
        editor.setEditing(false);
        editor.show();
        QApplication::processEvents();
        QTest::keyClick(&editor, Qt::Key_F, Qt::ControlModifier);
        QApplication::processEvents();

        QWidget *bar = editor.viewport()->findChild<QWidget *>(QStringLiteral("findBar"));
        QVERIFY(bar && bar->isVisible());
        auto *query = bar->findChild<QLineEdit *>(QStringLiteral("findEdit"));
        QVERIFY(query);
        query->setText(QStringLiteral("hello"));
        QApplication::processEvents();
        QCOMPARE(editor.extraSelections().size(), 2);
        QVERIFY(editor.isReadOnly());

        QTest::keyClick(query, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!bar->isVisible());
        QVERIFY(editor.extraSelections().isEmpty());
        QVERIFY(editor.isReadOnly());

        // Shift+F is no longer a find shortcut.
        QTest::keyClick(&editor, Qt::Key_F, Qt::ShiftModifier);
        QApplication::processEvents();
        QVERIFY(!bar->isVisible());
        QCOMPARE(editor.toPlainText(), QStringLiteral("Hello world hello"));
    }

    void ctrlETogglesInlineCode()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.setPlainText(QStringLiteral("hello world"));
        editor.show();
        QApplication::processEvents();
        editor.setEditing(true);
        QTextCursor selection(editor.document());
        selection.setPosition(0);
        selection.setPosition(5, QTextCursor::KeepAnchor);
        editor.setTextCursor(selection);

        QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(editor.currentCharFormat().fontFixedPitch());
        QVERIFY(editor.currentCharFormat().fontFamilies().toStringList().value(0)
                    .contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
        QVERIFY(editor.currentCharFormat().background().color().alpha() > 0);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" hello world"));
        QVERIFY(charIsInlineCode(editor, 1));
        QVERIFY(!charIsInlineCode(editor, 0));

        QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
        QApplication::processEvents();
        QVERIFY(!editor.currentCharFormat().fontFixedPitch());
        QCOMPARE(editor.currentCharFormat().background().color().alpha(), 0);
        QCOMPARE(editor.textAlignment(), Qt::AlignLeft);
        QCOMPARE(editor.toPlainText(), QStringLiteral("hello world"));

        editor.setEditing(false);
        const QString htmlBefore = editor.noteHtml();
        QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
        QApplication::processEvents();
        QCOMPARE(editor.noteHtml(), htmlBefore);
        QVERIFY(editor.isReadOnly());
    }

    void ctrlECollapsedInInlineCodeRestoresPlainText()
    {
        NoteEditor editor;
        editor.resize(400, 300);
        editor.setPlainText(QStringLiteral("hello world"));
        editor.show();
        QApplication::processEvents();
        editor.setEditing(true);

        const auto toggleFirstWord = [&editor] {
            QTextCursor selection(editor.document());
            selection.setPosition(0);
            selection.setPosition(5, QTextCursor::KeepAnchor);
            editor.setTextCursor(selection);
            QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
            QApplication::processEvents();
        };
        const auto verifyFirstWordIsCode = [&editor](bool expected) {
            const int codeStart = editor.toPlainText().indexOf(QStringLiteral("hello"));
            QVERIFY(codeStart >= 0);
            for (int i = 0; i < 5; ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(codeStart + i + 1);
                const QTextCharFormat format = probe.charFormat();
                QCOMPARE(format.fontFixedPitch(), expected);
                QCOMPARE(format.background().color().alpha() > 0, expected);
            }
        };

        toggleFirstWord();
        verifyFirstWordIsCode(true);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" hello world"));
        QVERIFY(!charIsInlineCode(editor, 0));
        QTextCursor inside(editor.document());
        inside.setPosition(3);
        editor.setTextCursor(inside);
        QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
        QApplication::processEvents();
        verifyFirstWordIsCode(false);
        QCOMPARE(editor.toPlainText(), QStringLiteral("hello world"));

        toggleFirstWord();
        verifyFirstWordIsCode(true);
        QTextCursor end(editor.document());
        end.setPosition(6);
        editor.setTextCursor(end);
        QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
        QApplication::processEvents();
        verifyFirstWordIsCode(false);
        QCOMPARE(editor.toPlainText(), QStringLiteral("hello world"));
    }

    void lucideIconsRenderEveryTypeWithRequestedColor()
    {
        const QColor red(220, 40, 60);
        for (int value = static_cast<int>(IconType::Grip);
             value <= static_cast<int>(IconType::Check); ++value) {
            const IconType type = static_cast<IconType>(value);
            const QImage image = iconImage(type, red, 24);
            QCOMPARE(image.size(), QSize(24, 24));
            int ink = 0;
            int redInk = 0;
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    const QColor pixel = image.pixelColor(x, y);
                    if (pixel.alpha() == 0)
                        continue;
                    ++ink;
                    if (pixel.red() > pixel.green() * 2 && pixel.red() > pixel.blue() * 2)
                        ++redInk;
                }
            }
            QVERIFY2(ink > 0, qPrintable(QStringLiteral("empty icon %1").arg(value)));
            QCOMPARE(redInk, ink);
        }

        // Pin and PinOff are distinct shapes; TextInk and Palette share one.
        QVERIFY(iconImage(IconType::Pin, red, 24) != iconImage(IconType::PinOff, red, 24));
        QCOMPARE(iconImage(IconType::TextInk, red, 24), iconImage(IconType::Palette, red, 24));
    }

    void lucideIconsKeepColorAlphaAndHiDpiDetail()
    {
        const QColor translucent(30, 90, 180, 128);
        const QImage image = iconImage(IconType::Bell, translucent, 24);
        int maxAlpha = 0;
        int blueInk = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor pixel = image.pixelColor(x, y);
                maxAlpha = std::max(maxAlpha, pixel.alpha());
                if (pixel.alpha() > 0 && pixel.blue() > pixel.red() && pixel.blue() > pixel.green())
                    ++blueInk;
            }
        }
        QVERIFY(maxAlpha > 60);
        QVERIFY(maxAlpha <= 128);
        QVERIFY(blueInk > 0);

        QPixmap hiDpi = IconFactory::make(IconType::Bell, QColor(220, 40, 60), 24)
                            .pixmap(QSize(24, 24), 2.0);
        QCOMPARE(hiDpi.width(), 48);
        QCOMPARE(hiDpi.height(), 48);
        QCOMPARE(hiDpi.devicePixelRatio(), 2.0);
        const QImage hiImage = hiDpi.toImage().convertToFormat(QImage::Format_ARGB32);
        int hiInk = 0;
        for (int y = 0; y < hiImage.height(); ++y) {
            for (int x = 0; x < hiImage.width(); ++x) {
                if (hiImage.pixelColor(x, y).alpha() > 0)
                    ++hiInk;
            }
        }
        QVERIFY(hiInk > 0);
    }
};

QTEST_MAIN(TestNoteEditor)
#include "tst_editor.moc"
