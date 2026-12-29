#include "NoteEditor.h"

#include "IconFactory.h"
#include "SlashMenu.h"
#include "Theme.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDebug>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFocusEvent>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QMenu>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QImage>
#include <QInputMethodEvent>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStyle>
#include <QHash>
#include <QSignalBlocker>
#include <QStringView>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextTableCellFormat>
#include <QTextTableFormat>
#include <QTimer>
#include <QUrl>

#include <algorithm>

namespace {

// A quote is the only paragraph indented by this margin without a background,
// which is what lets the quote bar survive an HTML round trip.
constexpr qreal QuoteLeftMargin = 10;
constexpr qreal LegacyQuoteLeftMargin = 16;
constexpr int QuoteBarWidth = 2;
constexpr int MaxSlashFilterLength = 12;
constexpr Qt::Alignment HorizontalAlignmentMask =
    Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter | Qt::AlignJustify;

// One nesting level of a todo item. The indent is stored as a block margin so
// that it survives the HTML round trip without a custom serialization. The
// gutter reserves room for the fold triangle left of the checkbox.
constexpr qreal TodoIndentStep = 30;
constexpr qreal LegacyTodoIndentStep = 24;
constexpr qreal TodoGutter = 12;
constexpr int MaxTodoLevel = 6;
// Fold triangle, drawn in the gutter left of the checkbox glyph.
constexpr int TodoTriangleHalf = 4;
constexpr int TodoToggleHit = TodoGutter;
// Yuque checkbox geometry: 16x16 box with a 4px radius, 5px before the text.
constexpr qreal TodoBoxSize = 16;
constexpr qreal TodoBoxGap = 5;
constexpr qreal TodoBoxRadius = 4;
// Ordered and unordered list nesting: top-level lists use indent 1, matching
// Yuque's ne-level 0..8 hierarchy range.
constexpr int MaxListIndent = 9;
// Image selection frame and resize handle. Images resize only from the
// bottom-right handle so their top-left corner stays fixed.
constexpr int ImageHandleSize = 10;
constexpr int MinImageWidth = 36;
constexpr int MinImageHeight = 24;
constexpr int ImageEdgePadding = 20;

QRect bottomRightHandleRect(const QRect &frame)
{
    const QPoint corner = frame.bottomRight();
    return QRect(corner.x() - ImageHandleSize / 2,
                 corner.y() - ImageHandleSize / 2,
                 ImageHandleSize, ImageHandleSize);
}
// Block property carrying the collapsed state. Qt never exports unknown
// properties to HTML, so the state is persisted separately in the note.
constexpr int TodoCollapsedProperty = QTextFormat::UserProperty + 1;

// At the default 11pt JetBrains Mono body (15px at 96dpi) these scales yield
// the Yuque heading sizes: 28 / 24 / 20px.
constexpr qreal HeadingScale1 = 28.0 / 15.0;
constexpr qreal HeadingScale2 = 24.0 / 15.0;
constexpr qreal HeadingScale3 = 20.0 / 15.0;

// Yuque line heights as a multiple of the font's pixel size. Qt's proportional
// line-height is relative to the font's natural height, so the layout uses
// MinimumHeight with exact pixel line boxes instead.
constexpr qreal BodyLineHeightRatio = 26.1 / 15.0;
constexpr qreal Heading1LineHeightRatio = 38.0 / 28.0;
constexpr qreal Heading2LineHeightRatio = 34.0 / 24.0;
constexpr qreal Heading3LineHeightRatio = 30.0 / 20.0;

// Yuque block spacing: paragraph bottom, list item bottom and heading margins.
constexpr qreal ParagraphBottomSpacing = 7.83;
constexpr qreal ListItemBottomSpacing = 3.915;
constexpr qreal Heading1BottomSpacing = 19.0;
constexpr qreal Heading2TopSpacing = 34.0;
constexpr qreal Heading2BottomSpacing = 17.0;
constexpr qreal Heading3TopSpacing = 30.0;
constexpr qreal Heading3BottomSpacing = 15.0;
constexpr qreal QuoteVerticalSpacing = 10.0;
constexpr qreal RuleLineHeight = 31.0;

// Yuque code blocks: 14px monospace text at 20.3px line height in a rounded
// card with a 48px left inset (line-number gutter + line padding).
constexpr qreal CodeBlockPointSize = 10.5;
constexpr qreal CodeBlockLineHeightRatio = 20.3 / 14.0;
constexpr qreal CodeBlockLeftInset = 48.0;
constexpr qreal CodeBlockPadding = 9.0;
constexpr qreal CodeBlockOuterMargin = 2.0;
constexpr qreal CodeBlockRadius = 4.0;
constexpr qreal InlineCodePillOverhang = 5.0;
constexpr int CodeBlockProperty = QTextFormat::UserProperty + 2;
constexpr int InlineCodeSeparatorProperty = QTextFormat::UserProperty + 3;

const QString &horizontalRuleText()
{
    static const QString text = QStringLiteral("────────────────────────────────");
    return text;
}

qreal fontPixelSizeFor(qreal pointSize)
{
    return QFontInfo(Theme::editorFont(pointSize)).pixelSize();
}

bool hasVisibleBackground(const QBrush &brush);

bool blocksShareContainer(const QTextBlock &left, const QTextBlock &right)
{
    if (!left.isValid() || !right.isValid())
        return false;
    const QTextCursor leftCursor(left);
    const QTextCursor rightCursor(right);
    QTextTable *leftTable = leftCursor.currentTable();
    QTextTable *rightTable = rightCursor.currentTable();
    if (leftTable || rightTable) {
        if (!leftTable || leftTable != rightTable)
            return false;
        return leftTable->cellAt(leftCursor.position()).firstPosition()
            == leftTable->cellAt(rightCursor.position()).firstPosition();
    }
    return leftCursor.currentFrame() == rightCursor.currentFrame();
}

bool isCodeBlockFormat(const QTextBlockFormat &format)
{
    return format.boolProperty(CodeBlockProperty) || hasVisibleBackground(format.background());
}

bool isCodeBlockText(const QTextBlock &block)
{
    if (!block.isValid())
        return false;
    if (isCodeBlockFormat(block.blockFormat()))
        return true;
    if (block.length() <= 1)
        return false;
    QTextCursor probe(block);
    const int end = block.position() + block.text().size();
    for (int position = block.position(); position < end; ++position) {
        probe.setPosition(position + 1);
        const QTextCharFormat format = probe.charFormat();
        if (format.fontFixedPitch()
            && format.fontFamilies().toStringList() == Theme::codeFontFamilies()
            && qAbs(format.fontPointSize() - CodeBlockPointSize) < 0.01) {
            return true;
        }
    }
    return false;
}

qreal targetLineHeightPixels(const QTextBlockFormat &format, qreal basePointSize)
{
    switch (format.headingLevel()) {
    case 1:
        return fontPixelSizeFor(qRound(basePointSize * HeadingScale1)) * Heading1LineHeightRatio;
    case 2:
        return fontPixelSizeFor(qRound(basePointSize * HeadingScale2)) * Heading2LineHeightRatio;
    case 3:
        return fontPixelSizeFor(qRound(basePointSize * HeadingScale3)) * Heading3LineHeightRatio;
    default:
        break;
    }
    if (isCodeBlockFormat(format))
        return fontPixelSizeFor(CodeBlockPointSize) * CodeBlockLineHeightRatio;
    return fontPixelSizeFor(basePointSize) * BodyLineHeightRatio;
}

bool applyBlockLineHeight(QTextBlockFormat &format, qreal basePointSize)
{
    const qreal target = targetLineHeightPixels(format, basePointSize);
    // MinimumHeight keeps exact CSS pixel line boxes for Latin text while
    // still allowing a taller CJK fallback glyph or an enlarged inline run to
    // expand its line instead of clipping.
    if (format.lineHeightType() == QTextBlockFormat::MinimumHeight
        && qAbs(format.lineHeight() - target) < 0.01) {
        return false;
    }
    format.setLineHeight(target, QTextBlockFormat::MinimumHeight);
    return true;
}

void mapTableBlocks(QTextTable *table, QTextDocument *document,
                    QHash<int, QTextTable *> &tableForBlock)
{
    if (!table)
        return;
    for (int row = 0; row < table->rows(); ++row) {
        for (int column = 0; column < table->columns(); ++column) {
            const QTextTableCell cell = table->cellAt(row, column);
            for (QTextBlock block = document->findBlock(cell.firstPosition());
                 block.isValid() && block.position() <= cell.lastPosition();
                 block = block.next()) {
                tableForBlock.insert(block.position(), table);
            }
        }
    }
}

QHash<int, QTextTable *> tableBlockMap(QTextDocument *document)
{
    QHash<int, QTextTable *> tableForBlock;
    for (QTextFrame *frame : document->rootFrame()->childFrames()) {
        if (auto *table = qobject_cast<QTextTable *>(frame))
            mapTableBlocks(table, document, tableForBlock);
    }
    return tableForBlock;
}

enum class LayoutRole {
    Body,
    Heading1,
    Heading2,
    Heading3,
    ListItem,
    Todo,
    Quote,
    Code,
    Rule,
    TableCell,
};

qreal bottomSpacingFor(LayoutRole role)
{
    switch (role) {
    case LayoutRole::Heading1:
        return Heading1BottomSpacing;
    case LayoutRole::Heading2:
        return Heading2BottomSpacing;
    case LayoutRole::Heading3:
        return Heading3BottomSpacing;
    case LayoutRole::ListItem:
    case LayoutRole::Todo:
        return ListItemBottomSpacing;
    case LayoutRole::Quote:
        return QuoteVerticalSpacing;
    case LayoutRole::Code:
    case LayoutRole::Rule:
    case LayoutRole::Body:
    default:
        return ParagraphBottomSpacing;
    }
}

qreal topSpacingFor(LayoutRole role)
{
    switch (role) {
    case LayoutRole::Heading2:
        return Heading2TopSpacing;
    case LayoutRole::Heading3:
        return Heading3TopSpacing;
    case LayoutRole::Quote:
        return QuoteVerticalSpacing;
    default:
        return 0.0;
    }
}

void applyTableCellFormat(QTextTableCellFormat &cellFormat, const QColor &border)
{
    cellFormat.clearBackground();
    cellFormat.setPadding(0);
    cellFormat.setTopPadding(5);
    cellFormat.setBottomPadding(5);
    cellFormat.setLeftPadding(8);
    cellFormat.setRightPadding(8);
    cellFormat.setBorder(1);
    cellFormat.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    cellFormat.setBorderBrush(border);
}

void styleTableCells(QTextTable *table, const QColor &border, qreal basePointSize)
{
    if (!table)
        return;
    for (int row = 0; row < table->rows(); ++row) {
        for (int column = 0; column < table->columns(); ++column) {
            QTextTableCell cell = table->cellAt(row, column);
            QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
            applyTableCellFormat(cellFormat, border);
            cell.setFormat(cellFormat);
            QTextCursor cursor = cell.firstCursorPosition();
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.setTopMargin(0);
            blockFormat.setBottomMargin(0);
            applyBlockLineHeight(blockFormat, basePointSize);
            cursor.setBlockFormat(blockFormat);
        }
    }
}

enum class SlashAction {
    Heading1, Heading2, Heading3, Body, BulletList, NumberList, Todo,
    CodeBlock, InlineCode, Quote, HorizontalRule, Link, Image, Highlight, ClearFormat, Table,
};

struct SlashCommand {
    SlashAction action;
    QString title;
    QString hint;     ///< Token typed directly after "/", empty when none.
    QString keywords; ///< Space separated filter keywords.
};

const QList<SlashCommand> &slashCommands()
{
    static const QList<SlashCommand> commands = {
        {SlashAction::Heading1, QStringLiteral("标题 1"), QStringLiteral("1"), QStringLiteral("h1 biaoti bt")},
        {SlashAction::Heading2, QStringLiteral("标题 2"), QStringLiteral("2"), QStringLiteral("h2 biaoti bt")},
        {SlashAction::Heading3, QStringLiteral("标题 3"), QStringLiteral("3"), QStringLiteral("h3 biaoti bt")},
        {SlashAction::Body, QStringLiteral("正文"), QStringLiteral("0"), QStringLiteral("zhengwen zw body p")},
        {SlashAction::BulletList, QStringLiteral("无序列表"), QString(), QStringLiteral("wuxu lb ul list")},
        {SlashAction::NumberList, QStringLiteral("有序列表"), QString(), QStringLiteral("youxu lb ol number")},
        {SlashAction::Todo, QStringLiteral("待办"), QString(), QStringLiteral("daiban db todo")},
        {SlashAction::CodeBlock, QStringLiteral("代码块"), QString(), QStringLiteral("daimakuai dmk code")},
        {SlashAction::InlineCode, QStringLiteral("行内代码"), QString(), QStringLiteral("hangneidaima hn code inline")},
        {SlashAction::Quote, QStringLiteral("引用"), QString(), QStringLiteral("yinyong yy quote")},
        {SlashAction::HorizontalRule, QStringLiteral("分割线"), QString(), QStringLiteral("fengexian fgx hr")},
        {SlashAction::Link, QStringLiteral("链接"), QString(), QStringLiteral("lianjie lj link")},
        {SlashAction::Image, QStringLiteral("图片"), QString(), QStringLiteral("tupian tp image")},
        {SlashAction::Table, QStringLiteral("表格"), QString(), QStringLiteral("biaoge bg table")},
        {SlashAction::Highlight, QStringLiteral("高亮"), QString(), QStringLiteral("gaoliang gl highlight")},
        {SlashAction::ClearFormat, QStringLiteral("清除格式"), QString(), QStringLiteral("qingchu qc clear")},
    };
    return commands;
}

// QTextFormat::background() returns a null brush whose color() is opaque
// black, so an alpha test alone reports a background that was never set.
bool hasVisibleBackground(const QBrush &brush)
{
    return brush.style() != Qt::NoBrush && brush.color().alpha() > 0;
}

bool isHanCharacter(char32_t codePoint)
{
    return QChar::script(codePoint) == QChar::Script_Han;
}

bool isLatinLetter(char32_t codePoint)
{
    return QChar::isLetter(codePoint) && QChar::script(codePoint) == QChar::Script_Latin;
}

bool needsCjkLatinSpace(char32_t previous, char32_t next)
{
    return (isHanCharacter(previous) && isLatinLetter(next))
        || (isLatinLetter(previous) && isHanCharacter(next));
}

char32_t leadingCodePoint(const QString &text)
{
    if (text.isEmpty())
        return 0;
    const QChar first = text.at(0);
    if (first.isHighSurrogate() && text.size() > 1) {
        const QChar second = text.at(1);
        if (second.isLowSurrogate())
            return QChar::surrogateToUcs4(first, second);
    }
    return first.unicode();
}

char32_t codePointBefore(const QString &text, int position)
{
    if (position <= 0 || position > text.size())
        return 0;
    const QChar last = text.at(position - 1);
    if (last.isLowSurrogate() && position > 1) {
        const QChar previous = text.at(position - 2);
        if (previous.isHighSurrogate())
            return QChar::surrogateToUcs4(previous, last);
    }
    return last.unicode();
}

bool isSinglePrintableCodePoint(const QString &text)
{
    if (text.size() == 1)
        return !text.at(0).isSurrogate() && QChar::isPrint(text.at(0).unicode());
    return text.size() == 2 && text.at(0).isHighSurrogate()
        && text.at(1).isLowSurrogate()
        && QChar::isPrint(QChar::surrogateToUcs4(text.at(0), text.at(1)));
}

bool isSafeLinkUrl(const QUrl &url)
{
    const QString scheme = url.scheme();
    return scheme == QLatin1String("http") || scheme == QLatin1String("https")
        || scheme == QLatin1String("mailto");
}

// Resolves a bare http(s), www or e-mail token to a safe href. Shared by
// typing auto-link and single-link paste so both recognize the same forms.
bool isLikelyEmailToken(const QString &token)
{
    static const QRegularExpression email(
        QStringLiteral("^[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}$"));
    if (!email.match(token).hasMatch())
        return false;
    const int at = static_cast<int>(token.indexOf(QLatin1Char('@')));
    const QString local = token.left(at);
    if (local.startsWith(QLatin1Char('.')) || local.endsWith(QLatin1Char('.'))
        || local.contains(QStringLiteral(".."))) {
        return false;
    }
    const QStringList labels = token.mid(at + 1).split(QLatin1Char('.'));
    if (labels.size() < 2)
        return false;
    for (const QString &label : labels) {
        if (label.isEmpty() || label.size() > 63
            || label.startsWith(QLatin1Char('-')) || label.endsWith(QLatin1Char('-'))) {
            return false;
        }
    }
    // Systemd unit names (dde-session@x11.service, foo@bar.timer, ...) look
    // like e-mail addresses to the generic pattern but must stay plain text.
    static const QStringList nonEmailTlds = {
        QStringLiteral("service"), QStringLiteral("socket"), QStringLiteral("target"),
        QStringLiteral("timer"), QStringLiteral("mount"), QStringLiteral("automount"),
        QStringLiteral("swap"), QStringLiteral("path"), QStringLiteral("slice"),
        QStringLiteral("scope"), QStringLiteral("device"), QStringLiteral("local"),
        QStringLiteral("localhost"), QStringLiteral("localdomain"),
    };
    return !nonEmailTlds.contains(labels.last().toLower());
}

bool linkTargetForToken(const QString &token, QString *href)
{
    if (token.size() < 4)
        return false;
    QString target;
    if (token.startsWith(QStringLiteral("http://")) || token.startsWith(QStringLiteral("https://"))) {
        target = token;
    } else if (isLikelyEmailToken(token)) {
        target = QStringLiteral("mailto:") + token;
    } else if (token.startsWith(QStringLiteral("www."))) {
        target = QStringLiteral("https://") + token;
    } else {
        return false;
    }
    const QUrl url(target);
    if (!url.isValid() || !isSafeLinkUrl(url))
        return false;
    if ((url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))
        && url.host().isEmpty()) {
        return false;
    }
    if (url.scheme() == QLatin1String("mailto") && url.path().isEmpty())
        return false;
    if (href)
        *href = target;
    return true;
}

// A single pasted link is a trimmed token with no internal whitespace.
bool pastedLinkTarget(const QString &text, QString *label, QString *href)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return false;
    for (const QChar character : trimmed) {
        if (character.isSpace())
            return false;
    }
    QString target;
    if (!linkTargetForToken(trimmed, &target))
        return false;
    if (label)
        *label = trimmed;
    if (href)
        *href = target;
    return true;
}

struct LinkSpan
{
    int start = 0;
    int length = 0;
    QString href;
};

bool isAsciiUrlChar(QChar character)
{
    const ushort code = character.unicode();
    if (code > 0x7f)
        return false;
    if ((code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z')
        || (code >= '0' && code <= '9')) {
        return true;
    }
    static const QString extra = QStringLiteral("-._~:/?#[]@!$&'()*+,;=%");
    return extra.contains(character);
}

bool isLinkStartBoundary(const QString &text, int index)
{
    if (index <= 0)
        return true;
    const QChar previous = text.at(index - 1);
    if (previous.unicode() > 0x7f)
        return true;
    return !(previous.isLetterOrNumber() || QStringLiteral("_@.-+%/:").contains(previous));
}

bool isEmailStartBoundary(const QString &text, int index)
{
    if (index <= 0)
        return true;
    const QChar previous = text.at(index - 1);
    if (previous.unicode() > 0x7f)
        return true;
    return !(previous.isLetterOrNumber() || QStringLiteral("._%+-@/:").contains(previous));
}

bool isEmailEndBoundary(const QString &text, int end)
{
    if (end >= static_cast<int>(text.size()))
        return true;
    const QChar next = text.at(end);
    if (next.unicode() > 0x7f)
        return true;
    return !(next.isLetterOrNumber() || QStringLiteral("_%+-@/:").contains(next));
}

bool hasUnmatchedClosing(const QString &text, int start, int end, QChar open, QChar close)
{
    int balance = 0;
    for (int index = start; index < end; ++index) {
        const QChar character = text.at(index);
        if (character == open)
            ++balance;
        else if (character == close) {
            if (balance == 0)
                return true;
            --balance;
        }
    }
    return false;
}

QTextCharFormat linkCharFormat(const QString &href, const QColor &linkColor)
{
    QTextCharFormat format;
    format.setAnchor(true);
    format.setAnchorHref(href);
    format.setForeground(linkColor);
    format.setFontUnderline(true);
    return format;
}

// Finds safe bare links inside pasted prose. Non-ASCII characters end a URL
// token so Chinese text immediately following a link is never swallowed.
QList<LinkSpan> linkSpansInText(const QString &text)
{
    QList<LinkSpan> spans;
    const int length = static_cast<int>(text.size());
    const QStringView view(text);
    const QString trailingPunctuation =
        QStringLiteral(".,;:!?)]}>\"'，。；：！？、）》】”’");
    for (int index = 0; index < length;) {
        int prefixLength = 0;
        if (view.mid(index, 8) == QLatin1String("https://"))
            prefixLength = 8;
        else if (view.mid(index, 7) == QLatin1String("http://"))
            prefixLength = 7;
        else if (view.mid(index, 4) == QLatin1String("www."))
            prefixLength = 4;
        if (prefixLength > 0 && isLinkStartBoundary(text, index)) {
            int end = index + prefixLength;
            while (end < length && isAsciiUrlChar(text.at(end)))
                ++end;
            while (end > index) {
                const QChar last = text.at(end - 1);
                if (!trailingPunctuation.contains(last))
                    break;
                if (last == QLatin1Char(')')
                    && !hasUnmatchedClosing(text, index, end, QLatin1Char('('), last)) {
                    break;
                }
                if (last == QLatin1Char(']')
                    && !hasUnmatchedClosing(text, index, end, QLatin1Char('['), last)) {
                    break;
                }
                --end;
            }
            const QString token = text.mid(index, end - index);
            QString href;
            if (linkTargetForToken(token, &href)) {
                spans.append({index, end - index, href});
                index = end;
                continue;
            }
        }
        ++index;
    }

    static const QRegularExpression emailPattern(
        QStringLiteral("[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}"));
    QList<LinkSpan> emailSpans;
    int spanIndex = 0;
    auto matches = emailPattern.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const int start = match.capturedStart();
        const int end = match.capturedEnd();
        if (!isEmailStartBoundary(text, start) || !isEmailEndBoundary(text, end))
            continue;
        while (spanIndex < spans.size()
               && spans.at(spanIndex).start + spans.at(spanIndex).length <= start) {
            ++spanIndex;
        }
        if (spanIndex < spans.size() && spans.at(spanIndex).start < end)
            continue;
        QString href;
        if (linkTargetForToken(match.captured(0), &href))
            emailSpans.append({start, end - start, href});
    }
    spans += emailSpans;
    std::sort(spans.begin(), spans.end(), [](const LinkSpan &left, const LinkSpan &right) {
        return left.start < right.start;
    });
    return spans;
}

// Applies anchor formatting to safe bare links in an already-inserted range,
// preserving the surrounding block's font family, size and weight. Returns
// whether at least one link was applied.
bool linkifyRange(QTextDocument *document, int rangeStart, int rangeEnd,
                  const QColor &linkColor)
{
    bool linked = false;
    if (!document || rangeEnd <= rangeStart)
        return false;
    for (QTextBlock block = document->findBlock(rangeStart); block.isValid();
         block = block.next()) {
        const int blockStart = block.position();
        if (blockStart >= rangeEnd)
            break;
        const QString blockText = block.text();
        const int segmentStart = std::max(rangeStart, blockStart);
        const int segmentEnd =
            std::min(rangeEnd, blockStart + static_cast<int>(blockText.size()));
        if (segmentStart >= segmentEnd)
            continue;
        const QString segment =
            blockText.mid(segmentStart - blockStart, segmentEnd - segmentStart);
        const QList<LinkSpan> spans = linkSpansInText(segment);
        for (const LinkSpan &span : spans) {
            const int absoluteStart = segmentStart + span.start;
            QTextCursor probe(document);
            probe.setPosition(absoluteStart + 1);
            if (probe.charFormat().isAnchor())
                continue;
            QTextCursor cursor(document);
            cursor.setPosition(absoluteStart);
            cursor.setPosition(absoluteStart + span.length, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(linkCharFormat(span.href, linkColor));
            linked = true;
        }
    }
    return linked;
}

struct AnchorRun
{
    int start = 0;
    int end = 0;
    QString href;
};

QList<AnchorRun> anchorRunsInBlock(const QTextBlock &block)
{
    QList<AnchorRun> runs;
    int currentStart = -1;
    int currentEnd = -1;
    QString currentHref;
    auto flush = [&] {
        if (currentStart >= 0)
            runs.append({currentStart, currentEnd, currentHref});
        currentStart = -1;
        currentEnd = -1;
        currentHref.clear();
    };
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const int fragmentStart = fragment.position();
        const int fragmentEnd = fragmentStart + fragment.length();
        const QTextCharFormat format = fragment.charFormat();
        if (!format.isAnchor()) {
            flush();
            continue;
        }
        const QString href = format.anchorHref();
        if (currentStart >= 0 && fragmentStart == currentEnd && href == currentHref) {
            currentEnd = fragmentEnd;
        } else {
            flush();
            currentStart = fragmentStart;
            currentEnd = fragmentEnd;
            currentHref = href;
        }
    }
    flush();
    return runs;
}

// Only convert when an unambiguous Markdown marker is present, so that ordinary
// text such as "2*3*4" is pasted untouched.
bool looksLikeMarkdown(const QString &text)
{
    static const QRegularExpression blockMarker(
        QStringLiteral("(^|\\n)[ \\t]*(#{1,6}\\s|[-*+] |\\d+\\. |\\[[ xX]\\] |> |```|---)"));
    static const QRegularExpression inlineMarker(
        QStringLiteral("\\*\\*.+?\\*\\*|~~.+?~~|`[^`\\n]+`|\\[[^\\]\\n]+\\]\\([^)\\n]+\\)"));
    static const QRegularExpression tableMarker(
        QStringLiteral("(^|\\n)[^\\n]*\\|[^\\n]*\\n[^\\n]*\\|?\\s*:?-{3,}"));
    return blockMarker.match(text).hasMatch() || inlineMarker.match(text).hasMatch()
        || tableMarker.match(text).hasMatch();
}

// A Markdown table is a pipe row followed by a separator row such as
// "| --- | :---: |". The separator is what distinguishes it from ordinary
// text that happens to contain pipes.
bool isMarkdownTableSeparator(const QString &line)
{
    static const QRegularExpression separator(
        QStringLiteral("^\\s*\\|?\\s*:?-{3,}:?\\s*(\\|\\s*:?-{3,}:?\\s*)+\\|?\\s*$"));
    return separator.match(line).hasMatch();
}

QStringList splitMarkdownTableRow(const QString &line)
{
    QString text = line.trimmed();
    if (text.startsWith(QLatin1Char('|')))
        text.remove(0, 1);
    if (text.endsWith(QLatin1Char('|')))
        text.chop(1);
    QStringList cells = text.split(QLatin1Char('|'));
    for (QString &cell : cells)
        cell = cell.trimmed();
    return cells;
}

Qt::Alignment markdownColumnAlignment(const QString &separator)
{
    const QString cell = separator.trimmed();
    const bool left = cell.startsWith(QLatin1Char(':'));
    const bool right = cell.endsWith(QLatin1Char(':'));
    if (left && right)
        return Qt::AlignHCenter;
    if (right)
        return Qt::AlignRight;
    return Qt::AlignLeft;
}

// Recognizes inline-code/code-block character formats. The alpha <= 32
// background is the persisted inline-code marker; opaque backgrounds are user
// highlights. Font families alone are never enough because the user may pick a
// monospace family as the note body font.
bool isCodeCharFormat(const QTextCharFormat &format)
{
    if (format.fontFixedPitch())
        return true;
    const QBrush background = format.background();
    if (hasVisibleBackground(background) && background.color().alpha() <= 32)
        return true;
    // Inline code also keeps the complete code fallback chain even when a user
    // highlight replaces its faint background marker. A monospace body font
    // uses a different family list (the user family plus CJK fallbacks).
    return format.fontFamilies().toStringList() == Theme::codeFontFamilies();
}

enum class MarkdownBlock {
    Body, Heading1, Heading2, Heading3, Bullet, Number, Todo, Quote, Code, Rule,
};

// Applies one pasted line's block style, reusing the editor's own constants so
// a pasted block looks exactly like a typed one.
void applyMarkdownBlock(QTextCursor &cursor, MarkdownBlock kind, qreal basePointSize)
{
    const bool wantsList = kind == MarkdownBlock::Bullet || kind == MarkdownBlock::Number;
    const int style = kind == MarkdownBlock::Number ? QTextListFormat::ListDecimal
                                                    : QTextListFormat::ListDisc;
    QTextList *list = cursor.currentList();
    if (list && (!wantsList || list->format().style() != style)) {
        // Leave the list first: QTextList::remove() writes the list indent back
        // into the block, so it has to happen before the format is reset.
        list->remove(cursor.block());
        list = nullptr;
    }

    QTextBlockFormat format = cursor.blockFormat();
    format.setHeadingLevel(0);
    format.setLeftMargin(0);
    format.setRightMargin(0);
    format.setTopMargin(0);
    format.setBottomMargin(0);
    format.setBackground(Qt::transparent);
    format.clearProperty(CodeBlockProperty);
    // insertBlock() inherits the previous block's indent, which would otherwise
    // accumulate down the pasted text.
    format.setIndent(0);
    switch (kind) {
    case MarkdownBlock::Heading1:
        format.setHeadingLevel(1);
        break;
    case MarkdownBlock::Heading2:
        format.setHeadingLevel(2);
        break;
    case MarkdownBlock::Heading3:
        format.setHeadingLevel(3);
        break;
    case MarkdownBlock::Quote:
        format.setLeftMargin(QuoteLeftMargin);
        break;
    case MarkdownBlock::Code:
        format.setProperty(CodeBlockProperty, true);
        format.setBackground(QColor(0, 0, 0, 1));
        format.setLeftMargin(CodeBlockLeftInset);
        format.setRightMargin(0);
        break;
    default:
        break;
    }
    applyBlockLineHeight(format, basePointSize);
    cursor.setBlockFormat(format);

    if (!wantsList || list)
        return;
    // Consecutive lines of the same kind must share one list.
    QTextList *previous = cursor.block().previous().textList();
    if (previous && previous->format().style() == style) {
        previous->add(cursor.block());
        return;
    }
    QTextListFormat listFormat;
    listFormat.setStyle(static_cast<QTextListFormat::Style>(style));
    listFormat.setIndent(1);
    cursor.createList(listFormat);
}

// Drops embedded objects and any href whose scheme is not allowed, so HTML
// loaded from disk or pasted from another application cannot smuggle in local
// or unknown protocols. Image sources stay untouched because managed
// attachments are stored as local file URLs.
QString sanitizeHtml(const QString &html)
{
    static const QRegularExpression blocks(
        QStringLiteral("<(script|object|embed|iframe)\\b[^>]*>.*?</\\1\\s*>"
                       "|<(script|object|embed|iframe)\\b[^>]*/?>"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression hrefs(
        QStringLiteral("\\bhref\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"),
        QRegularExpression::CaseInsensitiveOption);

    QString result = html;
    result.remove(blocks);

    QString sanitized;
    int offset = 0;
    auto matches = hrefs.globalMatch(result);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        sanitized += result.mid(offset, match.capturedStart() - offset);
        const QString value = match.captured(2).isEmpty() ? match.captured(3) : match.captured(2);
        const QUrl url(value);
        if (url.isRelative() || isSafeLinkUrl(url))
            sanitized += match.captured(0);
        offset = match.capturedEnd();
    }
    sanitized += result.mid(offset);
    return sanitized;
}

} // namespace

NoteEditor::NoteEditor(QWidget *parent)
    : QTextEdit(parent)
{
    setFrameShape(QFrame::NoFrame);
    setAcceptRichText(true);
    setTabChangesFocus(false);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setContentsMargins(0, 0, 0, 0);
    setViewportMargins(0, 0, 0, 0);
    // The placeholder is painted by paintEvent instead of QTextEdit, so that an
    // empty list, quote or code block does not show it again.
    m_placeholder = QStringLiteral("写下就好...");
    document()->setDocumentMargin(0);
    document()->setIndentWidth(30.0);
    document()->setDefaultFont(Theme::editorFont(11));
    setFont(Theme::editorFont(11));
    m_appliedFontFamily = bodyFontFamily();
    runCleanDocumentTransaction([] {});
    setTextColor(m_palette.ink);
    setStyleSheet(QStringLiteral(
        "QTextEdit { background: transparent; border: none; padding: 0; }"
        "QScrollBar:vertical { width: 8px; background: transparent; margin: 2px 0; }"
        "QScrollBar::handle:vertical { background: rgba(0,0,0,0.16); border-radius: 3px; min-height: 24px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"));

    QPalette pal = palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Text, m_palette.ink);
    pal.setColor(QPalette::PlaceholderText, m_palette.muted);
    pal.setColor(QPalette::Highlight, m_palette.selection);
    pal.setColor(QPalette::HighlightedText, m_palette.selectionText);
    setPalette(pal);
    viewport()->setAutoFillBackground(false);

    connect(this, &QTextEdit::textChanged, this, [this] {
        // Undo can revert a stored fold state without going through the fold
        // commands, so visibility is reconciled on every document change.
        applyTodoVisibility();
        if (m_findBar && m_findBar->isVisible())
            updateFindMatches();
        emit contentChanged();
    });
    connect(this, &QTextEdit::currentCharFormatChanged, this, &NoteEditor::formatStateChanged);
    connect(this, &QTextEdit::cursorPositionChanged, this, &NoteEditor::formatStateChanged);
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this,
            [this](int, int) { updateChromeScrollbarMargin(); });
}

void NoteEditor::setNoteColor(NoteColor color, const QString &customColor)
{
    const Theme::NotePalette oldPalette = m_palette;
    m_color = color;
    m_palette = Theme::notePalette(color, customColor);
    QPalette pal = palette();
    pal.setColor(QPalette::Text, m_palette.ink);
    pal.setColor(QPalette::PlaceholderText, m_palette.muted);
    pal.setColor(QPalette::Highlight, m_palette.selection);
    pal.setColor(QPalette::HighlightedText, m_palette.selectionText);
    setPalette(pal);
    if (oldPalette.ink != m_palette.ink || oldPalette.secondary != m_palette.secondary
        || oldPalette.muted != m_palette.muted || oldPalette.link != m_palette.link)
        applyInkColor(oldPalette, m_palette);
    refreshTablePalette();
    if (m_findBar)
        updateFindBarStyle();
    viewport()->update();
}

void NoteEditor::setNoteFontFamily(const QString &family)
{
    m_fontFamily = family;
    applyFontFamily();
}

void NoteEditor::setDefaultFontFamily(const QString &family)
{
    if (m_defaultFontFamily == family)
        return;
    m_defaultFontFamily = family;
    if (m_fontFamily.isEmpty())
        applyFontFamily();
}

QString NoteEditor::effectiveFontFamily() const
{
    return m_fontFamily.isEmpty() ? m_defaultFontFamily : m_fontFamily;
}

QString NoteEditor::bodyFontFamily() const
{
    return bodyFontFamilies().value(0, Theme::defaultFontFamily());
}

QStringList NoteEditor::bodyFontFamilies() const
{
    return Theme::fontFamiliesFor(effectiveFontFamily());
}

bool NoteEditor::applyLineHeight(QTextBlockFormat &format) const
{
    return applyBlockLineHeight(format, m_baseFontPointSize);
}

// Clears the old shaded and bold first row from legacy tables.
static void migrateLegacyTableHeaders(QTextDocument *document)
{
    for (QTextFrame *frame : document->rootFrame()->childFrames()) {
        auto *table = qobject_cast<QTextTable *>(frame);
        if (!table || table->format().toTableFormat().headerRowCount() <= 0)
            continue;
        for (int column = 0; column < table->columns(); ++column) {
            QTextTableCell cell = table->cellAt(0, column);
            QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
            cellFormat.clearBackground();
            cell.setFormat(cellFormat);
            for (QTextBlock cellBlock = document->findBlock(cell.firstPosition());
                 cellBlock.isValid() && cellBlock.position() <= cell.lastPosition();
                 cellBlock = cellBlock.next()) {
                if (cellBlock.text().isEmpty())
                    continue;
                QTextCursor cursor(cellBlock);
                cursor.select(QTextCursor::BlockUnderCursor);
                QTextCharFormat plain;
                plain.setFontWeight(QFont::Normal);
                cursor.mergeCharFormat(plain);
            }
        }
    }
}

void NoteEditor::setLegacyLayout(bool legacy)
{
    m_legacyLayout = legacy;
}

void NoteEditor::migrateLegacyLayout()
{
    if (!m_legacyLayout)
        return;
    m_legacyLayout = false;
    const QHash<int, QTextTable *> tableForBlock = tableBlockMap(document());
    migrateLegacyTableHeaders(document());
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        QTextBlockFormat blockFormat = block.blockFormat();
        const bool inTable = tableForBlock.contains(block.position());
        const bool codeBlock = !inTable && isCodeBlockFormat(blockFormat);
        const QString text = block.text();
        const bool todo = !inTable && !codeBlock
            && (text.startsWith(QStringLiteral("☐ ")) || text.startsWith(QStringLiteral("☑ ")));
        bool formatChanged = false;
        if (todo) {
            const qreal oldMargin = blockFormat.leftMargin();
            const int level = oldMargin < TodoGutter ? 0
                : std::clamp(qRound((oldMargin - TodoGutter) / LegacyTodoIndentStep), 0, MaxTodoLevel);
            const qreal newMargin = TodoGutter + level * TodoIndentStep;
            if (!qFuzzyCompare(blockFormat.leftMargin() + 1.0, newMargin + 1.0)) {
                blockFormat.setLeftMargin(newMargin);
                formatChanged = true;
            }
        }
        const bool legacyQuote = !inTable && !codeBlock && !todo
            && !hasVisibleBackground(blockFormat.background())
            && qFuzzyCompare(blockFormat.leftMargin() + 1.0, LegacyQuoteLeftMargin + 1.0)
            && !text.contains(QChar::ObjectReplacementCharacter);
        if (legacyQuote) {
            blockFormat.setLeftMargin(QuoteLeftMargin);
            formatChanged = true;
        }
        if (formatChanged) {
            QTextCursor cursor(block);
            cursor.setBlockFormat(blockFormat);
        }
        if (codeBlock)
            continue;
        if (!inTable && blockFormat.headingLevel() > 0) {
            applyParagraphFont(blockFormat.headingLevel(), block);
            continue;
        }
        const int end = block.position() + block.length() - 1;
        for (int position = block.position(); position < end; ++position) {
            QTextCursor probe(document());
            probe.setPosition(position + 1);
            const QTextCharFormat current = probe.charFormat();
            QTextCharFormat patch;
            bool changed = false;
            if (isCodeCharFormat(current)) {
                if (current.fontFamilies().toStringList() != Theme::codeFontFamilies()) {
                    patch.setFontFamilies(Theme::codeFontFamilies());
                    changed = true;
                }
                if (!qFuzzyCompare(current.fontPointSize() + 1.0, qreal(m_baseFontPointSize) + 1.0)) {
                    patch.setFontPointSize(m_baseFontPointSize);
                    changed = true;
                }
                if (!current.fontFixedPitch()) {
                    patch.setFontFixedPitch(true);
                    changed = true;
                }
                const QBrush background = current.background();
                if (background.style() != Qt::NoBrush
                    && background.color().alpha() > 0
                    && background.color().alpha() <= 32
                    && background.color().alpha() != 1) {
                    patch.setBackground(QColor(0, 0, 0, 1));
                    changed = true;
                }
            } else {
                const qreal size = current.fontPointSize();
                if (size > 0 && qAbs(size - 13.0) < 0.01 && m_baseFontPointSize != 13) {
                    patch.setFontPointSize(m_baseFontPointSize);
                    changed = true;
                }
            }
            if (legacyQuote && current.foreground().style() != Qt::NoBrush
                && current.foreground().color().rgba() == m_palette.secondary.rgba()) {
                patch.setForeground(m_palette.ink);
                changed = true;
            }
            if (changed) {
                QTextCursor cursor(document());
                cursor.setPosition(position);
                cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                cursor.mergeCharFormat(patch);
            }
        }
    }
}

void NoteEditor::rememberTableBlocks(QTextTable *table)
{
    if (table && !m_pendingTables.contains(table))
        m_pendingTables.append(table);
}

// Sets the table frame top margin from the preceding block role; bottom stays 0
// because the next block owns the collapsed spacing after the table.
static void updateTableTopMargin(QTextTable *table, bool prevVisible, LayoutRole prevRole)
{
    if (!table)
        return;
    QTextTableFormat tableFormat = table->format().toTableFormat();
    qreal topMargin = 0.0;
    if (prevVisible) {
        topMargin = prevRole == LayoutRole::Code
            ? CodeBlockOuterMargin + std::max(bottomSpacingFor(LayoutRole::Code), 0.0)
            : std::max(bottomSpacingFor(prevRole), 0.0);
    }
    if (qFuzzyCompare(tableFormat.topMargin() + 1.0, topMargin + 1.0)
        && qFuzzyCompare(tableFormat.bottomMargin() + 1.0, 1.0)) {
        return;
    }
    tableFormat.setTopMargin(topMargin);
    tableFormat.setBottomMargin(0.0);
    table->setFormat(tableFormat);
}

struct BlockLayoutEntry {
    QTextBlock block;
    LayoutRole role = LayoutRole::Body;
    bool visible = false;
    bool inTable = false;
    QTextTable *table = nullptr;
};

// Classifies every document block for line-height and vertical-spacing normalization.
// tableForBlock maps cell-block positions to their owning table, including tables
// created inside an open edit block (where rootFrame child frames are not visible).
static QList<BlockLayoutEntry> collectBlockLayoutEntries(
    QTextDocument *document, const QHash<int, QTextTable *> &tableForBlock)
{
    QList<BlockLayoutEntry> entries;
    entries.reserve(document->blockCount());
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next()) {
        const QTextBlockFormat format = block.blockFormat();
        QTextTable *table = tableForBlock.value(block.position(), nullptr);
        const bool inTable = table != nullptr;
        const bool code = !inTable && isCodeBlockFormat(format);
        const QString text = block.text();
        const bool todo = !inTable && !code
            && (text.startsWith(QStringLiteral("☐ ")) || text.startsWith(QStringLiteral("☑ ")));
        const bool rule = !inTable && !code && text == horizontalRuleText();
        const bool quote = !inTable && !code && !todo && !rule
            && !hasVisibleBackground(format.background())
            && (qFuzzyCompare(format.leftMargin() + 1.0, QuoteLeftMargin + 1.0)
                || qFuzzyCompare(format.leftMargin() + 1.0, LegacyQuoteLeftMargin + 1.0))
            && !text.contains(QChar::ObjectReplacementCharacter);
        LayoutRole role = LayoutRole::Body;
        if (inTable)
            role = LayoutRole::TableCell;
        else if (code)
            role = LayoutRole::Code;
        else if (todo)
            role = LayoutRole::Todo;
        else if (rule)
            role = LayoutRole::Rule;
        else if (quote)
            role = LayoutRole::Quote;
        else if (block.textList() != nullptr)
            role = LayoutRole::ListItem;
        else if (format.headingLevel() == 1)
            role = LayoutRole::Heading1;
        else if (format.headingLevel() == 2)
            role = LayoutRole::Heading2;
        else if (format.headingLevel() == 3)
            role = LayoutRole::Heading3;
        entries.append({block, role, block.isVisible(), inTable, table});
    }
    return entries;
}

// Applies role-owned block format properties and the target pixel line height.
static bool prepareBlockLayout(LayoutRole role, QTextBlockFormat &format, qreal basePointSize)
{
    bool changed = false;
    if (role == LayoutRole::Code) {
        if (!format.boolProperty(CodeBlockProperty)) {
            format.setProperty(CodeBlockProperty, true);
            changed = true;
        }
        const QColor marker(0, 0, 0, 1);
        const QBrush background = format.background();
        if (background.style() == Qt::NoBrush || background.color() != marker) {
            format.setBackground(marker);
            changed = true;
        }
        if (!qFuzzyCompare(format.leftMargin() + 1.0, CodeBlockLeftInset + 1.0)) {
            format.setLeftMargin(CodeBlockLeftInset);
            changed = true;
        }
        if (!qFuzzyCompare(format.rightMargin() + 1.0, 1.0)) {
            format.setRightMargin(0);
            changed = true;
        }
    } else if (format.boolProperty(CodeBlockProperty)) {
        format.clearProperty(CodeBlockProperty);
        changed = true;
    }

    if (role == LayoutRole::Quote
        && qFuzzyCompare(format.leftMargin() + 1.0, LegacyQuoteLeftMargin + 1.0)) {
        format.setLeftMargin(QuoteLeftMargin);
        changed = true;
    } else if (role == LayoutRole::Todo && format.leftMargin() < TodoGutter) {
        format.setLeftMargin(TodoGutter);
        changed = true;
    }

    if (role == LayoutRole::Rule) {
        const qreal target = RuleLineHeight * fontPixelSizeFor(basePointSize) / 15.0;
        if (format.lineHeightType() != QTextBlockFormat::MinimumHeight
            || qAbs(format.lineHeight() - target) > 0.01) {
            format.setLineHeight(target, QTextBlockFormat::MinimumHeight);
            changed = true;
        }
    } else if (applyBlockLineHeight(format, basePointSize)) {
        changed = true;
    }
    return changed;
}

// Marks code/rule/todo glyphs and clears legacy completed-todo text styling.
static void normalizeBlockCharFormat(const QTextBlock &block, LayoutRole role,
                              const QColor &ink, const QColor &muted)
{
    if (role == LayoutRole::Code) {
        QTextCharFormat expected;
        expected.setFontFamilies(Theme::codeFontFamilies());
        expected.setFontPointSize(CodeBlockPointSize);
        expected.setFontFixedPitch(true);
        expected.setForeground(ink);
        bool matches = false;
        if (block.length() > 1) {
            QTextCursor probe(block);
            probe.setPosition(block.position() + 1);
            const QTextCharFormat current = probe.charFormat();
            matches = current.fontFixedPitch()
                && qAbs(current.fontPointSize() - CodeBlockPointSize) < 0.01
                && current.fontFamilies().toStringList() == Theme::codeFontFamilies()
                && current.foreground().color().rgba() == ink.rgba();
        } else {
            const QTextCharFormat current = block.charFormat();
            matches = current.fontFixedPitch()
                && qAbs(current.fontPointSize() - CodeBlockPointSize) < 0.01
                && current.fontFamilies().toStringList() == Theme::codeFontFamilies();
        }
        if (!matches) {
            QTextCursor cursor(block);
            cursor.select(QTextCursor::BlockUnderCursor);
            if (cursor.hasSelection()) {
                cursor.mergeCharFormat(expected);
            } else {
                QTextCursor blockCursor(block);
                blockCursor.mergeCharFormat(expected);
            }
        }
    } else if (role == LayoutRole::Rule) {
        if (block.length() > 1) {
            QTextCursor probe(block);
            probe.setPosition(block.position() + 1);
            if (probe.charFormat().foreground().color().alpha() != 0) {
                QTextCursor cursor(block);
                cursor.select(QTextCursor::BlockUnderCursor);
                QTextCharFormat hidden;
                hidden.setForeground(QColor(0, 0, 0, 0));
                cursor.mergeCharFormat(hidden);
            }
        }
    } else if (role == LayoutRole::Todo) {
        QTextCursor probe(block);
        probe.setPosition(block.position() + 1);
        const QTextCharFormat first = probe.charFormat();
        if (first.foreground().color().alpha() != 0 || first.fontStrikeOut()) {
            QTextCursor cursor(block);
            cursor.setPosition(block.position());
            cursor.setPosition(block.position() + 1, QTextCursor::KeepAnchor);
            QTextCharFormat glyph;
            glyph.setForeground(QColor(0, 0, 0, 0));
            glyph.setFontStrikeOut(false);
            cursor.mergeCharFormat(glyph);
        }
        if (block.text().startsWith(QStringLiteral("☑ "))) {
            QTextCursor body(block);
            body.setPosition(block.position() + 1);
            body.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
            if (body.hasSelection()) {
                const QTextCharFormat current = body.charFormat();
                if (current.fontStrikeOut()
                    || (current.foreground().style() != Qt::NoBrush
                        && current.foreground().color().rgba() == muted.rgba())) {
                    QTextCharFormat fix;
                    fix.setFontStrikeOut(false);
                    fix.setForeground(ink);
                    body.mergeCharFormat(fix);
                }
            }
        }
    }
}

void NoteEditor::normalizeBlockLayout()
{
    if (m_normalizingLayout)
        return;
    m_normalizingLayout = true;

    QHash<int, QTextTable *> tableForBlock = tableBlockMap(document());
    for (QTextTable *table : m_pendingTables)
        mapTableBlocks(table, document(), tableForBlock);
    const QList<BlockLayoutEntry> entries = collectBlockLayoutEntries(document(), tableForBlock);

    QList<LayoutRole> nextVisibleRole(entries.size());
    QList<bool> hasNextVisible(entries.size());
    bool sawNext = false;
    LayoutRole nextRole = LayoutRole::Body;
    for (int i = entries.size() - 1; i >= 0; --i) {
        nextVisibleRole[i] = nextRole;
        hasNextVisible[i] = sawNext;
        if (entries.at(i).visible) {
            nextRole = entries.at(i).role;
            sawNext = true;
        }
    }

    bool prevVisible = false;
    bool inTableRun = false;
    LayoutRole prevRole = LayoutRole::Body;
    for (int i = 0; i < entries.size(); ++i) {
        const BlockLayoutEntry &entry = entries.at(i);
        QTextBlockFormat format = entry.block.blockFormat();
        bool formatChanged = false;

        if (entry.inTable) {
            if (!inTableRun) {
                inTableRun = true;
                updateTableTopMargin(entry.table, prevVisible, prevRole);
            }
        } else if (inTableRun) {
            inTableRun = false;
            prevVisible = true;
            prevRole = LayoutRole::TableCell;
        }

        if (prepareBlockLayout(entry.role, format, m_baseFontPointSize)) {
            formatChanged = true;
        }

        qreal topMargin = 0.0;
        qreal bottomMargin = 0.0;
        if (!entry.inTable && entry.visible) {
            if (entry.role == LayoutRole::Code) {
                const bool previousIsCode = prevVisible && prevRole == LayoutRole::Code;
                if (!previousIsCode) {
                    topMargin = (prevVisible ? bottomSpacingFor(prevRole) : 0.0)
                        + CodeBlockOuterMargin + CodeBlockPadding;
                }
                const bool nextIsCode = hasNextVisible.at(i)
                    && nextVisibleRole.at(i) == LayoutRole::Code;
                bottomMargin = nextIsCode ? 0.0 : CodeBlockPadding;
            } else if (prevVisible && prevRole == LayoutRole::Quote
                       && entry.role == LayoutRole::Quote) {
                topMargin = 0.0;
            } else if (prevVisible && prevRole == LayoutRole::Code) {
                topMargin = CodeBlockOuterMargin
                    + std::max(bottomSpacingFor(LayoutRole::Code), topSpacingFor(entry.role));
            } else if (prevVisible) {
                topMargin = std::max(bottomSpacingFor(prevRole), topSpacingFor(entry.role));
            } else {
                topMargin = topSpacingFor(entry.role);
            }
        }
        if (!qFuzzyCompare(format.topMargin() + 1.0, topMargin + 1.0)) {
            format.setTopMargin(topMargin);
            formatChanged = true;
        }
        if (!qFuzzyCompare(format.bottomMargin() + 1.0, bottomMargin + 1.0)) {
            format.setBottomMargin(bottomMargin);
            formatChanged = true;
        }
        if (formatChanged) {
            QTextCursor cursor(entry.block);
            cursor.setBlockFormat(format);
        }
        normalizeBlockCharFormat(entry.block, entry.role, m_palette.ink, m_palette.muted);

        if (!entry.inTable && entry.visible) {
            prevVisible = true;
            prevRole = entry.role;
        }
    }
    m_pendingTables.clear();
    m_normalizingLayout = false;
}

QList<NoteEditor::AnchorEditSnapshot> NoteEditor::collectAnchorEditSnapshots(
    int editStart, int editEnd, bool collapsedInsertion, int insertPosition) const
{
    QList<AnchorEditSnapshot> snapshots;
    if (!document())
        return snapshots;
    const int maxPosition = std::max(0, document()->characterCount() - 1);
    const int clampedStart = std::clamp(editStart, 0, maxPosition);
    const int lastPosition = collapsedInsertion || editEnd <= editStart
        ? clampedStart
        : std::clamp(editEnd - 1, 0, maxPosition);
    QTextBlock block = document()->findBlock(clampedStart);
    const QTextBlock last = document()->findBlock(lastPosition);
    while (block.isValid()) {
        const int blockStart = block.position();
        const QString text = block.text();
        const QList<AnchorRun> runs = anchorRunsInBlock(block);
        for (const AnchorRun &run : runs) {
            const bool boundaryInsertion = collapsedInsertion
                && (insertPosition == run.start || insertPosition == run.end);
            const bool activeMatch = boundaryInsertion && !m_anchorEditHref.isEmpty()
                && insertPosition == run.end
                && (m_anchorEditAutoUrl || run.href == m_anchorEditHref);
            bool touched = false;
            if (collapsedInsertion) {
                touched = (insertPosition > run.start && insertPosition < run.end)
                    || activeMatch;
                if (boundaryInsertion && !touched) {
                    if (insertPosition != run.end)
                        continue;
                    const QString runText =
                        text.mid(run.start - blockStart, run.end - run.start);
                    QString normalized;
                    if (!linkTargetForToken(runText, &normalized)
                        || normalized != run.href) {
                        continue;
                    }
                    touched = true;
                }
            } else {
                touched = editEnd > run.start && editStart < run.end;
            }
            if (!touched)
                continue;
            const QString runText =
                text.mid(run.start - blockStart, run.end - run.start);
            QString normalized;
            bool autoUrl = linkTargetForToken(runText, &normalized)
                && normalized == run.href;
            if (activeMatch)
                autoUrl = m_anchorEditAutoUrl;
            if (boundaryInsertion && insertPosition == run.start && !autoUrl)
                continue;
            snapshots.append({run.start, run.end, run.href, autoUrl});
        }
        if (block == last)
            break;
        block = block.next();
    }
    return snapshots;
}

void NoteEditor::synchronizeAnchorsAfterEdit(const QList<AnchorEditSnapshot> &snapshots,
                                             int editStart, int editEnd, int oldCharCount)
{
    if (snapshots.isEmpty() || m_syncingAnchors)
        return;
    const int maxPosition = std::max(0, document()->characterCount() - 1);
    const int delta = document()->characterCount() - oldCharCount;
    const int oldRemoved = std::max(0, editEnd - editStart);
    const int newInserted = std::max(0, oldRemoved + delta);
    const int insertedStart = std::clamp(editStart, 0, maxPosition);
    const int insertedEnd =
        std::clamp(insertedStart + newInserted, insertedStart, maxPosition);
    struct MappedAnchor
    {
        AnchorEditSnapshot snapshot;
        int start = 0;
        int end = 0;
    };
    QList<MappedAnchor> mapped;
    QList<QPair<int, int>> protectedRanges;
    for (const AnchorEditSnapshot &snapshot : snapshots) {
        int start = snapshot.start;
        int end = snapshot.end;
        if (editStart == editEnd) {
            const int position = editStart;
            if (start > position)
                start += delta;
            if (end >= position)
                end += delta;
        } else {
            if (start > editStart && start < editEnd)
                start = editStart;
            else if (start >= editEnd)
                start += delta;
            if (end <= editStart)
                end = snapshot.end;
            else if (end >= editEnd)
                end += delta;
            else
                end = editStart + newInserted;
        }
        start = std::clamp(start, 0, maxPosition);
        end = std::clamp(end, 0, maxPosition);
        if (end <= start)
            continue;
        mapped.append({snapshot, start, end});
        if (!snapshot.autoUrl)
            protectedRanges.append({start, end});
    }
    if (mapped.isEmpty())
        return;
    m_syncingAnchors = true;
    for (const MappedAnchor &item : mapped) {
        QTextCursor cursor(document());
        cursor.setPosition(item.start);
        cursor.setPosition(item.end, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(linkCharFormat(item.snapshot.href, m_palette.link));
    }
    for (const MappedAnchor &item : mapped) {
        if (!item.snapshot.autoUrl)
            continue;
        synchronizeAutoUrlAnchor(item.start, item.end, protectedRanges);
    }
    m_syncingAnchors = false;
}

void NoteEditor::synchronizeAutoUrlAnchor(int mappedStart, int mappedEnd,
                                          const QList<QPair<int, int>> &protectedRanges)
{
    const int maxPosition = std::max(0, document()->characterCount() - 1);
    mappedStart = std::clamp(mappedStart, 0, maxPosition);
    mappedEnd = std::clamp(mappedEnd, mappedStart, maxPosition);
    if (mappedEnd <= mappedStart)
        return;
    QList<QPair<int, int>> keptSpans;
    QTextBlock block = document()->findBlock(mappedStart);
    const QTextBlock last = document()->findBlock(std::max(mappedStart, mappedEnd - 1));
    while (block.isValid()) {
        const int blockStart = block.position();
        const QString blockText = block.text();
        const int blockEnd = blockStart + static_cast<int>(blockText.size());
        if (blockStart < mappedEnd && blockEnd > mappedStart) {
            const QList<LinkSpan> spans = linkSpansInText(blockText);
            for (const LinkSpan &span : spans) {
                const int absoluteStart = blockStart + span.start;
                const int absoluteEnd = absoluteStart + span.length;
                if (absoluteEnd <= mappedStart || absoluteStart >= mappedEnd)
                    continue;
                QTextCursor cursor(block);
                cursor.setPosition(absoluteStart);
                cursor.setPosition(absoluteEnd, QTextCursor::KeepAnchor);
                cursor.mergeCharFormat(linkCharFormat(span.href, m_palette.link));
                keptSpans.append({absoluteStart, absoluteEnd});
            }
        }
        if (block == last)
            break;
        block = block.next();
    }
    const bool keepPartialUrl = !m_anchorEditHref.isEmpty() && m_anchorEditAutoUrl;
    QList<QPair<int, int>> sortedProtected = protectedRanges;
    std::sort(sortedProtected.begin(), sortedProtected.end());
    int keptIndex = 0;
    int protectedIndex = 0;
    QTextCursor probeCursor(document());
    QTextCursor clearCursor(document());
    for (int position = mappedStart; position < mappedEnd; ++position) {
        while (keptIndex < keptSpans.size() && keptSpans.at(keptIndex).second <= position)
            ++keptIndex;
        if (keptIndex < keptSpans.size() && keptSpans.at(keptIndex).first <= position
            && position < keptSpans.at(keptIndex).second) {
            continue;
        }
        while (protectedIndex < sortedProtected.size()
               && sortedProtected.at(protectedIndex).second <= position) {
            ++protectedIndex;
        }
        if (protectedIndex < sortedProtected.size()
            && sortedProtected.at(protectedIndex).first <= position
            && position < sortedProtected.at(protectedIndex).second) {
            continue;
        }
        probeCursor.setPosition(position + 1);
        if (!probeCursor.charFormat().isAnchor())
            continue;
        const QTextBlock charBlock = document()->findBlock(position);
        const int local = position - charBlock.position();
        if (local < 0 || local >= charBlock.text().size())
            continue;
        const QChar character = charBlock.text().at(local);
        if (keepPartialUrl && isAsciiUrlChar(character))
            continue;
        clearCursor.setPosition(position);
        clearCursor.setPosition(position + 1, QTextCursor::KeepAnchor);
        QTextCharFormat plain;
        plain.setAnchor(false);
        plain.setAnchorHref(QString());
        plain.setFontUnderline(false);
        plain.setForeground(m_palette.ink);
        clearCursor.mergeCharFormat(plain);
    }
}

void NoteEditor::runCleanDocumentTransaction(const std::function<void()> &edit)
{
    const bool previous = document()->isUndoRedoEnabled();
    document()->setUndoRedoEnabled(false);
    {
        const QSignalBlocker blocker(this);
        edit();
        normalizeBlockLayout();
        normalizeInlineCodeSpaces();
    }
    document()->setUndoRedoEnabled(previous);
    document()->clearUndoRedoStacks();
    document()->setModified(false);
}

void NoteEditor::applyFontFamily()
{
    const QString family = bodyFontFamily();
    const QStringList targetFamilies = bodyFontFamilies();
    const QString previousFamily = m_appliedFontFamily;
    m_appliedFontFamily = family;

    QFont font = Theme::editorFont(m_baseFontPointSize);
    font.setFamilies(targetFamilies);
    document()->setDefaultFont(font);
    setFont(font);

    if (!document()->isEmpty() && previousFamily != family) {
        // HTML round trips turn the body font-family into explicit character
        // formats. Rewrite only those explicit runs; characters without a
        // family already follow the document default and need no edit.
        const bool hadUndo = document()->availableUndoSteps() > 0;
        const bool undoEnabled = document()->isUndoRedoEnabled();
        if (!hadUndo)
            document()->setUndoRedoEnabled(false);
        {
            const QSignalBlocker blocker(this);
            QTextCursor edit(document());
            edit.beginEditBlock();
            for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
                const int end = block.position() + block.length() - 1;
                for (int position = block.position(); position < end; ++position) {
                    QTextCursor probe(document());
                    probe.setPosition(position + 1);
                    const QTextCharFormat format = probe.charFormat();
                    const QStringList families = format.fontFamilies().toStringList();
                    if (families.isEmpty())
                        continue;
                    const QString current = families.first();
                    if (isCodeCharFormat(format)
                        || hasVisibleBackground(block.blockFormat().background()))
                        continue;
                    if (current == family && families == targetFamilies)
                        continue;
                    QTextCursor cursor(document());
                    cursor.setPosition(position);
                    cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                    QTextCharFormat patch;
                    patch.setFontFamilies(targetFamilies);
                    cursor.mergeCharFormat(patch);
                }
            }
            edit.endEditBlock();
        }
        if (!hadUndo) {
            document()->setUndoRedoEnabled(undoEnabled);
            document()->clearUndoRedoStacks();
            document()->setModified(false);
        }
    }
    document()->markContentsDirty(0, document()->characterCount());
    viewport()->update();
}


void NoteEditor::setTextColor(const QColor &color)
{
    QTextCharFormat format;
    format.setForeground(color.isValid() ? color : m_palette.ink);
    mergeCurrentCharFormat(format);
    emit formatStateChanged();
}

void NoteEditor::setSelectionFontPointSize(int pointSize)
{
    const qreal size = pointSize <= 0 ? m_baseFontPointSize
                                      : std::clamp(qreal(pointSize), 8.0, 48.0);
    QTextCharFormat format;
    format.setFontPointSize(size);
    mergeCurrentCharFormat(format);
    emit formatStateChanged();
}

qreal NoteEditor::currentTextPointSize() const
{
    return textCursor().charFormat().fontPointSize();
}


void NoteEditor::applyInkColor(const Theme::NotePalette &oldPalette,
                               const Theme::NotePalette &newPalette)
{
    if (document()->isEmpty())
        return;
    const QColor oldInk = oldPalette.ink;
    const QColor newInk = newPalette.ink;

    // Only unstyled text and the previous palette's quote/link colors follow
    // the new palette; user-chosen ink colors are preserved.
    const QColor legacyDefault = Theme::textPrimary();
    const bool hadUndo = document()->availableUndoSteps() > 0;
    const bool previous = document()->isUndoRedoEnabled();
    if (!hadUndo)
        document()->setUndoRedoEnabled(false);
    {
        const QSignalBlocker blocker(this);
        QTextCursor edit(document());
        edit.beginEditBlock();
        for (int position = 0; position < document()->characterCount() - 1; ++position) {
            // charFormat() reads the character before the cursor, so probe one
            // position ahead to inspect the character this iteration patches.
            QTextCursor probe(document());
            probe.setPosition(position + 1);
            const QTextCharFormat characterFormat = probe.charFormat();
            const QBrush foreground = characterFormat.foreground();
            const QColor current = foreground.color();
            QTextCharFormat patch;
            auto sameColor = [](const QColor &left, const QColor &right) {
                return left.rgba() == right.rgba();
            };
            if (characterFormat.isAnchor() || sameColor(current, oldPalette.link)) {
                // Links keep the palette link color instead of following the ink.
                patch.setForeground(newPalette.link);
            } else if (sameColor(current, oldPalette.secondary)) {
                patch.setForeground(newPalette.secondary);
            } else if (sameColor(current, oldPalette.muted)) {
                patch.setForeground(newPalette.muted);
            } else {
                const bool unset = foreground.style() == Qt::NoBrush;
                if (!unset && !sameColor(current, oldInk) && !sameColor(current, legacyDefault)
                    && !sameColor(current, QColor(Qt::black))
                    && !sameColor(current, QColor(Qt::white)))
                    continue;
                patch.setForeground(newInk);
            }
            QTextCursor cursor(document());
            cursor.setPosition(position);
            cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(patch);
        }
        edit.endEditBlock();
    }
    if (!hadUndo) {
        document()->setUndoRedoEnabled(previous);
        document()->clearUndoRedoStacks();
        document()->setModified(false);
    }
    applyTodoVisibility();
    emit contentChanged();
}

void NoteEditor::loadHtml(const QString &html)
{
    m_imageCursor = QTextCursor();
    clearImageSelection();
    m_appliedFontFamily.clear();
    if (html.trimmed().isEmpty()) {
        m_legacyLayout = false;
        runCleanDocumentTransaction([this] { clear(); });
        return;
    }
    // Loading is not an edit: do not report it as a content change. Older
    // notes have no line-height metadata, so normalize every block (including
    // table cells) before the undo state is restored.
    runCleanDocumentTransaction([this, &html] {
        setHtml(sanitizeHtml(html));
        migrateLegacyLayout();
    });
    // A freshly parsed document carries no fold state and nothing hidden.
    // Normalizing the todo gutter here keeps that migration out of the undo
    // stack and out of the modified flag.
    applyTodoVisibility();
    refreshTablePalette();
    document()->clearUndoRedoStacks();
    document()->setModified(false);
}

void NoteEditor::setPlainText(const QString &text)
{
    runCleanDocumentTransaction([this, &text] { QTextEdit::setPlainText(text); });
}

namespace {

// Escapes inline Markdown punctuation so literal text keeps its meaning.
QString escapeMarkdownInline(QString text)
{
    QString escaped;
    escaped.reserve(text.size() + 8);
    for (const QChar character : text) {
        if (character == QChar::LineSeparator || character == QChar::ParagraphSeparator) {
            escaped += QStringLiteral("  \n");
            continue;
        }
        if (character == QLatin1Char('\\') || character == QLatin1Char('`')
            || character == QLatin1Char('*') || character == QLatin1Char('_')
            || character == QLatin1Char('[') || character == QLatin1Char(']')
            || character == QLatin1Char('<') || character == QLatin1Char('>')
            || character == QLatin1Char('~')) {
            escaped += QLatin1Char('\\');
        }
        escaped += character;
    }
    return escaped;
}

// Wraps a Markdown link or image destination when it contains brackets.
QString markdownDestination(const QString &target)
{
    if (target.isEmpty())
        return QStringLiteral("<>");
    const bool needsBrackets = std::any_of(target.cbegin(), target.cend(), [](QChar character) {
        return character.isSpace() || character == QLatin1Char('(')
            || character == QLatin1Char(')') || character == QLatin1Char('<')
            || character == QLatin1Char('>');
    });
    if (!needsBrackets)
        return target;
    QString escaped = target;
    escaped.replace(QLatin1Char('<'), QStringLiteral("\\<"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("\\>"));
    return QLatin1Char('<') + escaped + QLatin1Char('>');
}

// Escapes block-level markers that would otherwise change a paragraph kind.
QString escapeMarkdownBlockStart(QString text)
{
    int leading = 0;
    while (leading < text.size() && text.at(leading) == QLatin1Char(' '))
        ++leading;
    const QString rest = text.mid(leading);
    if (rest.isEmpty())
        return text;
    const QString trimmed = rest.trimmed();
    if (trimmed == QStringLiteral("-") || trimmed == QStringLiteral("+")
        || rest.startsWith(QLatin1Char('#')) || rest.startsWith(QLatin1Char('>'))
        || rest.startsWith(QStringLiteral("- ")) || rest.startsWith(QStringLiteral("+ "))
        || rest.startsWith(QStringLiteral("* ")) || rest.startsWith(QStringLiteral("---"))) {
        return text.left(leading) + QLatin1Char('\\') + rest;
    }
    if (rest.at(0).isDigit()) {
        int index = 1;
        while (index < rest.size() && rest.at(index).isDigit())
            ++index;
        if (index < rest.size()
            && (rest.at(index) == QLatin1Char('.') || rest.at(index) == QLatin1Char(')'))) {
            const bool hasSpace = index + 1 < rest.size()
                && rest.at(index + 1) == QLatin1Char(' ');
            const bool emptyMarker = rest.mid(index + 1).trimmed().isEmpty();
            if (hasSpace || emptyMarker) {
                return text.left(leading) + rest.left(index) + QLatin1Char('\\')
                    + rest.mid(index);
            }
        }
    }
    return text;
}

// Returns the longest consecutive backtick run in a code fragment.
int longestBacktickRun(const QString &text)
{
    int longest = 0;
    int run = 0;
    for (const QChar character : text) {
        if (character == QLatin1Char('`')) {
            ++run;
            longest = std::max(longest, run);
        } else {
            run = 0;
        }
    }
    return longest;
}

} // namespace

QString NoteEditor::markdownInline(const QTextBlock &block, int skipChars,
                                   bool suppressBold) const
{
    QString result;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const int fragmentStart = fragment.position() - block.position();
        const int fragmentEnd = fragmentStart + fragment.length();
        if (fragmentEnd <= skipChars)
            continue;
        const int localSkip = std::max(0, skipChars - fragmentStart);
        const QTextCharFormat format = fragment.charFormat();
        if (format.isImageFormat()) {
            const QTextImageFormat image = format.toImageFormat();
            QString target = image.name();
            const QUrl url(target);
            if (url.isLocalFile())
                target = url.toLocalFile();
            result += QStringLiteral("![](%1)").arg(markdownDestination(target));
            continue;
        }
        QString text = fragment.text().mid(localSkip);
        if (text.isEmpty())
            continue;
        if (isCodeCharFormat(format)) {
            text.replace(QChar::LineSeparator, QLatin1Char(' '));
            const QString delimiter(longestBacktickRun(text) + 1, QLatin1Char('`'));
            const bool pad = text.startsWith(QLatin1Char('`'))
                || text.endsWith(QLatin1Char('`'))
                || (text.startsWith(QLatin1Char(' ')) && text.endsWith(QLatin1Char(' '))
                    && text.trimmed().size() > 0);
            if (pad)
                result += delimiter + QLatin1Char(' ') + text + QLatin1Char(' ') + delimiter;
            else
                result += delimiter + text + delimiter;
            continue;
        }
        const QString escaped = escapeMarkdownInline(text);
        int start = 0;
        while (start < escaped.size() && escaped.at(start).isSpace())
            ++start;
        int end = escaped.size();
        while (end > start && escaped.at(end - 1).isSpace())
            --end;
        QString core = escaped.mid(start, end - start);
        if (!core.isEmpty()) {
            if (format.fontStrikeOut())
                core = QStringLiteral("~~") + core + QStringLiteral("~~");
            if (format.fontItalic())
                core = QLatin1Char('*') + core + QLatin1Char('*');
            if (!suppressBold && format.fontWeight() >= QFont::Bold)
                core = QStringLiteral("**") + core + QStringLiteral("**");
            if (format.fontUnderline() && !format.isAnchor())
                core = QStringLiteral("<u>") + core + QStringLiteral("</u>");
            if (format.isAnchor() && !format.anchorHref().isEmpty()) {
                core = QLatin1Char('[') + core + QStringLiteral("](")
                    + markdownDestination(format.anchorHref()) + QLatin1Char(')');
            }
        }
        result += escaped.left(start) + core + escaped.mid(end);
    }
    return result;
}

QString NoteEditor::markdownTable(const QTextTable *table) const
{
    if (!table || table->rows() <= 0 || table->columns() <= 0)
        return QString();
    const int rows = table->rows();
    const int columns = table->columns();
    auto cellText = [this](const QTextTableCell &cell) {
        QStringList parts;
        for (QTextBlock block = cell.firstCursorPosition().block(); block.isValid();
             block = block.next()) {
            if (block.position() > cell.lastPosition())
                break;
            QString part = markdownInline(block);
            part.replace(QStringLiteral("  \n"), QStringLiteral("<br>"));
            part.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
            part.replace(QLatin1Char('|'), QStringLiteral("\\|"));
            parts.append(part);
        }
        return parts.join(QStringLiteral("<br>"));
    };
    auto rowLine = [&cellText, columns](int row, const QTextTable *source) {
        QStringList cells;
        for (int column = 0; column < columns; ++column)
            cells.append(QStringLiteral(" ") + cellText(source->cellAt(row, column)) + QLatin1Char(' '));
        return QStringLiteral("|") + cells.join(QLatin1Char('|')) + QLatin1Char('|');
    };
    QStringList lines;
    lines.append(rowLine(0, table));
    QStringList separators;
    for (int column = 0; column < columns; ++column) {
        const QTextBlock header =
            table->cellAt(0, column).firstCursorPosition().block();
        const Qt::Alignment alignment = header.blockFormat().alignment();
        if (alignment & Qt::AlignHCenter)
            separators.append(QStringLiteral(":---:"));
        else if (alignment & Qt::AlignRight)
            separators.append(QStringLiteral("---:"));
        else
            separators.append(QStringLiteral("---"));
    }
    lines.append(QStringLiteral("| ") + separators.join(QStringLiteral(" | "))
                 + QStringLiteral(" |"));
    for (int row = 1; row < rows; ++row)
        lines.append(rowLine(row, table));
    return lines.join(QLatin1Char('\n'));
}

QString NoteEditor::noteMarkdown() const
{
    struct Item
    {
        QTextBlock block;
        QTextTable *table = nullptr;
    };
    QList<Item> items;
    if (QTextFrame *root = document()->rootFrame()) {
        for (QTextFrame::iterator it = root->begin(); !it.atEnd(); ++it) {
            if (QTextFrame *frame = it.currentFrame()) {
                if (auto *table = qobject_cast<QTextTable *>(frame))
                    items.append({QTextBlock(), table});
            } else if (QTextBlock block = it.currentBlock(); block.isValid()) {
                items.append({block, nullptr});
            }
        }
    }

    QStringList lines;
    bool previousWasList = false;
    bool previousWasQuote = false;
    auto addBlock = [&](const QString &text) {
        if (text.isEmpty())
            return;
        if (!lines.isEmpty() && !lines.last().isEmpty())
            lines.append(QString());
        lines.append(text.split(QLatin1Char('\n')));
        previousWasList = false;
        previousWasQuote = false;
    };
    auto addListLine = [&](const QString &text) {
        if (!previousWasList && !lines.isEmpty() && !lines.last().isEmpty())
            lines.append(QString());
        lines.append(text);
        previousWasList = true;
        previousWasQuote = false;
    };
    auto addQuoteLines = [&](const QStringList &quoteLines) {
        if (!previousWasQuote && !lines.isEmpty() && !lines.last().isEmpty())
            lines.append(QString());
        lines.append(quoteLines);
        previousWasList = false;
        previousWasQuote = true;
    };

    for (int index = 0; index < items.size(); ++index) {
        const Item &item = items.at(index);
        if (item.table) {
            addBlock(markdownTable(item.table));
            continue;
        }
        const QTextBlock block = item.block;
        if (isCodeBlockFormat(block.blockFormat())) {
            QStringList codeLines;
            codeLines.append(block.text());
            while (index + 1 < items.size() && !items.at(index + 1).table
                   && isCodeBlockFormat(items.at(index + 1).block.blockFormat())) {
                ++index;
                codeLines.append(items.at(index).block.text());
            }
            const int fenceLength = std::max(3, longestBacktickRun(codeLines.join(QLatin1Char('\n'))) + 1);
            const QString fence(fenceLength, QLatin1Char('`'));
            addBlock(fence + QLatin1Char('\n') + codeLines.join(QLatin1Char('\n'))
                     + QLatin1Char('\n') + fence);
            continue;
        }
        if (block.text() == horizontalRuleText()) {
            addBlock(QStringLiteral("---"));
            continue;
        }
        const int headingLevel = block.blockFormat().headingLevel();
        if (headingLevel > 0) {
            QString headingText = markdownInline(block, 0, true);
            headingText.replace(QStringLiteral("  \n"), QStringLiteral("<br>"));
            headingText.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
            addBlock(QString(headingLevel, QLatin1Char('#')) + QLatin1Char(' ')
                     + headingText);
            continue;
        }
        if (isTodoBlock(block)) {
            const bool checked = block.text().startsWith(QStringLiteral("☑"));
            const QString indent(todoLevel(block) * 4, QLatin1Char(' '));
            const QString marker = checked ? QStringLiteral("- [x] ") : QStringLiteral("- [ ] ");
            const QStringList contentLines = markdownInline(block, 2).split(QLatin1Char('\n'));
            for (int lineIndex = 0; lineIndex < contentLines.size(); ++lineIndex) {
                const QString prefix = lineIndex == 0
                    ? indent + marker
                    : indent + QString(marker.size(), QLatin1Char(' '));
                addListLine(prefix + escapeMarkdownBlockStart(contentLines.at(lineIndex)));
            }
            continue;
        }
        if (QTextList *list = block.textList()) {
            const int level = std::max(1, list->format().indent());
            const QString indent((level - 1) * 4, QLatin1Char(' '));
            const int style = list->format().style();
            QString marker = QStringLiteral("- ");
            if (style == QTextListFormat::ListDecimal
                || style == QTextListFormat::ListLowerAlpha
                || style == QTextListFormat::ListUpperAlpha
                || style == QTextListFormat::ListLowerRoman
                || style == QTextListFormat::ListUpperRoman) {
                int number = 1;
                for (int itemIndex = 0; itemIndex < list->count(); ++itemIndex) {
                    if (list->item(itemIndex) == block) {
                        number = itemIndex + 1;
                        break;
                    }
                }
                marker = QString::number(number) + QStringLiteral(". ");
            }
            const QStringList contentLines = markdownInline(block).split(QLatin1Char('\n'));
            for (int lineIndex = 0; lineIndex < contentLines.size(); ++lineIndex) {
                const QString prefix = lineIndex == 0
                    ? indent + marker
                    : indent + QString(marker.size(), QLatin1Char(' '));
                addListLine(prefix + escapeMarkdownBlockStart(contentLines.at(lineIndex)));
            }
            continue;
        }
        if (isQuoteBlock(block)) {
            const QString content = markdownInline(block);
            QStringList quoteLines = content.isEmpty()
                ? QStringList() : content.split(QLatin1Char('\n'));
            if (quoteLines.isEmpty())
                quoteLines.append(QString());
            for (QString &line : quoteLines)
                line = QStringLiteral("> ") + escapeMarkdownBlockStart(line);
            addQuoteLines(quoteLines);
            continue;
        }
        const QString content = markdownInline(block);
        if (!content.isEmpty()) {
            QStringList contentLines = content.split(QLatin1Char('\n'));
            for (QString &line : contentLines)
                line = escapeMarkdownBlockStart(line);
            addBlock(contentLines.join(QLatin1Char('\n')));
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QString NoteEditor::noteHtml() const
{
    return toHtml();
}

void NoteEditor::setChromeVisible(bool visible)
{
    m_chromeVisible = visible;
    if (visible) {
        m_reservedScrollbarWidth = 0;
        setViewportMargins(0, 0, 0, 0);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        return;
    }
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    updateChromeScrollbarMargin();
}

void NoteEditor::updateChromeScrollbarMargin()
{
    if (m_chromeVisible)
        return;
    QScrollBar *bar = verticalScrollBar();
    int reserve = 0;
    if (bar->isVisible() || bar->maximum() > 0) {
        reserve = bar->isVisible() ? bar->width() : bar->sizeHint().width();
        if (reserve <= 0)
            reserve = style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, bar);
    }
    if (reserve == m_reservedScrollbarWidth)
        return;
    m_reservedScrollbarWidth = reserve;
    setViewportMargins(0, 0, reserve, 0);
}

void NoteEditor::setEditing(bool editing)
{
    setReadOnly(!editing);
    if (!editing) {
        closeSlashMenu();
        closeFind(false);
    }
    viewport()->setCursor(editing ? Qt::IBeamCursor : Qt::ArrowCursor);
    if (editing)
        setFocus();
    else
        clearFocus();
}

void NoteEditor::setBaseFontPointSize(int pointSize)
{
    const qreal oldBase = m_baseFontPointSize;
    m_baseFontPointSize = std::clamp(pointSize, 10, 22);
    QFont font = Theme::editorFont(m_baseFontPointSize);
    font.setFamilies(bodyFontFamilies());
    document()->setDefaultFont(font);
    setFont(font);

    if (document()->isEmpty()) {
        // The first block still owns an absolute line height even before any
        // text is typed, so refresh it for the new base size. Keep this
        // non-undoable on a fresh note instead of adding a format-only undo step.
        const bool hadUndo = document()->availableUndoSteps() > 0;
        const bool previous = document()->isUndoRedoEnabled();
        if (!hadUndo)
            document()->setUndoRedoEnabled(false);
        {
            QSignalBlocker blocker(this);
            normalizeBlockLayout();
        }
        if (!hadUndo) {
            document()->setUndoRedoEnabled(previous);
            document()->clearUndoRedoStacks();
            document()->setModified(false);
        }
        return;
    }

    // Only text still using the old body size follows the new one; explicit
    // per-selection sizes chosen with the size menu must survive a reload or a
    // font change.
    const bool hadUndo = document()->availableUndoSteps() > 0;
    const bool previous = document()->isUndoRedoEnabled();
    if (!hadUndo)
        document()->setUndoRedoEnabled(false);
    {
        // Batch the per-character merge: the textChanged handler would
        // otherwise rescan every block after each character.
        const QSignalBlocker blocker(this);
        QTextCursor edit(document());
        edit.beginEditBlock();
        for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
            const QTextBlockFormat blockFormat = block.blockFormat();
            if (blockFormat.headingLevel() != 0) {
                applyParagraphFont(blockFormat.headingLevel(), block);
                continue;
            }
            if (hasVisibleBackground(blockFormat.background())
                || blockFormat.boolProperty(CodeBlockProperty)) {
                continue;
            }
            const int end = block.position() + block.length() - 1;
            for (int position = block.position(); position < end; ++position) {
                QTextCursor probe(document());
                probe.setPosition(position + 1);
                const qreal size = probe.charFormat().fontPointSize();
                if (size > 0 && !qFuzzyCompare(size, oldBase))
                    continue;
                QTextCursor cursor(document());
                cursor.setPosition(position);
                cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                QTextCharFormat format;
                format.setFontPointSize(m_baseFontPointSize);
                cursor.mergeCharFormat(format);
            }
        }
        normalizeBlockLayout();
        edit.endEditBlock();
    }
    if (!hadUndo) {
        document()->setUndoRedoEnabled(previous);
        document()->clearUndoRedoStacks();
        document()->setModified(false);
    }
    applyTodoVisibility();
    emit contentChanged();
}

void NoteEditor::setHeadingLevel(int level)
{
    const int clamped = std::clamp(level, 0, 3);
    QTextCursor cursor = textCursor();
    int end = cursor.selectionEnd();
    if (end > cursor.selectionStart() && document()->findBlock(end).position() == end)
        --end; // a selection ending at a paragraph start must not touch the next one
    QTextBlock block = document()->findBlock(cursor.selectionStart());
    const QTextBlock lastBlock = document()->findBlock(end);
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (; block.isValid(); block = block.next()) {
        QTextCursor blockCursor(block);
        QTextBlockFormat blockFormat = blockCursor.blockFormat();
        blockFormat.setHeadingLevel(clamped);
        applyLineHeight(blockFormat);
        blockCursor.setBlockFormat(blockFormat);
        applyParagraphFont(clamped, block);
        if (block == lastBlock)
            break;
    }
    normalizeBlockLayout();
    edit.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::applyParagraphFont(int level, const QTextBlock &block)
{
    QTextCharFormat format;
    switch (level) {
    case 1:
        format.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale1));
        format.setFontWeight(QFont::Bold);
        break;
    case 2:
        format.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale2));
        format.setFontWeight(QFont::Bold);
        break;
    case 3:
        format.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale3));
        format.setFontWeight(QFont::Bold);
        break;
    default:
        format.setFontPointSize(m_baseFontPointSize);
        format.setFontWeight(QFont::Normal);
        break;
    }
    QTextCursor blockCursor(block);
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection()) {
        blockCursor.mergeCharFormat(format);
        return;
    }
    // An empty paragraph has no character to format, so set the format that
    // the next typed character will use.
    mergeCurrentCharFormat(format);
}

void NoteEditor::refreshTablePalette()
{
    const QColor codeFill(0, 0, 0, 1);
    bool needsUpdate = false;
    for (QTextFrame *frame : document()->rootFrame()->childFrames()) {
        auto *table = qobject_cast<QTextTable *>(frame);
        if (!table)
            continue;
        const QTextTableFormat format = table->format().toTableFormat();
        if (format.borderBrush().color() != m_palette.separator)
            needsUpdate = true;
        for (int row = 0; row < table->rows() && !needsUpdate; ++row) {
            for (int column = 0; column < table->columns(); ++column) {
                const QTextTableCellFormat cellFormat =
                    table->cellAt(row, column).format().toTableCellFormat();
                if (!qFuzzyCompare(cellFormat.topPadding() + 1.0, 6.0)
                    || !qFuzzyCompare(cellFormat.leftPadding() + 1.0, 9.0)
                    || !qFuzzyCompare(cellFormat.topBorder() + 1.0, 2.0)
                    || cellFormat.topBorderBrush().color() != m_palette.separator) {
                    needsUpdate = true;
                    break;
                }
            }
        }
        if (needsUpdate)
            break;
    }
    if (!needsUpdate) {
        for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
            if (!isCodeBlockFormat(block.blockFormat()))
                continue;
            const QBrush background = block.blockFormat().background();
            if (background.style() == Qt::NoBrush || background.color() != codeFill) {
                needsUpdate = true;
                break;
            }
        }
    }
    if (!needsUpdate)
        return;

    const bool hadUndo = document()->availableUndoSteps() > 0;
    const bool undoEnabled = document()->isUndoRedoEnabled();
    if (!hadUndo)
        document()->setUndoRedoEnabled(false);
    {
        const QSignalBlocker blocker(this);
        for (QTextFrame *frame : document()->rootFrame()->childFrames()) {
            auto *table = qobject_cast<QTextTable *>(frame);
            if (!table)
                continue;
            QTextTableFormat format = table->format().toTableFormat();
            if (format.borderBrush().color() != m_palette.separator || !format.borderCollapse()) {
                format.setBorderBrush(m_palette.separator);
                format.setBorderCollapse(true);
                table->setFormat(format);
            }
            for (int row = 0; row < table->rows(); ++row) {
                for (int column = 0; column < table->columns(); ++column) {
                    QTextTableCellFormat cellFormat =
                        table->cellAt(row, column).format().toTableCellFormat();
                    applyTableCellFormat(cellFormat, m_palette.separator);
                    table->cellAt(row, column).setFormat(cellFormat);
                }
            }
        }
        for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
            if (!isCodeBlockFormat(block.blockFormat()))
                continue;
            QTextBlockFormat blockFormat = block.blockFormat();
            if (blockFormat.background().color() == codeFill
                && blockFormat.background().style() != Qt::NoBrush) {
                continue;
            }
            blockFormat.setBackground(codeFill);
            QTextCursor cursor(block);
            cursor.setBlockFormat(blockFormat);
        }
    }
    if (!hadUndo) {
        document()->setUndoRedoEnabled(undoEnabled);
        document()->clearUndoRedoStacks();
        document()->setModified(false);
    }
}

void NoteEditor::setTextAlignment(Qt::Alignment alignment)
{
    QTextCursor cursor = textCursor();
    int end = cursor.selectionEnd();
    if (end > cursor.selectionStart() && document()->findBlock(end).position() == end)
        --end; // a selection ending at a paragraph start must not touch the next one
    QTextBlock block = document()->findBlock(cursor.selectionStart());
    const QTextBlock lastBlock = document()->findBlock(end);

    QTextCursor edit(document());
    edit.beginEditBlock();
    for (; block.isValid(); block = block.next()) {
        QTextCursor blockCursor(block);
        QTextBlockFormat format = blockCursor.blockFormat();
        format.setAlignment(alignment & HorizontalAlignmentMask);
        applyLineHeight(format);
        blockCursor.setBlockFormat(format);
        if (block == lastBlock)
            break;
    }
    edit.endEditBlock();
    emit formatStateChanged();
}

Qt::Alignment NoteEditor::textAlignment() const
{
    return textCursor().blockFormat().alignment() & HorizontalAlignmentMask;
}

void NoteEditor::insertTable(int rows, int columns)
{
    const int rowCount = std::clamp(rows, 1, 20);
    const int columnCount = std::clamp(columns, 1, 12);
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    if (cursor.hasSelection())
        cursor.removeSelectedText();
    if (!cursor.block().text().isEmpty()) {
        // Keep an existing paragraph intact: the table starts below it instead
        // of splitting the sentence around a block frame.
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
    }

    QTextTableFormat format;
    format.setBorder(1);
    format.setBorderBrush(m_palette.separator);
    format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    format.setBorderCollapse(true);
    format.setCellPadding(0);
    format.setCellSpacing(0);
    format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    format.setHeaderRowCount(1);
    QTextTable *table = cursor.insertTable(rowCount, columnCount, format);
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);
    cursor = table->cellAt(0, 0).firstCursorPosition();
    setTextCursor(cursor);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::addTableRowAfter()
{
    QTextTable *table = textCursor().currentTable();
    if (!table)
        return;
    const int row = table->cellAt(textCursor()).row();
    QTextCursor edit(document());
    edit.beginEditBlock();
    table->insertRows(row + 1, 1);
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);
    normalizeBlockLayout();
    edit.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::addTableColumnAfter()
{
    QTextTable *table = textCursor().currentTable();
    if (!table)
        return;
    const int column = table->cellAt(textCursor()).column();
    QTextCursor edit(document());
    edit.beginEditBlock();
    table->insertColumns(column + 1, 1);
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);
    normalizeBlockLayout();
    edit.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::toggleTableHeaderRow()
{
    QTextTable *table = textCursor().currentTable();
    if (!table)
        return;
    QTextTableFormat tableFormat = table->format().toTableFormat();
    const bool enable = tableFormat.headerRowCount() == 0;
    tableFormat.setHeaderRowCount(enable ? 1 : 0);
    table->setFormat(tableFormat);
    emit formatStateChanged();
}

void NoteEditor::deleteTableRow()
{
    QTextTable *table = textCursor().currentTable();
    if (!table || table->rows() <= 1)
        return;
    const int row = table->cellAt(textCursor()).row();
    table->removeRows(row, 1);
    setTextCursor(table->cellAt(std::min(row, table->rows() - 1), 0).firstCursorPosition());
    emit formatStateChanged();
}

void NoteEditor::deleteTableColumn()
{
    QTextTable *table = textCursor().currentTable();
    if (!table || table->columns() <= 1)
        return;
    const int column = table->cellAt(textCursor()).column();
    table->removeColumns(column, 1);
    setTextCursor(table->cellAt(0, std::min(column, table->columns() - 1)).firstCursorPosition());
    emit formatStateChanged();
}

void NoteEditor::deleteTable()
{
    QTextTable *table = textCursor().currentTable();
    if (!table)
        return;
    QTextCursor edit(document());
    edit.beginEditBlock();
    edit.setPosition(table->firstPosition());
    edit.setPosition(std::min(table->lastPosition() + 1, document()->characterCount() - 1),
                     QTextCursor::KeepAnchor);
    edit.removeSelectedText();
    edit.endEditBlock();
    setTextCursor(edit);
    normalizeEmptyDocument();
    emit formatStateChanged();
}

bool NoteEditor::inTable() const
{
    return textCursor().currentTable() != nullptr;
}

void NoteEditor::toggleBold()
{
    QTextCharFormat format;
    format.setFontWeight(bold() ? QFont::Normal : QFont::Bold);
    mergeCurrentCharFormat(format);
    emit formatStateChanged();
}

void NoteEditor::toggleItalic()
{
    QTextCharFormat format;
    format.setFontItalic(!italic());
    mergeCurrentCharFormat(format);
    emit formatStateChanged();
}

void NoteEditor::toggleUnderline()
{
    QTextCharFormat format;
    format.setFontUnderline(!underline());
    mergeCurrentCharFormat(format);
    emit formatStateChanged();
}

void NoteEditor::toggleStrike()
{
    QTextCharFormat format;
    format.setFontStrikeOut(!strike());
    mergeCurrentCharFormat(format);
    emit formatStateChanged();
}

void NoteEditor::toggleList(int style)
{
    QTextCursor cursor = textCursor();
    QTextBlock block = cursor.block();
    QTextCursor edit(document());
    edit.beginEditBlock();
    QTextList *current = cursor.currentList();
    if (current) {
        const bool sameStyle = current->format().style() == style;
        current->remove(block);
        QTextBlockFormat blockFormat = cursor.blockFormat();
        blockFormat.setIndent(0);
        applyLineHeight(blockFormat);
        cursor.setBlockFormat(blockFormat);
        if (sameStyle) {
            normalizeBlockLayout();
            edit.endEditBlock();
            emit formatStateChanged();
            return;
        }
    }
    QTextBlockFormat lineFormat = cursor.blockFormat();
    if (applyLineHeight(lineFormat))
        cursor.setBlockFormat(lineFormat);
    QTextListFormat listFormat;
    listFormat.setStyle(static_cast<QTextListFormat::Style>(style));
    listFormat.setIndent(1);
    cursor.createList(listFormat);
    normalizeBlockLayout();
    edit.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::toggleBulletList()
{
    toggleList(QTextListFormat::ListDisc);
}

void NoteEditor::toggleNumberList()
{
    toggleList(QTextListFormat::ListDecimal);
}

bool NoteEditor::isTodoBlock(const QTextBlock &block) const
{
    const QString text = block.text();
    return text.startsWith(QStringLiteral("☐ ")) || text.startsWith(QStringLiteral("☑ "));
}

int NoteEditor::todoLevel(const QTextBlock &block) const
{
    if (!block.isValid())
        return 0;
    // Legacy margins are pure multiples of the step; the gutter shifts new
    // content by half a step, and qRound maps both encodings to the same level.
    const qreal margin = block.blockFormat().leftMargin();
    return std::clamp(qRound((margin - TodoGutter) / TodoIndentStep), 0, MaxTodoLevel);
}

bool NoteEditor::hasTodoChildren(const QTextBlock &block) const
{
    const QTextBlock next = block.next();
    return next.isValid() && todoLevel(next) > todoLevel(block);
}

bool NoteEditor::isTodoCollapsed(const QTextBlock &block) const
{
    return block.isValid() && block.blockFormat().boolProperty(TodoCollapsedProperty);
}

void NoteEditor::setTodoCollapsed(const QTextBlock &block, bool collapsed)
{
    if (!block.isValid())
        return;
    QTextCursor cursor(block);
    QTextBlockFormat format = cursor.blockFormat();
    // A folded parent renders its triangle in the gutter, so it must own one.
    if (format.leftMargin() < TodoGutter)
        format.setLeftMargin(TodoGutter);
    format.setProperty(TodoCollapsedProperty, collapsed);
    applyLineHeight(format);
    cursor.setBlockFormat(format);
}

void NoteEditor::shiftListLevel(const QTextBlock &block, int delta)
{
    if (!block.isValid() || delta == 0 || !block.textList())
        return;
    struct ListShift
    {
        QTextBlock block;
        QTextListFormat::Style style;
        int indent = 0;
    };
    QList<ListShift> shifts;
    const int baseLevel = block.textList()->format().indent();
    for (QTextBlock current = block; current.isValid(); current = current.next()) {
        if (current != block && !blocksShareContainer(block, current))
            break;
        QTextList *list = current.textList();
        if (!list)
            break;
        const int level = list->format().indent();
        if (current != block && level <= baseLevel)
            break; // the subtree ends at the next item that is not deeper
        const int target = level + delta;
        if (target < 1 || target > MaxListIndent)
            return;
        shifts.append({current, list->format().style(), target});
    }
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (const ListShift &shift : shifts) {
        if (QTextList *list = shift.block.textList())
            list->remove(shift.block);
        QTextCursor cursor(shift.block);
        QTextBlockFormat format = cursor.blockFormat();
        if (format.indent() != 0) {
            // QTextList::remove() writes the old list indent back into the block.
            format.setIndent(0);
            cursor.setBlockFormat(format);
        }
    }
    for (const ListShift &shift : shifts) {
        QTextList *target = nullptr;
        for (QTextBlock previous = shift.block.previous(); previous.isValid();
             previous = previous.previous()) {
            if (!blocksShareContainer(shift.block, previous))
                break;
            QTextList *list = previous.textList();
            if (!list)
                break;
            const int level = list->format().indent();
            if (level < shift.indent)
                break;
            if (level == shift.indent) {
                if (list->format().style() == shift.style)
                    target = list;
                break;
            }
        }
        if (target) {
            target->add(shift.block);
        } else {
            QTextListFormat format;
            format.setStyle(shift.style);
            format.setIndent(shift.indent);
            QTextCursor cursor(shift.block);
            cursor.createList(format);
        }
    }
    normalizeBlockLayout();
    edit.endEditBlock();
}

void NoteEditor::shiftTodoLevel(const QTextBlock &block, int delta)
{
    if (!block.isValid() || delta == 0)
        return;
    const int baseLevel = todoLevel(block);
    QTextCursor cursor(block);
    cursor.beginEditBlock(); // one undo step for the item and its subtree
    for (QTextBlock current = block; current.isValid(); current = current.next()) {
        const int level = todoLevel(current);
        if (current != block && level <= baseLevel)
            break; // the subtree ends at the next item that is not deeper
        QTextCursor blockCursor(current);
        QTextBlockFormat format = blockCursor.blockFormat();
        format.setLeftMargin(TodoGutter
                             + std::clamp(level + delta, 0, MaxTodoLevel) * TodoIndentStep);
        applyLineHeight(format);
        blockCursor.setBlockFormat(format);
    }
    applyTodoVisibility();
    cursor.endEditBlock();
}

void NoteEditor::applyTodoVisibility()
{
    if (m_applyingTodoVisibility)
        return; // markContentsDirty may report back as a document change
    m_applyingTodoVisibility = true;
    QList<int> collapsedLevels;
    bool visibilityChanged = false;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        // A parent needs the gutter so its fold triangle has room; notes
        // written before folding existed start at margin 0.
        if (isTodoBlock(block) && hasTodoChildren(block)
            && block.blockFormat().leftMargin() < TodoGutter) {
            QTextCursor blockCursor(block);
            QTextBlockFormat format = blockCursor.blockFormat();
            format.setLeftMargin(TodoGutter);
            applyLineHeight(format);
            blockCursor.setBlockFormat(format);
        }
        const int level = todoLevel(block);
        while (!collapsedLevels.isEmpty() && level <= collapsedLevels.last())
            collapsedLevels.removeLast();
        const bool hidden = !collapsedLevels.isEmpty();
        if (block.isVisible() == hidden) {
            block.setVisible(!hidden);
            visibilityChanged = true;
        }
        if (isTodoBlock(block) && isTodoCollapsed(block) && hasTodoChildren(block))
            collapsedLevels.append(level);
    }

    // A caret inside a subtree that just got hidden would keep editing text
    // the user cannot see, so it moves up to the nearest visible block.
    const QTextBlock cursorBlock = textCursor().block();
    if (!cursorBlock.isVisible()) {
        QTextBlock visible = cursorBlock.previous();
        while (visible.isValid() && !visible.isVisible())
            visible = visible.previous();
        if (visible.isValid()) {
            QTextCursor rescued(visible);
            rescued.movePosition(QTextCursor::EndOfBlock);
            setTextCursor(rescued);
        }
    }

    if (visibilityChanged) {
        // Hiding a block does not invalidate the cached document size on its
        // own, so the layout has to be told that the whole document changed.
        document()->markContentsDirty(0, document()->characterCount());
        normalizeBlockLayout();
        viewport()->update();
    }
    m_applyingTodoVisibility = false;
}

void NoteEditor::moveAcrossHiddenBlocks(bool forward)
{
    QTextCursor cursor = textCursor();
    const QTextBlock hiddenBlock = cursor.block();
    if (!hiddenBlock.isValid() || hiddenBlock.isVisible())
        return;

    int position = -1;
    if (forward) {
        QTextBlock target = hiddenBlock;
        while (target.isValid() && !target.isVisible())
            target = target.next();
        if (!target.isValid())
            return;
        position = target.position();
    } else {
        QTextBlock target = hiddenBlock.previous();
        while (target.isValid() && !target.isVisible())
            target = target.previous();
        if (!target.isValid())
            return;
        position = target.position() + target.length() - 1;
    }

    if (cursor.hasSelection()) {
        const int anchor = cursor.anchor();
        cursor.setPosition(anchor);
        cursor.setPosition(position, QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(position);
    }
    setTextCursor(cursor);
}

QRect NoteEditor::todoToggleRect(const QTextBlock &block) const
{
    const QRect rect = cursorRect(QTextCursor(block));
    const QPoint center(rect.left() - TodoGutter / 2, rect.top() + rect.height() / 2);
    return QRect(center.x() - TodoToggleHit / 2, center.y() - TodoToggleHit / 2,
                 TodoToggleHit, TodoToggleHit);
}

QStringList NoteEditor::collapsedTodoIndexes() const
{
    QStringList indexes;
    int ordinal = 0;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!isTodoBlock(block)) {
            continue;
        }
        if (isTodoCollapsed(block) && hasTodoChildren(block))
            indexes.append(QString::number(ordinal));
        ++ordinal;
    }
    return indexes;
}

void NoteEditor::applyCollapsedTodos(const QStringList &indexes)
{
    QList<int> wanted;
    for (const QString &index : indexes) {
        bool ok = false;
        const int value = index.toInt(&ok);
        if (ok && value >= 0)
            wanted.append(value);
    }

    // Restoring state read from disk is not an edit, so it must not add undo
    // steps or mark the document as modified.
    const bool previous = document()->isUndoRedoEnabled();
    document()->setUndoRedoEnabled(false);
    int ordinal = 0;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!isTodoBlock(block)) {
            continue;
        }
        if (wanted.contains(ordinal) && hasTodoChildren(block))
            setTodoCollapsed(block, true);
        ++ordinal;
    }
    applyTodoVisibility();
    document()->setUndoRedoEnabled(previous);
    document()->clearUndoRedoStacks();
    document()->setModified(false);
}

void NoteEditor::toggleTodo()
{
    QTextBlock block = textCursor().block();
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    QTextBlockFormat format = cursor.blockFormat();
    if (isTodoBlock(block)) {
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        if (!block.text().isEmpty() && block.text().at(0) == QLatin1Char(' '))
            cursor.deleteChar();
        QTextCharFormat reset;
        reset.setFontStrikeOut(false);
        reset.setForeground(m_palette.ink);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(reset);
        format.setProperty(TodoCollapsedProperty, false);
    } else {
        cursor.movePosition(QTextCursor::StartOfBlock);
        QTextCharFormat glyph;
        glyph.setForeground(QColor(0, 0, 0, 0));
        cursor.insertText(QStringLiteral("☐"), glyph);
        QTextCharFormat base;
        base.setForeground(m_palette.ink);
        cursor.insertText(QStringLiteral(" "), base);
        // The gutter leaves room for the fold triangle.
        format.setLeftMargin(std::max<qreal>(format.leftMargin(), TodoGutter));
    }
    applyLineHeight(format);
    cursor.setBlockFormat(format);
    normalizeBlockLayout();
    cursor.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::toggleTodoAtBlock(const QTextBlock &block)
{
    const bool nowChecked = block.text().startsWith(QStringLiteral("☐ "));
    QTextCursor cursor(block);
    cursor.beginEditBlock();
    cursor.movePosition(QTextCursor::StartOfBlock);
    cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    // Replace the box glyph only. Inserting "☑ " over a one-character
    // selection would leave the original space behind on every toggle.
    QTextCharFormat glyph;
    glyph.setForeground(QColor(0, 0, 0, 0));
    cursor.insertText(nowChecked ? QStringLiteral("☑") : QStringLiteral("☐"), glyph);

    QTextCursor textCursor(block);
    textCursor.movePosition(QTextCursor::StartOfBlock);
    textCursor.movePosition(QTextCursor::NextCharacter);
    textCursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    QTextCharFormat format;
    format.setFontStrikeOut(false);
    format.setForeground(m_palette.ink);
    textCursor.mergeCharFormat(format);
    cursor.endEditBlock();
}

void NoteEditor::toggleInlineCode()
{
    if (isReadOnly())
        return;
    QTextCursor cursor = textCursor();
    const bool hadSelection = cursor.hasSelection();
    const int selectionStart = cursor.selectionStart();
    const int selectionEnd = cursor.selectionEnd();
    bool code = isCodeCharFormat(currentCharFormat());
    int runStart = selectionStart;
    int runEnd = selectionEnd;
    if (hadSelection) {
        // Toggle off only when the whole selection is inline code; a mixed
        // selection first becomes code, then the next press removes it all.
        code = true;
        QTextCursor probe(document());
        for (int position = selectionStart; position < selectionEnd; ++position) {
            probe.setPosition(position + 1);
            if (!isCodeCharFormat(probe.charFormat())) {
                code = false;
                break;
            }
        }
    } else {
        // With a collapsed caret, toggling inside or at the edge of an inline
        // code span restores that whole span to ordinary text instead of only
        // changing the typing format.
        const QTextBlock block = cursor.block();
        const int blockStart = block.position();
        const int blockEnd = blockStart + block.text().size();
        const int position = cursor.position();
        auto charIsCode = [this, blockStart, blockEnd](int charPosition) {
            if (charPosition < blockStart || charPosition >= blockEnd)
                return false;
            QTextCursor probe(document());
            probe.setPosition(charPosition + 1);
            return isCodeCharFormat(probe.charFormat());
        };
        runStart = position;
        runEnd = position;
        while (runStart > blockStart && charIsCode(runStart - 1))
            --runStart;
        while (runEnd < blockEnd && charIsCode(runEnd))
            ++runEnd;
        if (runStart < runEnd)
            code = true;
    }

    QTextCharFormat plain;
    plain.setFontFamilies(bodyFontFamilies());
    plain.setFontPointSize(m_baseFontPointSize);
    plain.setFontFixedPitch(false);
    plain.setBackground(Qt::transparent);
    plain.setAnchor(false);
    plain.setAnchorHref(QString());
    plain.setFontUnderline(false);
    plain.setForeground(m_palette.ink);

    QTextCharFormat codeFormat;
    codeFormat.setFontFamilies(Theme::codeFontFamilies());
    codeFormat.setFontPointSize(m_baseFontPointSize);
    codeFormat.setFontFixedPitch(true);
    // Inline code is plain text inside a code pill, not a hyperlink.
    codeFormat.setAnchor(false);
    codeFormat.setAnchorHref(QString());
    codeFormat.setFontUnderline(false);
    codeFormat.setForeground(m_palette.ink);
    // Alpha 1 is a persistence marker for HTML round trips; the visible
    // pill is painted by paintEvent.
    codeFormat.setBackground(QColor(0, 0, 0, 1));

    QTextCursor edit(document());
    edit.beginEditBlock();

    auto removeAutoSeparators = [this](QList<int> positions, int &start, int &end) {
        std::sort(positions.begin(), positions.end(), std::greater<int>());
        positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
        for (int position : positions) {
            QTextCursor remove(document());
            remove.setPosition(position);
            remove.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            remove.removeSelectedText();
            if (position < start)
                --start;
            if (position < end)
                --end;
        }
    };

    if (hadSelection && code) {
        int start = selectionStart;
        int end = selectionEnd;
        QList<int> separators;
        if (isAutoInlineCodeSeparatorAt(start - 1))
            separators.append(start - 1);
        if (isAutoInlineCodeSeparatorAt(end))
            separators.append(end);
        removeAutoSeparators(separators, start, end);
        QTextCursor range(document());
        range.setPosition(start);
        range.setPosition(end, QTextCursor::KeepAnchor);
        range.mergeCharFormat(plain);
        setTextCursor(range);
        normalizeInlineCodeSpaces();
    } else if (hadSelection) {
        QTextCursor range(document());
        range.setPosition(selectionStart);
        range.setPosition(selectionEnd, QTextCursor::KeepAnchor);
        range.mergeCharFormat(codeFormat);
        setTextCursor(range);
        normalizeInlineCodeSpaces();
    } else if (runStart < runEnd) {
        int start = runStart;
        int end = runEnd;
        int newCursor = cursor.position();
        QList<int> separators;
        if (isAutoInlineCodeSeparatorAt(start - 1))
            separators.append(start - 1);
        if (isAutoInlineCodeSeparatorAt(end))
            separators.append(end);
        removeAutoSeparators(separators, start, end);
        for (int position : separators) {
            if (position < newCursor)
                --newCursor;
        }
        QTextCursor range(document());
        range.setPosition(start);
        range.setPosition(end, QTextCursor::KeepAnchor);
        range.mergeCharFormat(plain);
        QTextCursor restored(document());
        restored.setPosition(std::clamp(newCursor, 0, document()->characterCount() - 1));
        setTextCursor(restored);
        normalizeInlineCodeSpaces();
    } else {
        mergeCurrentCharFormat(code ? plain : codeFormat);
    }
    emit formatStateChanged();
    edit.endEditBlock();
}

void NoteEditor::toggleCodeBlock()
{
    const bool enable = !inCodeBlock();
    m_codeBlockMode = enable;
    applyCodeBlockFormat();
    // A toolbar-applied code block styles the current paragraph only. Do not
    // let every following Enter inherit the grey code-block background; use
    // the Markdown ``` fence when a multi-line block is intended.
    m_codeBlockMode = false;
}
void NoteEditor::applyCodeBlockFormat()
{
    QTextCursor cursor = textCursor();
    QTextCursor edit(document());
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = cursor.blockFormat();
    if (m_codeBlockMode) {
        blockFormat.setProperty(CodeBlockProperty, true);
        blockFormat.setBackground(QColor(0, 0, 0, 1));
        blockFormat.setLeftMargin(CodeBlockLeftInset);
        blockFormat.setRightMargin(0);
    } else {
        blockFormat.clearProperty(CodeBlockProperty);
        blockFormat.setBackground(Qt::transparent);
        blockFormat.setLeftMargin(0);
        blockFormat.setRightMargin(0);
        blockFormat.setTopMargin(0);
        blockFormat.setBottomMargin(0);
    }
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);

    QTextCharFormat charFormat;
    if (m_codeBlockMode) {
        charFormat.setFontFamilies(Theme::codeFontFamilies());
        charFormat.setFontPointSize(CodeBlockPointSize);
        charFormat.setFontFixedPitch(true);
        charFormat.setForeground(m_palette.ink);
    } else {
        charFormat.setFontFamilies(bodyFontFamilies());
        charFormat.setFontPointSize(m_baseFontPointSize);
        charFormat.setFontFixedPitch(false);
        charFormat.setForeground(m_palette.ink);
    }
    QTextCursor blockCursor(cursor.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection())
        blockCursor.mergeCharFormat(charFormat);
    else
        mergeCurrentCharFormat(charFormat); // empty paragraph: format the next typed character
    normalizeBlockLayout();
    edit.endEditBlock();
    emit formatStateChanged();
}

bool NoteEditor::isQuoteBlock(const QTextBlock &block) const
{
    const QTextBlockFormat format = block.blockFormat();
    return qFuzzyCompare(format.leftMargin(), QuoteLeftMargin)
        && !hasVisibleBackground(format.background());
}

bool NoteEditor::inQuote() const
{
    return isQuoteBlock(textCursor().block());
}

bool NoteEditor::isSlashMenuVisible() const
{
    return m_slashMenu && m_slashMenu->isVisible();
}

bool NoteEditor::showsPlaceholder() const
{
    if (!document()->isEmpty())
        return false;
    const QTextBlock block = document()->firstBlock();
    if (!block.isValid())
        return false;
    const QTextBlockFormat format = block.blockFormat();
    return !block.textList() && format.headingLevel() == 0 && !isQuoteBlock(block)
        && !hasVisibleBackground(format.background());
}

int NoteEditor::slashMenuRowCount() const
{
    return m_slashMatches.size();
}

void NoteEditor::normalizeEmptyDocument()
{
    if (!document()->isEmpty())
        return;
    const QTextBlock block = document()->firstBlock();
    if (!block.isValid() || block.textList())
        return;
    const QTextBlockFormat format = block.blockFormat();
    // A list, quote, code block or heading is intentional and stays as it is.
    if (format.headingLevel() != 0 || isQuoteBlock(block) || hasVisibleBackground(format.background()))
        return;
    if (format.leftMargin() == 0 && format.rightMargin() == 0 && format.indent() == 0
        && format.topMargin() == 0 && format.bottomMargin() == 0)
        return;
    QTextCursor cursor(block);
    QTextBlockFormat clean;
    applyLineHeight(clean);
    cursor.setBlockFormat(clean);
}

void NoteEditor::applyQuoteFormat(bool on)
{
    QTextCursor cursor = textCursor();
    QTextCursor edit(document());
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = cursor.blockFormat();
    blockFormat.setLeftMargin(on ? QuoteLeftMargin : 0);
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);

    QTextCharFormat charFormat;
    charFormat.setForeground(m_palette.ink);
    QTextCursor blockCursor(cursor.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection())
        blockCursor.mergeCharFormat(charFormat);
    else
        mergeCurrentCharFormat(charFormat);
    normalizeBlockLayout();
    edit.endEditBlock();
}

void NoteEditor::toggleQuote()
{
    applyQuoteFormat(!inQuote());
    emit formatStateChanged();
}

void NoteEditor::convertBlockToBody()
{
    QTextCursor cursor = textCursor();
    QTextCursor edit(document());
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = cursor.blockFormat();
    blockFormat.setHeadingLevel(0);
    blockFormat.setLeftMargin(0);
    blockFormat.setRightMargin(0);
    blockFormat.setTopMargin(0);
    blockFormat.setBottomMargin(0);
    blockFormat.setBackground(Qt::transparent);
    blockFormat.clearProperty(CodeBlockProperty);
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);
    m_codeBlockMode = false;

    QTextCharFormat charFormat;
    charFormat.setFontFamilies(bodyFontFamilies());
    charFormat.setFontPointSize(m_baseFontPointSize);
    charFormat.setFontWeight(QFont::Normal);
    charFormat.setFontFixedPitch(false);
    charFormat.setForeground(m_palette.ink);
    QTextCursor blockCursor(cursor.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection())
        blockCursor.mergeCharFormat(charFormat);
    else
        mergeCurrentCharFormat(charFormat);
    normalizeBlockLayout();
    edit.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::showHighlightMenu()
{
    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 8px; padding: 5px; }"
        "QMenu::item { padding: 6px 18px 6px 10px; border-radius: 5px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"));
    for (const auto &entry : Theme::highlightColors()) {
        QAction *action = menu.addAction(entry.first);
        const QColor color = entry.second;
        connect(action, &QAction::triggered, this, [this, color] { setHighlight(color); });
    }
    menu.exec(mapToGlobal(cursorRect().bottomLeft()));
}

void NoteEditor::ensureSlashMenu()
{
    if (m_slashMenu)
        return;
    // A child of the viewport: slash mode can neither take focus nor grab
    // input, so the editor keeps receiving the characters that filter the
    // list. Manual mode focuses the palette's own search field.
    m_slashMenu = new SlashMenu(viewport());
    connect(m_slashMenu, &SlashMenu::activated, this, &NoteEditor::applySlashCommand);
    connect(m_slashMenu, &SlashMenu::searchChanged, this, [this](const QString &query) {
        if (!m_slashManual)
            return;
        rebuildSlashMatches(query);
    });
    connect(m_slashMenu, &SlashMenu::dismissed, this, [this] {
        closeSlashMenu();
        setFocus();
    });
    connect(m_slashMenu, &SlashMenu::focusLost, this, &NoteEditor::closeSlashMenu);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        if (m_slashStart >= 0 || m_slashManual)
            repositionSlashMenu();
    });
}

void NoteEditor::openSlashMenu()
{
    ensureSlashMenu();
    m_slashManual = false;
    m_slashMenu->setSearchVisible(false);
    rebuildSlashMatches(QString());
    repositionSlashMenu();
}

void NoteEditor::openInsertMenu()
{
    if (isReadOnly())
        return;
    if (m_slashStart >= 0 && m_slashMenu && document()->findBlock(m_slashStart) == textCursor().block()) {
        // Ctrl+/ can be pressed while a typed slash command is still open;
        // remove the typed command instead of leaving it in the document.
        QTextCursor cursor = textCursor();
        cursor.setPosition(m_slashStart);
        cursor.setPosition(textCursor().position(), QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        setTextCursor(cursor);
    }
    ensureSlashMenu();
    m_slashStart = -1;
    m_slashManual = true;
    m_slashMenu->setSearchVisible(true);
    m_slashMenu->clearSearch();
    rebuildSlashMatches(QString());
    repositionSlashMenu();
    m_slashMenu->focusSearch();
    // Opening from the "more" menu returns focus to the editor after the menu
    // closes; retry once the event loop has settled.
    QTimer::singleShot(0, this, [this] {
        if (m_slashManual && m_slashMenu && !m_slashMenu->searchHasFocus())
            m_slashMenu->focusSearch();
    });
}

void NoteEditor::repositionSlashMenu()
{
    if (!m_slashMenu)
        return;
    const QRect rect = cursorRect();
    int x = rect.left();
    if (x + m_slashMenu->width() > viewport()->width())
        x = viewport()->width() - m_slashMenu->width();
    int y = rect.bottom() + 4;
    if (y + m_slashMenu->height() > viewport()->height())
        y = rect.top() - m_slashMenu->height() - 4;
    m_slashMenu->showAt(QPoint(qMax(0, x), qMax(0, y)));
}

void NoteEditor::updateSlashFilter()
{
    if (m_slashManual || m_slashStart < 0 || !m_slashMenu)
        return;
    const QTextCursor cursor = textCursor();
    if (cursor.position() <= m_slashStart || cursor.hasSelection()
        || cursor.block() != document()->findBlock(m_slashStart)) {
        closeSlashMenu();
        return;
    }
    QTextCursor range = cursor;
    range.setPosition(m_slashStart);
    range.setPosition(cursor.position(), QTextCursor::KeepAnchor);
    const QString typed = range.selectedText();
    if (!typed.startsWith(QLatin1Char('/'))) {
        closeSlashMenu();
        return;
    }
    const QString filter = typed.mid(1);
    if (filter.length() > MaxSlashFilterLength || filter.contains(QLatin1Char(' '))
        || filter.contains(QLatin1Char('\n'))) {
        closeSlashMenu();
        return;
    }

    rebuildSlashMatches(filter);
}

void NoteEditor::rebuildSlashMatches(const QString &filter)
{
    const QList<SlashCommand> &commands = slashCommands();
    QList<int> exact;
    QList<int> prefix;
    QList<int> partial;
    for (int i = 0; i < commands.size(); ++i) {
        const SlashCommand &command = commands.at(i);
        if (filter.isEmpty())
            partial.append(i);
        else if (!command.hint.isEmpty() && command.hint == filter)
            exact.append(i); // "/1" must not also match the ordered list
        else if (command.title.startsWith(filter, Qt::CaseInsensitive))
            prefix.append(i); // "代码" must not also match 行内代码
        else if (command.title.contains(filter, Qt::CaseInsensitive)
                 || command.keywords.contains(filter, Qt::CaseInsensitive))
            partial.append(i);
    }
    if (!exact.isEmpty())
        m_slashMatches = exact;
    else if (!prefix.isEmpty())
        m_slashMatches = prefix;
    else
        m_slashMatches = partial;
    if (m_slashMatches.isEmpty() && !m_slashManual) {
        closeSlashMenu();
        return;
    }

    QStringList titles;
    QStringList hints;
    for (int index : m_slashMatches) {
        const SlashCommand &command = commands.at(index);
        titles.append(command.title);
        hints.append(command.hint.isEmpty() ? QString() : QStringLiteral("/") + command.hint);
    }
    m_slashMenu->setItems(titles, hints);
    repositionSlashMenu();
}

void NoteEditor::closeSlashMenu()
{
    m_slashStart = -1;
    m_slashManual = false;
    m_slashMatches.clear();
    if (m_slashMenu) {
        m_slashMenu->setSearchVisible(false);
        m_slashMenu->clearSearch();
        if (m_slashMenu->isVisible())
            m_slashMenu->hide();
    }
}

bool NoteEditor::handleSlashKey(QKeyEvent *event)
{
    // Gate on the pending command rather than on visibility: the palette keys
    // must keep working even when the widget is not laid out yet.
    if ((m_slashStart < 0 && !m_slashManual) || !m_slashMenu)
        return false;
    switch (event->key()) {
    case Qt::Key_Up:
        m_slashMenu->moveSelection(-1);
        return true;
    case Qt::Key_Down:
        m_slashMenu->moveSelection(1);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        m_slashMenu->activateCurrent();
        return true;
    case Qt::Key_Escape:
        closeSlashMenu();
        return true;
    default:
        return false; // let the character through, then refresh the filter
    }
}

void NoteEditor::applySlashCommand(int row)
{
    if (isReadOnly()) {
        closeSlashMenu();
        return;
    }
    if ((m_slashStart < 0 && !m_slashManual) || row < 0 || row >= m_slashMatches.size())
        return;
    const SlashAction action = slashCommands().at(m_slashMatches.at(row)).action;
    const bool manual = m_slashManual;
    const int start = m_slashStart;
    closeSlashMenu();

    // Commands that open a dialog run after the edit block so that a nested
    // event loop cannot fold unrelated edits into this undo step.
    const bool opensDialog = action == SlashAction::Link || action == SlashAction::Image
        || action == SlashAction::Highlight;

    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    if (!manual) {
        cursor.setPosition(start);
        cursor.setPosition(textCursor().position(), QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        setTextCursor(cursor);
    }
    if (!opensDialog) {
        switch (action) {
        case SlashAction::Heading1: setHeadingLevel(1); break;
        case SlashAction::Heading2: setHeadingLevel(2); break;
        case SlashAction::Heading3: setHeadingLevel(3); break;
        case SlashAction::Body: setHeadingLevel(0); break;
        case SlashAction::BulletList: toggleBulletList(); break;
        case SlashAction::NumberList: toggleNumberList(); break;
        case SlashAction::Todo: toggleTodo(); break;
        case SlashAction::CodeBlock: toggleCodeBlock(); break;
        case SlashAction::InlineCode: toggleInlineCode(); break;
        case SlashAction::Quote: toggleQuote(); break;
        case SlashAction::HorizontalRule: insertHorizontalRule(); break;
        case SlashAction::ClearFormat: clearFormatting(); break;
        case SlashAction::Table: insertTable(3, 3); break;
        default: break;
        }
    }
    cursor.endEditBlock();

    switch (action) {
    case SlashAction::Link: insertLink(); break;
    case SlashAction::Image: emit imageInsertRequested(); break;
    case SlashAction::Highlight: showHighlightMenu(); break;
    default: break;
    }
    if (manual)
        setFocus();
    emit formatStateChanged();
}

void NoteEditor::paintInlineCodePills(QPainter &painter) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal pillHeight = fontPixelSizeFor(m_baseFontPointSize) + 4.0;
    QColor fill = m_palette.ink;
    fill.setAlpha(18);
    const QColor border = m_palette.separator;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!block.isVisible() || isCodeBlockFormat(block.blockFormat()) || !block.layout())
            continue;
        QTextLayout *layout = block.layout();
        if (layout->lineCount() == 0)
            continue;
        const QRect firstLine = cursorRect(QTextCursor(block));
        const qreal lineHeight = targetLineHeightPixels(block.blockFormat(), m_baseFontPointSize);
        if (firstLine.bottom() + lineHeight < 0 || firstLine.top() > viewport()->height())
            continue;
        const QString blockText = block.text();
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !isCodeCharFormat(fragment.charFormat()))
                continue;
            QFont codeFont = fragment.charFormat().font();
            if (codeFont.families().isEmpty())
                codeFont.setFamilies(Theme::codeFontFamilies());
            if (codeFont.pointSizeF() <= 0.0)
                codeFont.setPointSizeF(m_baseFontPointSize);
            const QFontMetricsF codeMetrics(codeFont);
            const int start = fragment.position() - block.position();
            const int end = start + fragment.length();
            for (int lineIndex = 0; lineIndex < layout->lineCount(); ++lineIndex) {
                const QTextLine line = layout->lineAt(lineIndex);
                const int lineStart = line.textStart();
                const int lineEnd = lineStart + line.textLength();
                const int segStart = std::max(start, lineStart);
                const int segEnd = std::min(end, lineEnd);
                if (segStart >= segEnd)
                    continue;
                QTextCursor lineCursor(block);
                lineCursor.setPosition(block.position() + lineStart);
                const QRect lineRect = cursorRect(lineCursor);
                const qreal baseX = lineRect.x() - line.cursorToX(lineStart);
                const qreal x1 = baseX + line.cursorToX(segStart);
                const qreal x2 = baseX + line.cursorToX(segEnd);
                // cursorRect() already reports the natural text line box
                // inside the expanded block line height. Center the pill on
                // the inline code font's ascent/descent around its baseline
                // instead of adding the block line height again.
                const qreal baseline = lineRect.top() + line.ascent();
                const qreal codeCenter = baseline
                    + (codeMetrics.descent() - codeMetrics.ascent()) / 2.0;
                const qreal top = codeCenter - pillHeight / 2.0;
                const bool padLeft = segStart == lineStart
                    || (segStart > 0 && segStart <= blockText.size()
                        && blockText.at(segStart - 1).isSpace());
                const bool padRight = segEnd == lineEnd
                    || (segEnd >= 0 && segEnd < blockText.size()
                        && blockText.at(segEnd).isSpace());
                const qreal left = x1 - (padLeft ? InlineCodePillOverhang : 0.0);
                const qreal right = x2 + (padRight ? InlineCodePillOverhang : 0.0);
                const QRectF pill(left, top, right - left, pillHeight);
                painter.setPen(QPen(border, 1));
                painter.setBrush(fill);
                painter.drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
            }
        }
    }
    painter.restore();
}

void NoteEditor::paintCodeBlockCards(QPainter &painter) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal lineHeight = fontPixelSizeFor(CodeBlockPointSize) * CodeBlockLineHeightRatio;
    QColor fill = m_palette.ink;
    fill.setAlpha(16);
    const QColor border = m_palette.separator;
    const QColor numberColor = m_palette.secondary;
    QFont numberFont = Theme::editorFont(CodeBlockPointSize);
    numberFont.setFamilies(Theme::codeFontFamilies());

    QList<QTextBlock> run;
    auto flush = [&] {
        if (run.isEmpty())
            return;
        const QTextBlock first = run.first();
        const QTextBlock last = run.last();
        const QRect firstRect = cursorRect(QTextCursor(first));
        const QRect lastRect = cursorRect(QTextCursor(last));
        const qreal topLine = firstRect.top();
        const int lastLineCount = last.layout() ? std::max(1, last.layout()->lineCount()) : 1;
        const qreal bottomLine = lastRect.top() + lastLineCount * lineHeight;
        const QRectF card(0.0, topLine - CodeBlockPadding, viewport()->width(),
                          (bottomLine - topLine) + 2.0 * CodeBlockPadding);
        if (card.bottom() >= 0 && card.top() <= viewport()->height()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(card, CodeBlockRadius, CodeBlockRadius);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(border, 1));
            painter.drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5),
                                    CodeBlockRadius, CodeBlockRadius);

            painter.setFont(numberFont);
            painter.setPen(numberColor);
            int number = 1;
            for (const QTextBlock &block : run) {
                // One logical block is one source line; wrapped continuation
                // lines must not consume extra line numbers.
                const QRect lineRect = cursorRect(QTextCursor(block));
                const QRectF numberRect(0.0, lineRect.top(), 39.0, lineHeight);
                painter.drawText(numberRect, Qt::AlignRight | Qt::AlignVCenter,
                                 QString::number(number));
                ++number;
            }
        }
        run.clear();
    };

    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!block.isVisible() || !isCodeBlockFormat(block.blockFormat())) {
            flush();
            continue;
        }
        run.append(block);
    }
    flush();
    painter.restore();
}

void NoteEditor::paintQuoteBarsAndRules(QPainter &painter) const
{
    QColor quoteColor = m_palette.ink;
    quoteColor.setAlpha(46);
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!block.isVisible() || !isQuoteBlock(block))
            continue;
        const QRect top = cursorRect(QTextCursor(block));
        if (!top.isValid())
            continue;
        const qreal height = block.layout() ? block.layout()->boundingRect().height() : top.height();
        if (top.top() > viewport()->height() || top.top() + height < 0)
            continue;
        painter.setPen(Qt::NoPen);
        painter.setBrush(quoteColor);
        painter.drawRoundedRect(QRectF(top.left() - QuoteLeftMargin, top.top(),
                                       QuoteBarWidth, height),
                                1.0, 1.0);
    }

    QColor ruleColor = m_palette.ink;
    ruleColor.setAlpha(55);
    const qreal ruleHeight = RuleLineHeight * fontPixelSizeFor(m_baseFontPointSize) / 15.0;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!block.isVisible() || block.text() != horizontalRuleText())
            continue;
        const QRect top = cursorRect(QTextCursor(block));
        if (!top.isValid() || top.top() > viewport()->height() || top.bottom() < 0)
            continue;
        const qreal y = top.top() + ruleHeight / 2.0;
        painter.setPen(QPen(ruleColor, 1));
        painter.drawLine(QPointF(1.5, y), QPointF(viewport()->width() - 1.5, y));
        painter.setPen(Qt::NoPen);
    }
}

void NoteEditor::paintTodoCheckboxes(QPainter &painter) const
{
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (!block.isVisible() || !isTodoBlock(block))
            continue;
        const QRect lineRect = cursorRect(QTextCursor(block));
        if (!lineRect.isValid() || lineRect.top() > viewport()->height() || lineRect.bottom() < 0)
            continue;

        QTextCursor textCursor(block);
        textCursor.setPosition(block.position() + 2);
        const QRect textRect = cursorRect(textCursor);
        const qreal lineHeight = targetLineHeightPixels(block.blockFormat(), m_baseFontPointSize);
        const qreal boxLeft = textRect.left() - TodoBoxGap - TodoBoxSize;
        const qreal boxTop = lineRect.top() + (lineHeight - TodoBoxSize) / 2.0;
        const QRectF box(boxLeft, boxTop, TodoBoxSize, TodoBoxSize);
        const bool checked = block.text().startsWith(QStringLiteral("☑ "));
        painter.setPen(QPen(checked ? m_palette.link : m_palette.separator, 1));
        painter.setBrush(checked ? QBrush(m_palette.link) : QBrush(Qt::NoBrush));
        painter.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), TodoBoxRadius, TodoBoxRadius);
        if (checked) {
            QPainterPath check;
            check.moveTo(boxLeft + 4.2, boxTop + 8.2);
            check.lineTo(boxLeft + 6.9, boxTop + 10.8);
            check.lineTo(boxLeft + 11.8, boxTop + 5.3);
            painter.setPen(QPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(check);
        }

        if (!hasTodoChildren(block))
            continue;
        const QPoint center(lineRect.left() - TodoGutter / 2,
                            lineRect.top() + lineRect.height() / 2);
        QPolygon triangle;
        if (isTodoCollapsed(block)) {
            triangle << QPoint(center.x() - TodoTriangleHalf, center.y() - TodoTriangleHalf)
                     << QPoint(center.x() + TodoTriangleHalf, center.y())
                     << QPoint(center.x() - TodoTriangleHalf, center.y() + TodoTriangleHalf);
        } else {
            triangle << QPoint(center.x() - TodoTriangleHalf, center.y() - TodoTriangleHalf)
                     << QPoint(center.x() + TodoTriangleHalf, center.y() - TodoTriangleHalf)
                     << QPoint(center.x(), center.y() + TodoTriangleHalf);
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_palette.muted);
        painter.drawPolygon(triangle);
    }
}

void NoteEditor::paintEvent(QPaintEvent *event)
{
    {
        QPainter underlay(viewport());
        paintCodeBlockCards(underlay);
        paintInlineCodePills(underlay);
    }

    QTextEdit::paintEvent(event);

    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (showsPlaceholder()) {
        painter.setPen(m_palette.muted);
        // Draw at the first block's text origin so the hint lines up with the
        // cursor even when the paragraph still carries an indent.
        painter.drawText(cursorRect(QTextCursor(document()->firstBlock())),
                         Qt::AlignLeft | Qt::AlignTop, m_placeholder);
    }
    paintQuoteBarsAndRules(painter);
    paintTodoCheckboxes(painter);

    if (isReadOnly() || m_selectedImage.isNull())
        return;
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRect frame = imageRectAt(m_selectedImage);
    if (!frame.isValid())
        return;
    painter.setPen(QPen(m_palette.link, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(frame.adjusted(0, 0, -1, -1));
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_palette.link);
    painter.drawRect(bottomRightHandleRect(frame));
}

void NoteEditor::focusOutEvent(QFocusEvent *event)
{
    m_anchorEditHref.clear();
    m_anchorEditAutoUrl = false;
    QTextEdit::focusOutEvent(event);
    clearImageSelection();
    if (m_findBar && m_findBar->isVisible()) {
        QTimer::singleShot(0, this, [this] {
            if (!m_findBar || !m_findBar->isVisible())
                return;
            QWidget *focus = QApplication::focusWidget();
            if (focus == m_findEdit
                || (focus && (focus == m_findBar || m_findBar->isAncestorOf(focus)))) {
                return;
            }
            closeFind(false);
        });
    }
    if (!m_slashManual) {
        closeSlashMenu();
        return;
    }
    // The manual insert palette keeps its search field focused; the final
    // focus widget is only known after the event loop returns.
    QTimer::singleShot(0, this, [this] {
        if (!m_slashManual)
            return;
        QWidget *focus = QApplication::focusWidget();
        if (m_slashMenu
            && (focus == m_slashMenu || (focus && m_slashMenu->isAncestorOf(focus)))) {
            return;
        }
        closeSlashMenu();
    });
}

void NoteEditor::hideEvent(QHideEvent *event)
{
    QTextEdit::hideEvent(event);
    clearImageSelection();
    closeSlashMenu();
    closeFind(false);
}

bool NoteEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == viewport() && event->type() == QEvent::Resize) {
        positionFindBar();
        return QTextEdit::eventFilter(watched, event);
    }
    if (watched == m_findEdit) {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            const Qt::KeyboardModifiers modifiers = keyEvent->modifiers();
            if (keyEvent->key() == Qt::Key_Escape) {
                closeFind(true);
                return true;
            }
            if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
                jumpFindMatch(modifiers.testFlag(Qt::ShiftModifier) ? -1 : 1);
                return true;
            }
            if (keyEvent->key() == Qt::Key_F
                && modifiers.testFlag(Qt::ControlModifier)
                && !modifiers.testFlag(Qt::AltModifier)
                && !modifiers.testFlag(Qt::MetaModifier)) {
                m_findEdit->selectAll();
                return true;
            }
            // A bare modifier press would otherwise propagate to the editor
            // behind the find bar; consume it while the field owns focus.
            switch (keyEvent->key()) {
            case Qt::Key_Shift:
            case Qt::Key_Control:
            case Qt::Key_Alt:
            case Qt::Key_Meta:
            case Qt::Key_AltGr:
                return true;
            default:
                break;
            }
            // Only let standard text-field shortcuts reach QLineEdit. Other
            // Ctrl/Alt/Meta combinations (for example Ctrl+E) must not bubble
            // through the viewport and trigger editor commands behind find.
            const bool hasControl = modifiers.testFlag(Qt::ControlModifier);
            const bool hasAlt = modifiers.testFlag(Qt::AltModifier);
            const bool hasMeta = modifiers.testFlag(Qt::MetaModifier);
            if (hasControl || hasAlt || hasMeta) {
                const bool textFieldShortcut = !hasAlt && !hasMeta && hasControl
                    && (keyEvent->key() == Qt::Key_A
                        || keyEvent->key() == Qt::Key_C
                        || keyEvent->key() == Qt::Key_V
                        || keyEvent->key() == Qt::Key_X
                        || keyEvent->key() == Qt::Key_Z
                        || keyEvent->key() == Qt::Key_Y
                        || keyEvent->key() == Qt::Key_Insert
                        || keyEvent->key() == Qt::Key_Backspace
                        || keyEvent->key() == Qt::Key_Delete
                        || keyEvent->key() == Qt::Key_Left
                        || keyEvent->key() == Qt::Key_Right
                        || keyEvent->key() == Qt::Key_Home
                        || keyEvent->key() == Qt::Key_End);
                const bool printableAltGr = hasAlt && !hasMeta
                    && !keyEvent->text().isEmpty()
                    && keyEvent->text().at(0).isPrint();
                if (!textFieldShortcut && !printableAltGr)
                    return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            QTimer::singleShot(0, this, [this] {
                if (!m_findBar || !m_findBar->isVisible())
                    return;
                QWidget *focus = QApplication::focusWidget();
                if (focus == m_findEdit
                    || (focus && (focus == m_findBar || m_findBar->isAncestorOf(focus)))) {
                    return;
                }
                closeFind(false);
            });
        }
        return QObject::eventFilter(watched, event);
    }
    return QTextEdit::eventFilter(watched, event);
}

void NoteEditor::ensureFindBar()
{
    if (m_findBar)
        return;
    viewport()->installEventFilter(this);
    m_findBar = new QWidget(viewport());
    m_findBar->setObjectName(QStringLiteral("findBar"));
    m_findBar->setAttribute(Qt::WA_StyledBackground, true);
    m_findBar->setFocusPolicy(Qt::NoFocus);
    m_findBar->setFixedSize(260, 36);

    auto *layout = new QHBoxLayout(m_findBar);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(6);

    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setObjectName(QStringLiteral("findEdit"));
    m_findEdit->setPlaceholderText(QStringLiteral("查找便签内容"));
    m_findEdit->setFixedHeight(26);
    m_findEdit->setFocusPolicy(Qt::StrongFocus);
    m_findEdit->installEventFilter(this);
    connect(m_findEdit, &QLineEdit::textChanged, this, [this] { updateFindMatches(); });
    layout->addWidget(m_findEdit, 1);

    m_findCount = new QLabel(m_findBar);
    m_findCount->setObjectName(QStringLiteral("findCount"));
    m_findCount->setFixedWidth(48);
    m_findCount->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_findCount);

    updateFindBarStyle();
    m_findBar->hide();
}

void NoteEditor::updateFindBarStyle()
{
    if (!m_findBar)
        return;
    const QColor separator = m_palette.separator;
    const QString border = QStringLiteral("rgba(%1, %2, %3, %4)")
                               .arg(separator.red())
                               .arg(separator.green())
                               .arg(separator.blue())
                               .arg(separator.alphaF(), 0, 'f', 3);
    m_findBar->setStyleSheet(QStringLiteral(
        "QWidget#findBar { background: %1; border: 1px solid %2; border-radius: 8px; }"
        "QLineEdit#findEdit { background: transparent; border: none; padding: 0 2px;"
        " color: %3; selection-background-color: %4; selection-color: %5; }"
        "QLabel#findCount { color: %6; font-size: 12px; }")
        .arg(m_palette.paper.name(QColor::HexRgb), border,
             m_palette.ink.name(QColor::HexRgb),
             m_palette.selection.name(QColor::HexRgb),
             m_palette.selectionText.name(QColor::HexRgb),
             m_palette.secondary.name(QColor::HexRgb)));
}

void NoteEditor::positionFindBar()
{
    if (!m_findBar)
        return;
    constexpr int Margin = 8;
    const int x = std::max(Margin, viewport()->width() - m_findBar->width() - Margin);
    m_findBar->move(x, Margin);
}

void NoteEditor::showFindBar()
{
    ensureFindBar();
    updateFindBarStyle();
    positionFindBar();
    m_findBar->show();
    m_findBar->raise();
    updateFindMatches();
    m_findEdit->setFocus(Qt::ShortcutFocusReason);
    m_findEdit->selectAll();
}

void NoteEditor::closeFind(bool restoreFocus)
{
    if (m_findBar)
        m_findBar->hide();
    m_findMatches.clear();
    m_findCurrent = -1;
    setExtraSelections({});
    if (m_findCount)
        m_findCount->clear();
    if (restoreFocus)
        setFocus(Qt::OtherFocusReason);
}

void NoteEditor::updateFindMatches()
{
    if (!m_findEdit)
        return;
    const QString query = m_findEdit->text();
    m_findMatches.clear();
    m_findCurrent = -1;
    if (!query.isEmpty()) {
        const int queryLength = static_cast<int>(query.size());
        for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
            if (!block.isVisible())
                continue;
            const QString text = block.text();
            int from = 0;
            while (true) {
                const int index = static_cast<int>(
                    text.indexOf(query, from, Qt::CaseInsensitive));
                if (index < 0)
                    break;
                const int start = block.position() + index;
                m_findMatches.append({start, start + queryLength});
                from = index + queryLength;
            }
        }
        if (!m_findMatches.isEmpty())
            m_findCurrent = 0;
    }
    applyFindHighlights();
    updateFindCount();
    if (m_findCurrent >= 0)
        focusFindMatch();
}

void NoteEditor::applyFindHighlights()
{
    QList<QTextEdit::ExtraSelection> selections;
    if (!m_findEdit || m_findEdit->text().isEmpty() || m_findMatches.isEmpty()) {
        setExtraSelections(selections);
        return;
    }
    for (int i = 0; i < m_findMatches.size(); ++i) {
        const FindMatch &match = m_findMatches.at(i);
        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(document());
        selection.cursor.setPosition(match.start);
        selection.cursor.setPosition(match.end, QTextCursor::KeepAnchor);
        selection.format.setBackground(
            i == m_findCurrent ? QColor(QStringLiteral("#FFD43B"))
                               : QColor(QStringLiteral("#FFE58A")));
        selection.format.setForeground(QColor(QStringLiteral("#2B2B2B")));
        selections.append(selection);
    }
    setExtraSelections(selections);
}

void NoteEditor::updateFindCount()
{
    if (!m_findCount)
        return;
    if (!m_findEdit || m_findEdit->text().isEmpty()) {
        m_findCount->clear();
        return;
    }
    if (m_findMatches.isEmpty()) {
        m_findCount->setText(QStringLiteral("无匹配"));
        return;
    }
    m_findCount->setText(QStringLiteral("%1/%2")
                             .arg(m_findCurrent + 1)
                             .arg(m_findMatches.size()));
}

void NoteEditor::jumpFindMatch(int delta)
{
    const int count = m_findMatches.size();
    if (count == 0)
        return;
    if (m_findCurrent < 0)
        m_findCurrent = delta >= 0 ? 0 : count - 1;
    else
        m_findCurrent = (m_findCurrent + delta + count) % count;
    applyFindHighlights();
    updateFindCount();
    focusFindMatch();
}

void NoteEditor::focusFindMatch()
{
    if (m_findCurrent < 0 || m_findCurrent >= m_findMatches.size())
        return;
    const FindMatch &match = m_findMatches.at(m_findCurrent);
    QTextCursor cursor(document());
    cursor.setPosition(match.start);
    setTextCursor(cursor);
    ensureCursorVisible();
}

void NoteEditor::insertLink()
{
    bool ok = false;
    QString text = QInputDialog::getText(this, QStringLiteral("添加链接"),
                                         QStringLiteral("链接地址"), QLineEdit::Normal,
                                         QStringLiteral("https://"), &ok);
    if (!ok || text.trimmed().isEmpty())
        return;
    text = text.trimmed();
    QUrl url(text);
    if (url.scheme().isEmpty())
        url = QUrl(QStringLiteral("https://") + text);
    QTextCursor edit(document());
    edit.beginEditBlock();
    QTextCursor cursor = textCursor();
    if (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https")
        && url.scheme() != QLatin1String("mailto")) {
        cursor.insertText(text);
        normalizeInlineCodeSpaces();
        edit.endEditBlock();
        return;
    }
    QString label = url.scheme() == QLatin1String("mailto") ? url.path() : url.toString();
    if (!cursor.hasSelection()) {
        cursor.insertText(label);
        // mergeCharFormat without a selection only changes the format of the
        // next typed character, so select the inserted label first.
        cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, label.length());
    }
    cursor.mergeCharFormat(linkCharFormat(url.toString(), m_palette.link));
    cursor.clearSelection();
    setTextCursor(cursor);
    resetLinkCharFormat();
    normalizeInlineCodeSpaces();
    edit.endEditBlock();
}

void NoteEditor::setImageWidth(int percent)
{
    if (m_imageCursor.isNull())
        return;
    QTextCursor cursor = m_imageCursor;
    if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return;
    QTextImageFormat format = cursor.charFormat().toImageFormat();
    if (!format.isValid())
        return;
    qreal ratio = 1.0;
    if (format.width() > 0 && format.height() > 0) {
        ratio = format.width() / format.height();
    } else {
        const QImage image(QUrl(format.name()).toLocalFile());
        if (!image.isNull() && image.height() > 0)
            ratio = qreal(image.width()) / image.height();
    }
    qreal margin = 0;
    QTextCursor imageAfter = m_imageCursor;
    if (imageAfter.movePosition(QTextCursor::Right))
        margin = imageAfter.block().blockFormat().leftMargin();
    const qreal minWidth = std::max<qreal>(MinImageWidth, MinImageHeight * ratio);
    const int width = std::max(qRound(minWidth),
                               qRound((viewport()->width() - margin) * percent / 100 - 20));
    const int height = qRound(width / std::max<qreal>(ratio, 0.01));
    format.setWidth(width);
    format.setHeight(height);
    cursor.setCharFormat(format);
}

void NoteEditor::replaceImagePath(const QString &path)
{
    if (m_imageCursor.isNull())
        return;
    const QImage image(path);
    if (image.isNull())
        return;
    QTextCursor cursor = m_imageCursor;
    if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return;
    const QTextImageFormat oldFormat = cursor.charFormat().toImageFormat();
    QTextImageFormat format;
    format.setName(QUrl::fromLocalFile(path).toString());
    if (oldFormat.isValid() && oldFormat.width() > 0 && oldFormat.height() > 0) {
        format.setWidth(oldFormat.width());
        format.setHeight(oldFormat.height());
    } else {
        const int maxWidth = std::max(120, viewport()->width() - 48);
        int width = image.width();
        int height = image.height();
        if (width > maxWidth) {
            height = qRound(height * (static_cast<qreal>(maxWidth) / width));
            width = maxWidth;
        }
        format.setWidth(width);
        format.setHeight(height);
    }
    cursor.setCharFormat(format);
    // The previous file stays on disk until the window closes: an undo would
    // otherwise restore a reference to a deleted attachment.
}

void NoteEditor::insertImagePath(const QString &path)
{
    const QImage image(path);
    if (image.isNull())
        return;
    const int maxWidth = std::max(120, viewport()->width() - 48);
    int width = image.width();
    int height = image.height();
    if (width > maxWidth) {
        height = qRound(height * (static_cast<qreal>(maxWidth) / width));
        width = maxWidth;
    }
    QTextImageFormat format;
    format.setName(QUrl::fromLocalFile(path).toString());
    format.setWidth(width);
    format.setHeight(height);

    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    if (cursor.hasSelection())
        cursor.removeSelectedText();
    if (!cursor.block().text().isEmpty()) {
        // Images live in their own paragraph so surrounding text stays
        // separate from the image and its resize bounds.
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
    }
    if (QTextList *list = cursor.currentList())
        list->remove(cursor.block());
    QTextBlockFormat imageBlock;
    imageBlock.setAlignment(Qt::AlignLeft);
    imageBlock.setLeftMargin(0);
    imageBlock.setHeadingLevel(0);
    imageBlock.setBackground(Qt::transparent);
    applyLineHeight(imageBlock);
    cursor.setBlockFormat(imageBlock);
    cursor.insertImage(format);
    cursor.insertBlock();
    QTextBlockFormat afterBlock;
    afterBlock.setLeftMargin(0);
    applyLineHeight(afterBlock);
    cursor.setBlockFormat(afterBlock);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    setTextCursor(cursor); // keep typing after the image paragraph
}

void NoteEditor::insertHorizontalRule()
{
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    cursor.insertBlock();
    QTextBlockFormat blockFormat;
    blockFormat.setTopMargin(0);
    blockFormat.setBottomMargin(0);
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);
    QTextCharFormat format;
    format.setForeground(QColor(0, 0, 0, 0));
    cursor.insertText(horizontalRuleText(), format);
    cursor.insertBlock();
    QTextBlockFormat afterBlock;
    applyLineHeight(afterBlock);
    cursor.setBlockFormat(afterBlock);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    setTextCursor(cursor);
}

void NoteEditor::clearFormatting()
{
    QTextCursor edit(document());
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = textCursor().blockFormat();
    blockFormat.setBackground(Qt::transparent);
    blockFormat.clearProperty(CodeBlockProperty);
    blockFormat.setLeftMargin(0);
    blockFormat.setRightMargin(0);
    blockFormat.setTopMargin(0);
    blockFormat.setBottomMargin(0);
    blockFormat.setHeadingLevel(0);
    applyLineHeight(blockFormat);
    textCursor().setBlockFormat(blockFormat);
    m_codeBlockMode = false;

    QTextCharFormat format;
    format.setFontFamilies(bodyFontFamilies());
    format.setFontPointSize(m_baseFontPointSize);
    format.setFontWeight(QFont::Normal);
    format.setFontItalic(false);
    format.setFontUnderline(false);
    format.setFontStrikeOut(false);
    format.setBackground(Qt::transparent);
    format.setAnchor(false);
    format.setAnchorHref(QString());
    format.setForeground(m_palette.ink);
    mergeCurrentCharFormat(format);
    if (QTextList *list = textCursor().currentList())
        list->remove(textCursor().block());
    setHeadingLevel(0);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    edit.endEditBlock();
    emit formatStateChanged();
}

void NoteEditor::setHighlight(const QColor &color)
{
    QTextCharFormat format;
    format.setBackground(color);
    mergeCurrentCharFormat(format);
}

bool NoteEditor::bold() const
{
    return textCursor().charFormat().fontWeight() >= QFont::Bold;
}

bool NoteEditor::italic() const
{
    return textCursor().charFormat().fontItalic();
}

bool NoteEditor::underline() const
{
    return textCursor().charFormat().fontUnderline();
}

bool NoteEditor::strike() const
{
    return textCursor().charFormat().fontStrikeOut();
}

bool NoteEditor::inList() const
{
    return textCursor().currentList() != nullptr;
}

bool NoteEditor::inTodo() const
{
    return isTodoBlock(textCursor().block());
}

bool NoteEditor::inCodeBlock() const
{
    const QTextBlockFormat blockFormat = textCursor().blockFormat();
    if (hasVisibleBackground(blockFormat.background()))
        return true;
    const QTextCharFormat format = currentCharFormat();
    return format.fontFixedPitch() && !format.fontFamilies().toStringList().isEmpty();
}

int NoteEditor::headingLevel() const
{
    return textCursor().blockFormat().headingLevel();
}

int NoteEditor::listStyle() const
{
    if (QTextList *list = textCursor().currentList())
        return static_cast<int>(list->format().style());
    return 0;
}

bool NoteEditor::tryInlineMarkdownAfterTyping(const QString &marker, const std::function<void()> &apply)
{
    QTextCursor cursor = textCursor();
    const QTextBlock block = cursor.block();
    const QString text = block.text();
    const int position = cursor.positionInBlock();
    if (position < marker.size() * 2)
        return false;
    const int closeStart = position - marker.size();
    if (text.mid(closeStart, marker.size()) != marker)
        return false;
    const int openStart = text.lastIndexOf(marker, closeStart - 1);
    if (openStart < 0 || openStart + marker.size() >= closeStart)
        return false;
    const QString content = text.mid(openStart + marker.size(), closeStart - openStart - marker.size());
    if (content.isEmpty())
        return false;

    QTextCursor edit(document());
    edit.beginEditBlock(); // one undo step for marker removal plus formatting
    QTextCursor removeClose(block);
    removeClose.setPosition(block.position() + closeStart);
    removeClose.setPosition(block.position() + closeStart + marker.size(), QTextCursor::KeepAnchor);
    removeClose.removeSelectedText();
    QTextCursor removeOpen(document());
    removeOpen.setPosition(block.position() + openStart);
    removeOpen.setPosition(block.position() + openStart + marker.size(), QTextCursor::KeepAnchor);
    removeOpen.removeSelectedText();

    const int contentStart = block.position() + openStart;
    QTextCursor contentCursor(document());
    contentCursor.setPosition(contentStart);
    contentCursor.setPosition(contentStart + content.size(), QTextCursor::KeepAnchor);
    setTextCursor(contentCursor);
    apply();

    QTextCursor after = textCursor();
    if (after.hasSelection())
        after.setPosition(after.selectionEnd());
    else
        after.setPosition(contentStart + content.size());
    setTextCursor(after);
    edit.endEditBlock();
    return true;
}

bool NoteEditor::tryAutoLinkBeforeCursor()
{
    if (inCodeBlock())
        return false;
    QTextCursor cursor = textCursor();
    if (cursor.hasSelection())
        return false;
    const QTextBlock block = cursor.block();
    const QString text = block.text();
    const int end = cursor.positionInBlock();
    int start = end;
    while (start > 0) {
        const QChar character = text.at(start - 1);
        if (character.isSpace()
            || QStringLiteral("([<{\"'（《【“‘，。；：！？、）》】”’").contains(character)) {
            break;
        }
        --start;
    }
    QString token = text.mid(start, end - start);
    while (!token.isEmpty()
           && QStringLiteral(".,;:!?)]}>\"'，。；：！？、）》】”’").contains(token.back())) {
        token.chop(1);
    }
    if (token.size() < 4)
        return false;

    QString href;
    if (!linkTargetForToken(token, &href))
        return false;

    // Never restyle text that already carries a link.
    QTextCursor startProbe(document());
    startProbe.setPosition(block.position() + start + 1);
    if (startProbe.charFormat().isAnchor())
        return false;
    QTextCursor probe(document());
    probe.setPosition(block.position() + end);
    if (probe.charFormat().isAnchor())
        return false;

    QTextCursor linkCursor(block);
    linkCursor.setPosition(block.position() + start);
    linkCursor.setPosition(block.position() + start + token.size(), QTextCursor::KeepAnchor);
    linkCursor.mergeCharFormat(linkCharFormat(href, m_palette.link));

    resetLinkCharFormat();
    return true;
}

void NoteEditor::resetLinkCharFormat()
{
    QTextCharFormat plain = currentCharFormat();
    plain.setAnchor(false);
    plain.setAnchorHref(QString());
    plain.setFontUnderline(false);
    plain.setForeground(m_palette.ink);
    setCurrentCharFormat(plain);
}

bool NoteEditor::atLinkEndBoundary() const
{
    const QTextCursor cursor = textCursor();
    if (cursor.hasSelection())
        return false;
    const int position = cursor.position();
    const QTextBlock block = cursor.block();
    if (position <= block.position())
        return false;
    QTextCursor previous(document());
    previous.setPosition(position);
    if (!previous.charFormat().isAnchor())
        return false;
    const int blockTextEnd = block.position() + block.text().size();
    if (position < blockTextEnd) {
        QTextCursor next(document());
        next.setPosition(position + 1);
        if (next.charFormat().isAnchor())
            return false;
    }
    return true;
}

void NoteEditor::preparePlainInputAfterLink()
{
    if (atLinkEndBoundary())
        resetLinkCharFormat();
}

bool NoteEditor::shouldInsertCjkLatinSpace(char32_t next) const
{
    const QTextCursor cursor = textCursor();
    if (isReadOnly() || isCodeBlockText(cursor.block()))
        return false;
    if (cursor.hasSelection())
        return false;
    const QString text = cursor.block().text();
    const int position = cursor.positionInBlock();
    if (position <= 0 || position > text.size())
        return false;
    return needsCjkLatinSpace(codePointBefore(text, position), next);
}

bool NoteEditor::isAutoInlineCodeSeparatorAt(int position) const
{
    if (!document() || position < 0 || position >= document()->characterCount() - 1)
        return false;
    if (document()->characterAt(position) != QLatin1Char(' '))
        return false;
    QTextCursor probe(document());
    probe.setPosition(position + 1);
    return probe.charFormat().property(InlineCodeSeparatorProperty).toBool();
}

bool NoteEditor::isProtectedInlineCodeSpaceAt(int position) const
{
    if (!document() || position < 0 || position >= document()->characterCount() - 1)
        return false;
    if (document()->characterAt(position) != QLatin1Char(' '))
        return false;
    const QTextBlock block = document()->findBlock(position);
    if (!block.isValid() || isCodeBlockText(block))
        return false;
    QTextCursor spaceProbe(document());
    spaceProbe.setPosition(position + 1);
    // A space inside an inline code run is code content, not a separator.
    if (isCodeCharFormat(spaceProbe.charFormat()))
        return false;
    const int blockStart = block.position();
    const int blockEnd = blockStart + block.text().size();
    auto charIsCode = [this, blockStart, blockEnd](int charPosition) {
        if (charPosition < blockStart || charPosition >= blockEnd)
            return false;
        QTextCursor probe(document());
        probe.setPosition(charPosition + 1);
        return isCodeCharFormat(probe.charFormat());
    };
    return charIsCode(position - 1) || charIsCode(position + 1);
}

void NoteEditor::normalizeInlineCodeSpaces()
{
    if (!document())
        return;
    QTextCursor edit(document());
    edit.beginEditBlock();

    // Remove auto-inserted separators whose adjacent inline code has vanished.
    QList<int> orphans;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (isCodeBlockText(block))
            continue;
        const QString text = block.text();
        const int blockStart = block.position();
        auto charIsCode = [this, blockStart, &text](int local) {
            if (local < 0 || local >= static_cast<int>(text.size()))
                return false;
            QTextCursor probe(document());
            probe.setPosition(blockStart + local + 1);
            return isCodeCharFormat(probe.charFormat());
        };
        for (int index = 0; index < static_cast<int>(text.size()); ++index) {
            if (text.at(index) != QLatin1Char(' '))
                continue;
            QTextCursor probe(document());
            probe.setPosition(blockStart + index + 1);
            if (!probe.charFormat().property(InlineCodeSeparatorProperty).toBool())
                continue;
            if (!charIsCode(index - 1) && !charIsCode(index + 1))
                orphans.append(blockStart + index);
        }
    }
    if (!orphans.isEmpty()) {
        const QTextCursor before = textCursor();
        const int oldAnchor = before.anchor();
        const int oldPosition = before.position();
        std::sort(orphans.begin(), orphans.end(), std::greater<int>());
        for (int position : orphans) {
            QTextCursor remove(document());
            remove.setPosition(position);
            remove.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            remove.removeSelectedText();
        }
        auto mapRemoved = [&orphans](int position) {
            int mapped = position;
            for (int removed : orphans) {
                if (removed < position)
                    --mapped;
            }
            return mapped;
        };
        QTextCursor restored(document());
        const int newAnchor = mapRemoved(oldAnchor);
        const int newPosition = mapRemoved(oldPosition);
        restored.setPosition(newAnchor);
        if (newAnchor != newPosition)
            restored.setPosition(newPosition, QTextCursor::KeepAnchor);
        setTextCursor(restored);
    }

    struct Insertion
    {
        int position = 0;
        bool leading = false;
    };
    QList<Insertion> insertions;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        if (isCodeBlockText(block))
            continue;
        const QString text = block.text();
        int index = 0;
        while (index < static_cast<int>(text.size())) {
            QTextCursor probe(document());
            probe.setPosition(block.position() + index + 1);
            if (!isCodeCharFormat(probe.charFormat())) {
                ++index;
                continue;
            }
            const int runStart = index;
            while (index < static_cast<int>(text.size())) {
                probe.setPosition(block.position() + index + 1);
                if (!isCodeCharFormat(probe.charFormat()))
                    break;
                ++index;
            }
            const int runEnd = index;
            const bool needsLeading = runStart == 0 || !text.at(runStart - 1).isSpace();
            const bool needsTrailing = runEnd == static_cast<int>(text.size())
                || !text.at(runEnd).isSpace();
            if (needsLeading)
                insertions.append({block.position() + runStart, true});
            if (needsTrailing)
                insertions.append({block.position() + runEnd, false});
        }
    }
    if (!insertions.isEmpty()) {
        const QTextCursor before = textCursor();
        const int oldAnchor = before.anchor();
        const int oldPosition = before.position();
        std::sort(insertions.begin(), insertions.end(),
                  [](const Insertion &left, const Insertion &right) {
                      if (left.position != right.position)
                          return left.position > right.position;
                      return left.leading > right.leading;
                  });

        QTextCharFormat separator;
        separator.setFontFamilies(bodyFontFamilies());
        separator.setFontPointSize(m_baseFontPointSize);
        separator.setFontFixedPitch(false);
        separator.setBackground(Qt::transparent);
        separator.setForeground(m_palette.ink);
        separator.setAnchor(false);
        separator.setAnchorHref(QString());
        separator.setFontUnderline(false);
        separator.setProperty(InlineCodeSeparatorProperty, true);

        for (const Insertion &insertion : insertions) {
            edit.setPosition(insertion.position);
            edit.insertText(QStringLiteral(" "), separator);
        }

        auto mapPosition = [&insertions](int position) {
            int mapped = position;
            for (const Insertion &insertion : insertions) {
                if (insertion.leading) {
                    if (insertion.position <= position)
                        ++mapped;
                } else if (insertion.position < position) {
                    ++mapped;
                }
            }
            return mapped;
        };
        QTextCursor restored(document());
        const int newAnchor = mapPosition(oldAnchor);
        const int newPosition = mapPosition(oldPosition);
        restored.setPosition(newAnchor);
        if (newAnchor != newPosition)
            restored.setPosition(newPosition, QTextCursor::KeepAnchor);
        setTextCursor(restored);
    }
    edit.endEditBlock();
    clearInlineCodeSeparatorFormat();
}

void NoteEditor::clearInlineCodeSeparatorFormat()
{
    const QTextCharFormat current = currentCharFormat();
    if (!current.hasProperty(InlineCodeSeparatorProperty))
        return;
    QTextCharFormat plain = current;
    plain.clearProperty(InlineCodeSeparatorProperty);
    const QTextCursor cursor = textCursor();
    if (!cursor.hasSelection()) {
        setCurrentCharFormat(plain);
        return;
    }
    const int anchor = cursor.anchor();
    const int position = cursor.position();
    QTextCursor collapsed(document());
    collapsed.setPosition(position);
    setTextCursor(collapsed);
    setCurrentCharFormat(plain);
    QTextCursor restored(document());
    restored.setPosition(anchor);
    restored.setPosition(position, QTextCursor::KeepAnchor);
    setTextCursor(restored);
}

void NoteEditor::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers findModifiers =
        event->modifiers() & (Qt::AltModifier | Qt::MetaModifier);
    if (event->key() == Qt::Key_F && event->modifiers().testFlag(Qt::ControlModifier)
        && findModifiers == Qt::NoModifier) {
        showFindBar();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_E && event->modifiers().testFlag(Qt::ControlModifier)
        && findModifiers == Qt::NoModifier) {
        if (!isReadOnly())
            toggleInlineCode();
        event->accept();
        return;
    }

    if (isReadOnly()) {
        // View mode must never change the document; the base class still
        // handles scrolling and copying. Escape bubbles to the note window.
        if (event->key() == Qt::Key_Escape) {
            event->ignore();
            return;
        }
        QTextEdit::keyPressEvent(event);
        return;
    }

    clearInlineCodeSeparatorFormat();

    if (event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete) {
        const QTextCursor cursor = textCursor();
        bool protectedOnly = true;
        if (!cursor.hasSelection()) {
            const int position = cursor.position();
            protectedOnly = event->key() == Qt::Key_Backspace
                ? isProtectedInlineCodeSpaceAt(position - 1)
                : isProtectedInlineCodeSpaceAt(position);
        } else {
            for (int position = cursor.selectionStart(); position < cursor.selectionEnd();
                 ++position) {
                if (!isProtectedInlineCodeSpaceAt(position)) {
                    protectedOnly = false;
                    break;
                }
            }
        }
        if (protectedOnly) {
            event->accept();
            return;
        }
    }

    if (handleSlashKey(event))
        return;

    if (event->modifiers().testFlag(Qt::ControlModifier) && event->key() == Qt::Key_Slash) {
        openInsertMenu();
        event->accept();
        return;
    }

    if (!textCursor().hasSelection()
        && (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return
            || event->key() == Qt::Key_Enter)) {
        tryAutoLinkBeforeCursor();
    }

    if (!inCodeBlock())
        m_codeBlockMode = false;

    if (event->key() == Qt::Key_Escape) {
        emit editFinished();
        event->ignore();
        return;
    }

    if (event->text() == QLatin1String("/") && !textCursor().hasSelection()
        && m_slashStart < 0) {
        const QTextCursor cursor = textCursor();
        const QString before = cursor.block().text().left(cursor.positionInBlock());
        // Only at the start of a line or after a space, so that typing a URL
        // never opens the palette.
        if (before.isEmpty() || before.endsWith(QLatin1Char(' '))) {
            m_slashStart = cursor.position();
            openSlashMenu();
        }
    }

    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && !textCursor().hasSelection()) {
        const QTextBlock block = textCursor().block();
        const QString text = block.text();
        if (text == QStringLiteral("☐ ") || text == QStringLiteral("☑ ")) {
            const int level = todoLevel(block);
            if (level > 0) {
                // Enter on an empty nested item steps back one level first, so
                // leaving a nested list takes one press per level.
                QTextCursor cursor(block);
                QTextBlockFormat blockFormat = cursor.blockFormat();
                blockFormat.setLeftMargin(TodoGutter + (level - 1) * TodoIndentStep);
                applyLineHeight(blockFormat);
                cursor.setBlockFormat(blockFormat);
                // The checkbox text is still there, so the caret has to stay
                // after it instead of at the start of the block.
                cursor.movePosition(QTextCursor::EndOfBlock);
                setTextCursor(cursor);
                event->accept();
                return;
            }
            // Enter on an empty todo item ends the list instead of adding one.
            QTextCursor cursor(block);
            cursor.movePosition(QTextCursor::StartOfBlock);
            cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.setLeftMargin(0);
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            setTextCursor(cursor);
            event->accept();
            return;
        }
        if (text.isEmpty() && isQuoteBlock(block)) {
            // Enter on an empty quote line leaves the quote.
            applyQuoteFormat(false);
            event->accept();
            return;
        }
    }

    if (event->key() == Qt::Key_Return && event->modifiers().testFlag(Qt::ControlModifier)
        && inCodeBlock()) {
        // Ctrl+Enter leaves the code block and starts a body paragraph below it.
        QTextCursor group(document());
        group.beginEditBlock();
        QTextCursor cursor = textCursor();
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
        setTextCursor(cursor);
        m_codeBlockMode = false;
        convertBlockToBody();
        group.endEditBlock();
        event->accept();
        return;
    }

    if (event->key() == Qt::Key_Backspace && !textCursor().hasSelection()
        && textCursor().positionInBlock() == 0) {
        const QTextBlockFormat blockFormat = textCursor().blockFormat();
        if (blockFormat.headingLevel() != 0 || isQuoteBlock(textCursor().block())
            || hasVisibleBackground(blockFormat.background())) {
            // Backspace at the start of a styled block turns it back into body
            // text instead of merging it into the previous paragraph.
            convertBlockToBody();
            event->accept();
            return;
        }
    }

    if (!textCursor().hasSelection() && isTodoBlock(textCursor().block())
        && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)) {
        const QTextBlock block = textCursor().block();
        const int level = todoLevel(block);
        int target = event->key() == Qt::Key_Tab ? level + 1 : level - 1;
        // An item can only become a child of the block above it, never jump
        // over a level and orphan itself. The first block has nothing above
        // it, so it may indent freely.
        if (event->key() == Qt::Key_Tab) {
            const QTextBlock previous = block.previous();
            const int limit = previous.isValid() ? todoLevel(previous) + 1 : MaxTodoLevel;
            target = std::min(target, limit);
        }
        target = std::clamp(target, 0, MaxTodoLevel);
        if (target != level)
            shiftTodoLevel(block, target - level);
        event->accept();
        return;
    }

    if (!textCursor().hasSelection() && textCursor().block().textList()
        && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)) {
        const QTextBlock block = textCursor().block();
        const int level = block.textList()->format().indent();
        if (event->key() == Qt::Key_Tab) {
            const QTextBlock previous = block.previous();
            QTextList *previousList = previous.isValid()
                    && blocksShareContainer(block, previous)
                ? previous.textList()
                : nullptr;
            if (previousList) {
                const int target = std::min({level + 1,
                                             previousList->format().indent() + 1,
                                             MaxListIndent});
                if (target > level)
                    shiftListLevel(block, target - level);
            }
        } else if (level > 1) {
            shiftListLevel(block, -1);
        }
        m_anchorEditHref.clear();
        m_anchorEditAutoUrl = false;
        event->accept();
        return;
    }

    if (event->modifiers().testFlag(Qt::ControlModifier) && event->key() == Qt::Key_Period
        && !textCursor().hasSelection()) {
        const QTextBlock block = textCursor().block();
        if (isTodoBlock(block) && hasTodoChildren(block)) {
            QTextCursor group(document());
            group.beginEditBlock();
            setTodoCollapsed(block, !isTodoCollapsed(block));
            applyTodoVisibility();
            group.endEditBlock();
        }
        event->accept();
        return;
    }

    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        switch (event->key()) {
        case Qt::Key_B:
            toggleBold();
            event->accept();
            return;
        case Qt::Key_I:
            toggleItalic();
            event->accept();
            return;
        case Qt::Key_U:
            toggleUnderline();
            event->accept();
            return;
        case Qt::Key_K:
            insertLink();
            event->accept();
            return;
        default:
            break;
        }
    }
    if (event->modifiers().testFlag(Qt::ControlModifier) && event->modifiers().testFlag(Qt::ShiftModifier)) {
        if (event->key() == Qt::Key_7) {
            toggleNumberList();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_8) {
            toggleBulletList();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_9) {
            toggleTodo();
            event->accept();
            return;
        }
    }

    if (event->key() == Qt::Key_Space && !textCursor().hasSelection()) {
        QTextCursor cursor = textCursor();
        const QTextBlock block = cursor.block();
        const QString before = block.text().left(cursor.positionInBlock());
        const QString prefix = before.trimmed();
        const int prefixStart = before.size() - prefix.size();
        // Leading indentation must not block the shortcut, and only the prefix
        // itself may be removed.
        if (!prefix.isEmpty() && before.mid(prefixStart) == prefix) {
            enum class Kind { None, H1, H2, H3, Bullet, Number, Todo, Fence, Quote, Rule };
            Kind kind = Kind::None;
            if (prefix == QLatin1String("#"))
                kind = Kind::H1;
            else if (prefix == QLatin1String("##"))
                kind = Kind::H2;
            else if (prefix == QLatin1String("###"))
                kind = Kind::H3;
            else if (prefix == QLatin1String("-") || prefix == QLatin1String("*"))
                kind = Kind::Bullet;
            else if (prefix == QLatin1String("1.")
                     && block.blockFormat().headingLevel() == 0)
                kind = Kind::Number;
            else if (prefix == QLatin1String("[ ]") || prefix == QLatin1String("[]"))
                kind = Kind::Todo;
            else if (prefix == QLatin1String("```"))
                kind = Kind::Fence;
            else if (prefix == QLatin1String(">"))
                kind = Kind::Quote;
            else if (prefix == QLatin1String("---"))
                kind = Kind::Rule;

            if (kind != Kind::None) {
                QTextCursor remove = cursor;
                remove.setPosition(block.position() + prefixStart);
                remove.setPosition(block.position() + before.size(), QTextCursor::KeepAnchor);
                remove.removeSelectedText();
                setTextCursor(remove);
                switch (kind) {
                case Kind::H1: setHeadingLevel(1); break;
                case Kind::H2: setHeadingLevel(2); break;
                case Kind::H3: setHeadingLevel(3); break;
                case Kind::Bullet: toggleBulletList(); break;
                case Kind::Number: toggleNumberList(); break;
                case Kind::Todo: toggleTodo(); break;
                case Kind::Fence:
                    m_codeBlockMode = !m_codeBlockMode;
                    applyCodeBlockFormat();
                    break;
                case Kind::Quote: applyQuoteFormat(true); break;
                case Kind::Rule: insertHorizontalRule(); break;
                case Kind::None: break;
                }
                return;
            }
        }
    }

    // Pressing Enter in a parent must insert the new sibling after its whole
    // subtree, otherwise the new block would be placed between the parent and
    // its children and silently re-parent them by indentation. The block is
    // inserted in one edit block so the fold visibility only runs after its
    // level is already correct.
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && !textCursor().hasSelection()) {
        const QTextBlock block = textCursor().block();
        if (isTodoBlock(block) && hasTodoChildren(block)) {
            // Enter anywhere in a parent adds a sibling after its subtree:
            // splitting the parent text would insert the new block before the
            // children and re-parent them by indentation.
            const qreal margin = std::max<qreal>(block.blockFormat().leftMargin(), TodoGutter);
            QTextBlock last = block;
            while (last.next().isValid() && todoLevel(last.next()) > todoLevel(block))
                last = last.next();
            QTextCursor cursor(last);
            cursor.movePosition(QTextCursor::EndOfBlock);
            cursor.beginEditBlock();
            cursor.insertBlock();
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.setHeadingLevel(0);
            blockFormat.setBackground(Qt::transparent);
            blockFormat.setLeftMargin(margin);
            blockFormat.setProperty(TodoCollapsedProperty, false);
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            QTextCharFormat fresh;
            fresh.setFontStrikeOut(false);
            fresh.setForeground(m_palette.ink);
            QTextCharFormat glyph;
            glyph.setForeground(QColor(0, 0, 0, 0));
            cursor.insertText(QStringLiteral("☐"), glyph);
            cursor.insertText(QStringLiteral(" "), fresh);
            cursor.endEditBlock();
            setTextCursor(cursor);
            event->accept();
            return;
        }
    }

    // Qt 6.8 drops a plain Enter in an empty paragraph right after its block
    // format was normalized, so an emptied line could never be followed by a
    // second blank line. Split empty plain paragraphs ourselves; lists,
    // quotes, code blocks, headings, todos and table cells keep Qt handling.
    const Qt::KeyboardModifiers enterBlockers = event->modifiers()
        & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    const bool plainEnter = (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && enterBlockers == Qt::NoModifier && !textCursor().hasSelection();
    bool manualPlainBlockInsert = false;
    if (plainEnter) {
        const QTextCursor cursor = textCursor();
        const QTextBlock block = cursor.block();
        manualPlainBlockInsert = cursor.currentTable() == nullptr
            && block.text().isEmpty() && !block.textList()
            && block.blockFormat().headingLevel() == 0
            && !isQuoteBlock(block) && !isCodeBlockFormat(block.blockFormat())
            && !isTodoBlock(block);
    }

    const QTextBlock beforeBlock = textCursor().block();
    const bool wasTodo = isTodoBlock(beforeBlock);
    const bool beforeRule = beforeBlock.text() == horizontalRuleText();
    const bool hadSelectionBefore = textCursor().hasSelection();
    const qreal todoMargin = textCursor().blockFormat().leftMargin();
    const bool wasCode = inCodeBlock();
    const bool wasQuote = inQuote();
    const bool pasteShortcut = (event->modifiers().testFlag(Qt::ControlModifier)
                                && event->key() == Qt::Key_V)
        || (event->modifiers().testFlag(Qt::ShiftModifier)
            && event->key() == Qt::Key_Insert);
    const QTextCursor beforeEditCursor = textCursor();
    const int editRangeStart = beforeEditCursor.selectionStart();
    const int editRangeEnd = beforeEditCursor.selectionEnd();
    const bool insertsText = !event->modifiers().testFlag(Qt::ControlModifier)
        && !event->modifiers().testFlag(Qt::AltModifier)
        && (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return
            || event->key() == Qt::Key_Enter
            || isSinglePrintableCodePoint(event->text()));
    const bool insertAutoSpace = insertsText && !event->text().isEmpty()
        && shouldInsertCjkLatinSpace(leadingCodePoint(event->text()));
    const bool textEditKey = !pasteShortcut
        && (insertsText || event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete
            || (event->modifiers().testFlag(Qt::ControlModifier)
                && event->key() == Qt::Key_X));
    const bool endActiveAnchorEdit = pasteShortcut
        || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
        || event->key() == Qt::Key_Escape || event->key() == Qt::Key_Tab
        || event->key() == Qt::Key_Backtab || event->key() == Qt::Key_Left
        || event->key() == Qt::Key_Right || event->key() == Qt::Key_Up
        || event->key() == Qt::Key_Down || event->key() == Qt::Key_Home
        || event->key() == Qt::Key_End
        || event->modifiers().testFlag(Qt::ControlModifier)
        || event->modifiers().testFlag(Qt::AltModifier)
        || beforeEditCursor.hasSelection();
    if (endActiveAnchorEdit) {
        m_anchorEditHref.clear();
        m_anchorEditAutoUrl = false;
    } else if (!m_anchorEditHref.isEmpty()) {
        const int position = beforeEditCursor.position();
        const QTextBlock block = beforeEditCursor.block();
        bool matches = false;
        if (position > block.position()) {
            QTextCursor previous(document());
            previous.setPosition(position);
            const QTextCharFormat format = previous.charFormat();
            matches = format.isAnchor()
                && (m_anchorEditAutoUrl || format.anchorHref() == m_anchorEditHref);
        }
        if (!matches) {
            m_anchorEditHref.clear();
            m_anchorEditAutoUrl = false;
        }
    }
    int editStart = editRangeStart;
    int editEnd = editRangeEnd;
    bool collapsedInsertion = false;
    int insertPosition = editRangeStart;
    if (!beforeEditCursor.hasSelection()) {
        const int position = beforeEditCursor.position();
        if (event->key() == Qt::Key_Backspace && position > 0) {
            editStart = position - 1;
            editEnd = position;
        } else if (event->key() == Qt::Key_Delete) {
            editStart = position;
            editEnd = position + 1;
        } else if (!(event->modifiers().testFlag(Qt::ControlModifier)
                     && event->key() == Qt::Key_X)) {
            editStart = position;
            editEnd = position;
            collapsedInsertion = insertsText;
            insertPosition = position;
        }
    }
    const QList<AnchorEditSnapshot> snapshots = textEditKey
        ? collectAnchorEditSnapshots(editStart, editEnd, collapsedInsertion, insertPosition)
        : QList<AnchorEditSnapshot>();
    if (textEditKey && beforeEditCursor.hasSelection() && !snapshots.isEmpty()) {
        for (const AnchorEditSnapshot &snapshot : snapshots) {
            const bool wholeAnchor = beforeEditCursor.selectionStart() <= snapshot.start
                && beforeEditCursor.selectionEnd() >= snapshot.end;
            if (!snapshot.autoUrl || wholeAnchor) {
                m_anchorEditHref = snapshot.href;
                m_anchorEditAutoUrl = snapshot.autoUrl;
                break;
            }
        }
    }
    const int oldCharCount = document()->characterCount();
    // Opening an undo block while the base class moves the cursor makes
    // QTextEdit's Up/Down miss wrapped line positions, so only keys that edit
    // text are grouped. Modified Enter/Return still runs the block-continuation
    // edits below; Tab/Backtab can reach the base editor outside todo/list items.
    const bool groupsEdits = textEditKey || pasteShortcut
        || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
        || event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab;
    QTextCursor keyGroup(document());
    if (groupsEdits)
        keyGroup.beginEditBlock();
    if (insertsText)
        preparePlainInputAfterLink();
    if (insertAutoSpace)
        insertPlainText(QStringLiteral(" "));
    if (manualPlainBlockInsert) {
        QTextCursor cursor = textCursor();
        const QTextBlockFormat blockFormat = cursor.blockFormat();
        cursor.insertBlock(blockFormat);
        setTextCursor(cursor);
        event->accept();
    } else {
        QTextEdit::keyPressEvent(event);
    }
    if (event->key() == Qt::Key_Right || event->key() == Qt::Key_Down
        || event->key() == Qt::Key_PageDown || event->key() == Qt::Key_End) {
        moveAcrossHiddenBlocks(true);
    } else if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Up
               || event->key() == Qt::Key_PageUp || event->key() == Qt::Key_Home) {
        moveAcrossHiddenBlocks(false);
    }
    if (textEditKey && !snapshots.isEmpty()) {
        synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
    }

    if (event->text() == QLatin1String("*")) {
        if (!tryInlineMarkdownAfterTyping(QStringLiteral("**"), [this] { toggleBold(); }))
            tryInlineMarkdownAfterTyping(QStringLiteral("*"), [this] { toggleItalic(); });
    } else if (event->text() == QLatin1String("~"))
        tryInlineMarkdownAfterTyping(QStringLiteral("~~"), [this] { toggleStrike(); });
    else if (event->text() == QLatin1String("`"))
        tryInlineMarkdownAfterTyping(QStringLiteral("`"), [this] { toggleInlineCode(); });

    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        // Qt already starts a clean body paragraph after a heading, so only the
        // block styles that must continue are re-applied here.
        if (wasTodo) {
            QTextCursor cursor = textCursor();
            QTextCharFormat glyph;
            glyph.setForeground(QColor(0, 0, 0, 0));
            QTextCharFormat fresh;
            fresh.setFontStrikeOut(false);
            fresh.setForeground(m_palette.ink);
            cursor.insertText(QStringLiteral("☐"), glyph);
            cursor.insertText(QStringLiteral(" "), fresh);
            QTextBlockFormat blockFormat = cursor.blockFormat();
            // The new item continues at the current item's level but always
            // keeps a fold gutter.
            blockFormat.setLeftMargin(std::max<qreal>(todoMargin, TodoGutter));
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            // A new item must not inherit the completed styling of the previous one.
            QTextCursor rest(cursor.block());
            rest.setPosition(cursor.block().position() + 1);
            rest.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            if (rest.hasSelection())
                rest.mergeCharFormat(fresh);
        }
        if (wasQuote) {
            // Continue the quote on the new paragraph.
            applyQuoteFormat(true);
        }
        if (wasCode && m_codeBlockMode) {
            applyCodeBlockFormat();
        } else {
            // A new paragraph should not inherit a code-block-like background
            // or highlight fill from the previous line.
            QTextCursor cursor = textCursor();
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.clearProperty(CodeBlockProperty);
            blockFormat.setBackground(Qt::transparent);
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            QTextCharFormat charFormat;
            charFormat.setBackground(Qt::transparent);
            if (wasCode) {
                charFormat.setFontFamilies(bodyFontFamilies());
                charFormat.setFontPointSize(m_baseFontPointSize);
                charFormat.setFontFixedPitch(false);
                charFormat.setForeground(m_palette.ink);
            }
            cursor.mergeCharFormat(charFormat);
        }
    }

    if (wasTodo || wasQuote || wasCode) {
        // Enter after a styled paragraph can inherit its line height; the
        // fresh paragraph always follows its own body line height.
        QTextCursor cursor = textCursor();
        QTextBlockFormat blockFormat = cursor.blockFormat();
        if (applyLineHeight(blockFormat))
            cursor.setBlockFormat(blockFormat);
    }

    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        // Qt may copy the previous character's link or inline-code format onto
        // the new paragraph. Normalize separators first, then clear both block
        // and typing formats so the next line starts as ordinary ink.
        normalizeInlineCodeSpaces();
        QTextCursor cursor = textCursor();
        if (!cursor.hasSelection() && cursor.block().text().isEmpty()) {
            auto withoutLink = [this](QTextCharFormat format) {
                format.setAnchor(false);
                format.setAnchorHref(QString());
                format.setFontUnderline(false);
                format.setForeground(m_palette.ink);
                format.clearProperty(InlineCodeSeparatorProperty);
                if (isCodeCharFormat(format)) {
                    format.setFontFamilies(bodyFontFamilies());
                    format.setFontPointSize(m_baseFontPointSize);
                    format.setFontFixedPitch(false);
                    format.setBackground(Qt::transparent);
                }
                return format;
            };
            bool cleared = false;
            QTextCharFormat blockFormat = cursor.blockCharFormat();
            if (blockFormat.isAnchor() || isCodeCharFormat(blockFormat)
                || blockFormat.hasProperty(InlineCodeSeparatorProperty)) {
                cursor.setBlockCharFormat(withoutLink(blockFormat));
                cleared = true;
            }
            if (cursor.charFormat().isAnchor() || isCodeCharFormat(cursor.charFormat())
                || cursor.charFormat().hasProperty(InlineCodeSeparatorProperty)) {
                const QTextCharFormat plain = withoutLink(cursor.charFormat());
                setCurrentCharFormat(plain);
                cleared = true;
            }
            if (cleared)
                setTextCursor(cursor);
        }
    }

    normalizeEmptyDocument();
    const QTextBlock afterBlock = textCursor().block();
    const bool roleChanged = isTodoBlock(afterBlock) != wasTodo
        || (afterBlock.text() == horizontalRuleText()) != beforeRule;
    const bool replacedSelection = hadSelectionBefore && !event->text().isEmpty();
    const bool structuralEdit = event->key() == Qt::Key_Return
        || event->key() == Qt::Key_Enter
        || event->key() == Qt::Key_Backspace
        || event->key() == Qt::Key_Delete
        || (event->modifiers().testFlag(Qt::ControlModifier)
            && event->key() == Qt::Key_X)
        || roleChanged || replacedSelection;
    if (structuralEdit)
        normalizeBlockLayout();
    applyTodoVisibility();
    updateSlashFilter();
    normalizeInlineCodeSpaces();
    if (groupsEdits)
        keyGroup.endEditBlock();
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        // QTextEdit processes Enter while the outer undo edit block is still
        // open and can reset the scrollbar; make the new caret line visible
        // again once the block is closed and layout is up to date.
        ensureCursorVisible();
    }
}

void NoteEditor::inputMethodEvent(QInputMethodEvent *event)
{
    if (isReadOnly()) {
        event->ignore();
        return;
    }
    clearInlineCodeSeparatorFormat();
    const QTextBlock beforeBlock = textCursor().block();
    const bool wasTodo = isTodoBlock(beforeBlock);
    const bool beforeRule = beforeBlock.text() == horizontalRuleText();
    const bool hadSelection = textCursor().hasSelection();
    const bool imeEdits = !event->preeditString().isEmpty()
        || !event->commitString().isEmpty();
    const QString commitString = event->commitString();
    const bool insertAutoSpace = imeEdits && !isReadOnly() && !hadSelection
        && !commitString.isEmpty()
        && shouldInsertCjkLatinSpace(leadingCodePoint(commitString));
    QTextCursor group(document());
    group.beginEditBlock();
    if (imeEdits)
        preparePlainInputAfterLink();
    const QTextCursor beforeEditCursor = textCursor();
    const int editRangeStart = beforeEditCursor.selectionStart();
    const int editRangeEnd = beforeEditCursor.selectionEnd();
    if (imeEdits) {
        if (hadSelection) {
            m_anchorEditHref.clear();
            m_anchorEditAutoUrl = false;
        } else if (!m_anchorEditHref.isEmpty()) {
            bool matches = false;
            if (editRangeStart > beforeEditCursor.block().position()) {
                QTextCursor previous(document());
                previous.setPosition(editRangeStart);
                const QTextCharFormat format = previous.charFormat();
                matches = format.isAnchor()
                    && (m_anchorEditAutoUrl || format.anchorHref() == m_anchorEditHref);
            }
            if (!matches) {
                m_anchorEditHref.clear();
                m_anchorEditAutoUrl = false;
            }
        }
    }
    const QList<AnchorEditSnapshot> snapshots = imeEdits
        ? collectAnchorEditSnapshots(editRangeStart, editRangeEnd, !hadSelection,
                                      editRangeStart)
        : QList<AnchorEditSnapshot>();
    if (imeEdits && hadSelection && !snapshots.isEmpty()) {
        for (const AnchorEditSnapshot &snapshot : snapshots) {
            const bool wholeAnchor = beforeEditCursor.selectionStart() <= snapshot.start
                && beforeEditCursor.selectionEnd() >= snapshot.end;
            if (!snapshot.autoUrl || wholeAnchor) {
                m_anchorEditHref = snapshot.href;
                m_anchorEditAutoUrl = snapshot.autoUrl;
                break;
            }
        }
    }
    const int oldCharCount = document()->characterCount();
    if (insertAutoSpace) {
        event->setCommitString(QStringLiteral(" ") + commitString,
                               event->replacementStart(), event->replacementLength());
    }
    QTextEdit::inputMethodEvent(event);
    if (imeEdits && !snapshots.isEmpty()) {
        synchronizeAnchorsAfterEdit(snapshots, editRangeStart, editRangeEnd, oldCharCount);
    }
    const QTextBlock afterBlock = textCursor().block();
    const bool roleChanged = isTodoBlock(afterBlock) != wasTodo
        || (afterBlock.text() == horizontalRuleText()) != beforeRule;
    if (hadSelection || roleChanged)
        normalizeBlockLayout();
    applyTodoVisibility();
    if (!commitString.isEmpty())
        normalizeInlineCodeSpaces();
    group.endEditBlock();
}

void NoteEditor::mousePressEvent(QMouseEvent *event)
{
    m_anchorEditHref.clear();
    m_anchorEditAutoUrl = false;
    closeSlashMenu();
    if (event->button() == Qt::LeftButton) {
        const QTextCursor cursor = cursorForPosition(event->pos());
        const QTextBlock block = cursor.block();
        if (isTodoBlock(block) && hasTodoChildren(block) && todoToggleRect(block).contains(event->pos())) {
            // Folding works in both modes: it changes what is shown, not the text.
            QTextCursor group(document());
            group.beginEditBlock();
            setTodoCollapsed(block, !isTodoCollapsed(block));
            applyTodoVisibility();
            group.endEditBlock();
            event->accept();
            return;
        }
        if (!isReadOnly()) {
            // Check the already selected image's handle first: part of the
            // handle extends past the image, where cursorForPosition() would
            // not report an image character.
            if (!m_selectedImage.isNull() && beginImageResize(event->pos())) {
                viewport()->update();
                event->accept();
                return;
            }
            const QTextCursor hit = imageCursorAt(event->pos());
            if (!hit.isNull()) {
                m_selectedImage = hit;
                m_imageCursor = hit; // the context menu acts on the same image
                beginImageResize(event->pos());
                viewport()->update();
                event->accept();
                return; // never start a text selection on an image
            }
            clearImageSelection();
        }
        if (isReadOnly()) {
            if (isTodoBlock(block)) {
                QTextCursor blockStart(block);
                const QRect rect = cursorRect(blockStart);
                if (event->pos().x() <= rect.left() + 24) {
                    toggleTodoAtBlock(block);
                    return;
                }
            }
            if (event->modifiers().testFlag(Qt::ControlModifier) && openAnchorAt(event->pos()))
                return;
            const QTextCursor clicked = cursorForPosition(event->pos());
            emit editRequested();
            if (!isReadOnly()) {
                // The first click after a view-mode window opens (for example
                // from the dock rail) both enters edit mode and places the
                // caret where the user clicked; blank space past a line maps
                // to that line's end and blank space below content to the end.
                setTextCursor(clicked);
                ensureCursorVisible();
                clearInlineCodeSeparatorFormat();
            }
            event->accept();
            return;
        }
        if (isTodoBlock(block)) {
            QTextCursor blockStart(block);
            const QRect rect = cursorRect(blockStart);
            if (event->pos().x() <= rect.left() + 24) {
                toggleTodoAtBlock(block);
                return;
            }
        }
        if (event->modifiers().testFlag(Qt::ControlModifier) && openAnchorAt(event->pos()))
            return;
    }
    QTextEdit::mousePressEvent(event);
    clearInlineCodeSeparatorFormat();
}

void NoteEditor::mouseMoveEvent(QMouseEvent *event)
{
    if (m_imageResizing && !m_selectedImage.isNull()) {
        const int delta = event->pos().x() - m_resizeOrigin.x();
        const qreal minWidth = std::max<qreal>(MinImageWidth, MinImageHeight * m_resizeAspect);
        const qreal maxHeight = std::max<qreal>(
            0, viewport()->height() - ImageEdgePadding - m_resizeStartTop);
        const int maxWidthByHeight = qRound(maxHeight * m_resizeAspect);
        const int maxWidthByViewport = std::max(
            0, qRound(viewport()->width() - ImageEdgePadding - m_resizeStartLeft));
        const qreal maxWidth = std::max(
            minWidth, std::min<qreal>(maxWidthByViewport, maxWidthByHeight));
        const qreal width = std::clamp<qreal>(m_resizeStartWidth + delta, minWidth, maxWidth);

        // Close the edit block after every move so Qt recomputes the image
        // line height immediately; an open block keeps the old baseline and
        // makes the image drift opposite to its selection frame. Joining the
        // previous block keeps the whole drag as one undo step.
        QTextCursor group = m_selectedImage;
        if (m_resizeEditStarted)
            group.joinPreviousEditBlock();
        else
            group.beginEditBlock();
        // The aspect ratio is locked so a drag can never distort the picture.
        applyImageSize(width, std::max<qreal>(MinImageHeight, width / std::max<qreal>(m_resizeAspect, 0.01)));
        group.endEditBlock();
        m_resizeEditStarted = true;
        viewport()->update();
        event->accept();
        return;
    }
    if (!isReadOnly() && !m_selectedImage.isNull()) {
        if (imageResizeHandleAt(event->pos())) {
            viewport()->setCursor(Qt::SizeFDiagCursor);
            event->accept();
            return;
        }
        // Restore the editor's own cursor, but never override it while the
        // pointer is outside the handle.
        if (viewport()->cursor().shape() == Qt::SizeFDiagCursor)
            viewport()->unsetCursor();
    }
    QTextEdit::mouseMoveEvent(event);
}

void NoteEditor::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_imageResizing) {
        m_imageResizing = false;
        m_resizeEditStarted = false;
        viewport()->update();
        event->accept();
        return;
    }
    QTextEdit::mouseReleaseEvent(event);
}

bool NoteEditor::openAnchorAt(const QPoint &position)
{
    const QString anchor = anchorAt(position);
    if (anchor.isEmpty())
        return false;
    const QUrl url(anchor);
    if (!isSafeLinkUrl(url)) {
        qWarning() << "DNote: refusing to open link with scheme" << url.scheme();
        return false;
    }
    QDesktopServices::openUrl(url);
    return true;
}

QTextCursor NoteEditor::imageCursorAt(const QPoint &position)
{
    const QTextCursor hit = cursorForPosition(position);
    // QTextCursor::charFormat() reads the character before the cursor, and
    // cursorForPosition() may land either on the image or one past it, so
    // probe both candidates with a one-character selection.
    for (int delta : {0, -1}) {
        QTextCursor candidate = hit;
        if (delta != 0 && !candidate.movePosition(QTextCursor::Left))
            continue;
        QTextCursor probe = candidate;
        if (!probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
            continue;
        if (probe.charFormat().isImageFormat())
            return candidate;
    }
    return QTextCursor();
}

bool NoteEditor::imageIsBlockLevel(const QTextCursor &imageCursor) const
{
    if (imageCursor.isNull())
        return false;
    QTextCursor after = imageCursor;
    if (!after.movePosition(QTextCursor::Right))
        return false;
    QTextCursor blockCursor(after.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    const QString raw = blockCursor.selectedText();
    if (raw.count(QChar::ObjectReplacementCharacter) != 1)
        return false;
    QString text = raw;
    text.remove(QChar::ObjectReplacementCharacter);
    return text.trimmed().isEmpty();
}

QRect NoteEditor::imageRectAt(const QTextCursor &imageCursor) const
{
    if (imageCursor.isNull())
        return QRect();
    QTextCursor probe = imageCursor;
    if (!probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return QRect();
    const QTextImageFormat format = probe.charFormat().toImageFormat();
    if (!format.isValid())
        return QRect();

    qreal width = format.width();
    qreal height = format.height();
    if (width <= 0 || height <= 0) {
        const QImage image(QUrl(format.name()).toLocalFile());
        width = image.width();
        height = image.height();
    }
    if (width <= 0 || height <= 0)
        return QRect();

    // The cursor that points at the image sits before it. For a block-level
    // image the after-cursor gives the right edge; for an inline image the
    // before-cursor is the reliable left/top anchor even when text wraps.
    if (!imageIsBlockLevel(imageCursor)) {
        const QRect line = cursorRect(imageCursor);
        if (!line.isValid())
            return QRect();
        return QRect(line.left(), line.top(), qRound(width), qRound(height));
    }
    QTextCursor after = imageCursor;
    if (!after.movePosition(QTextCursor::Right))
        return QRect();
    const QRect line = cursorRect(after);
    if (!line.isValid())
        return QRect();
    return QRect(line.left() - qRound(width), line.top(), qRound(width), qRound(height));
}

bool NoteEditor::imageResizeHandleAt(const QPoint &position) const
{
    if (m_selectedImage.isNull())
        return false;
    const QRect rect = imageRectAt(m_selectedImage);
    return rect.isValid() && bottomRightHandleRect(rect).contains(position);
}

bool NoteEditor::beginImageResize(const QPoint &position)
{
    if (m_selectedImage.isNull())
        return false;
    const QRect rect = imageRectAt(m_selectedImage);
    if (!rect.isValid() || !bottomRightHandleRect(rect).contains(position))
        return false;
    m_resizeStartWidth = rect.width();
    m_resizeStartLeft = rect.left();
    m_resizeStartTop = rect.top();
    m_resizeAspect = rect.height() > 0 ? qreal(rect.width()) / rect.height() : 1.0;
    m_resizeOrigin = position;
    m_resizeEditStarted = false;
    m_imageResizing = true;
    return true;
}

void NoteEditor::applyImageSize(qreal width, qreal height)
{
    if (m_selectedImage.isNull())
        return;
    QTextCursor cursor = m_selectedImage;
    if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return;
    QTextImageFormat format = cursor.charFormat().toImageFormat();
    if (!format.isValid())
        return;
    format.setWidth(qRound(width));
    format.setHeight(qRound(height));
    cursor.setCharFormat(format);
}

void NoteEditor::clearImageSelection()
{
    m_imageResizing = false;
    m_resizeEditStarted = false;
    if (m_selectedImage.isNull())
        return;
    m_selectedImage = QTextCursor();
    viewport()->update();
}

void NoteEditor::contextMenuEvent(QContextMenuEvent *event)
{
    m_imageCursor = imageCursorAt(event->pos());
    if (m_imageCursor.isNull()) {
        QTextEdit::contextMenuEvent(event);
        normalizeInlineCodeSpaces();
        return;
    }
    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 8px; padding: 5px; }"
        "QMenu::item { padding: 6px 18px 6px 10px; border-radius: 5px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"));
    QMenu *sizeMenu = menu.addMenu(QStringLiteral("图片宽度"));
    sizeMenu->setStyleSheet(menu.styleSheet());
    for (int percent : {25, 50, 75, 100}) {
        QAction *action = sizeMenu->addAction(QStringLiteral("%1%").arg(percent));
        connect(action, &QAction::triggered, this, [this, percent] { setImageWidth(percent); });
    }
    menu.addSeparator();
    QAction *replace = menu.addAction(QStringLiteral("替换图片..."));
    connect(replace, &QAction::triggered, this, &NoteEditor::imageReplaceRequested);
    QAction *remove = menu.addAction(QStringLiteral("删除图片"));
    connect(remove, &QAction::triggered, this, [this] {
        if (m_imageCursor.isNull())
            return;
        QTextCursor cursor = m_imageCursor;
        if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
            return;
        cursor.removeSelectedText();
        normalizeEmptyDocument();
        // The file stays on disk until the window closes, so undo still works.
    });
    menu.exec(event->globalPos());
}

QMimeData *NoteEditor::createMimeDataFromSelection() const
{
    // Qt lazily renders its private selection object even after setText().
    // Materialize the formats once so all consumers see the same payload.
    QScopedPointer<QMimeData> original(QTextEdit::createMimeDataFromSelection());
    auto *data = new QMimeData;
    for (const QString &type : original->formats())
        data->setData(type, original->data(type));
    const QTextCursor selection = textCursor();
    if (!selection.hasComplexSelection()) {
        QStringList lines;
        for (QTextBlock block = document()->findBlock(selection.selectionStart());
             block.isValid() && block.position() <= selection.selectionEnd(); block = block.next()) {
            const int start = std::max(0, selection.selectionStart() - block.position());
            const int end = std::min(int(block.text().size()), selection.selectionEnd() - block.position());
            QString line = block.text().mid(start, end - start);
            // HTML editors represent an empty paragraph with one placeholder BR.
            if (block.text() == QString(QChar::LineSeparator))
                line.clear();
            lines.append(line.replace(QChar::LineSeparator, QLatin1Char('\n'))
                             .replace(QChar::Nbsp, QLatin1Char(' ')));
        }
        data->setText(lines.join(QLatin1Char('\n')));
    }
    if (data->hasHtml()) {
        QString html = data->html();
        // Scope layout changes to block styles. Code and other text stay literal.
        static const QRegularExpression blocks(QStringLiteral(R"re(<(?:p|h[1-6]|li|pre) style="[^"]*")re"));
        static const QRegularExpression layout(
            QStringLiteral(R"((?:margin-(?:top|bottom)|line-height|-qt-line-height-type):[^;"]*;)"));
        auto matches = blocks.globalMatch(html);
        QString compact;
        qsizetype offset = 0;
        while (matches.hasNext()) {
            const auto match = matches.next();
            compact += html.mid(offset, match.capturedStart() - offset);
            QString tag = match.captured();
            tag.remove(layout);
            tag.insert(tag.size() - 1, QStringLiteral("margin-top:0;margin-bottom:0;"));
            compact += tag;
            offset = match.capturedEnd();
        }
        data->setHtml(compact + html.mid(offset));
    }
    return data;
}

void NoteEditor::insertFromMimeData(const QMimeData *source)
{
    if (source->hasImage()) {
        const QImage image = qvariant_cast<QImage>(source->imageData());
        if (!image.isNull()) {
            emit imagePasted(image);
            return;
        }
    }
    if (source->hasUrls()) {
        bool inserted = false;
        for (const QUrl &url : source->urls()) {
            if (!url.isLocalFile())
                continue;
            const QString path = url.toLocalFile();
            const QString suffix = QFileInfo(path).suffix().toLower();
            if (suffix == QLatin1String("png") || suffix == QLatin1String("jpg")
                || suffix == QLatin1String("jpeg") || suffix == QLatin1String("webp")
                || suffix == QLatin1String("gif")) {
                emit imageFileRequested(path); // every dropped image, not just the first
                inserted = true;
            }
        }
        if (inserted)
            return;
    }
    const auto insertWithLineHeights = [this](const QMimeData *mime) {
        QTextCursor edit(document());
        edit.beginEditBlock();
        preparePlainInputAfterLink();
        QTextEdit::insertFromMimeData(mime);
        normalizeBlockLayout();
        normalizeInlineCodeSpaces();
        edit.endEditBlock();
    };
    const auto insertPlainTextWithLinks = [this](const QMimeData *mime) {
        QTextCursor edit(document());
        edit.beginEditBlock();
        const int rangeStart = textCursor().selectionStart();
        const QTextCharFormat formatBefore = currentCharFormat();
        const bool targetCode = inCodeBlock();
        preparePlainInputAfterLink();
        QTextEdit::insertFromMimeData(mime);
        const int rangeEnd = textCursor().position();
        if (!targetCode) {
            const bool linked = linkifyRange(document(), rangeStart, rangeEnd, m_palette.link);
            if (linked || formatBefore.isAnchor()) {
                QTextCharFormat desired = formatBefore;
                if (desired.isAnchor()) {
                    desired.setAnchor(false);
                    desired.setAnchorHref(QString());
                    desired.setFontUnderline(false);
                    desired.setForeground(m_palette.ink);
                }
                setCurrentCharFormat(desired);
            }
        }
        normalizeBlockLayout();
        applyTodoVisibility();
        normalizeInlineCodeSpaces();
        edit.endEditBlock();
    };
    // External Markdown source may arrive together with styled HTML/RTF.
    // Strip those formats by converting the plain-text Markdown directly so
    // the editor does not take the rich-text paste path first.
    if (source->hasText() && !inCodeBlock() && looksLikeMarkdown(source->text())) {
        insertMarkdownText(source->text());
        return;
    }
    if (source->hasHtml()) {
        // Rich-text paste: drop scripts, embedded objects and unsafe protocols.
        QMimeData sanitized;
        sanitized.setHtml(sanitizeHtml(source->html()));
        if (source->hasText())
            sanitized.setText(source->text());
        insertWithLineHeights(&sanitized);
        return;
    }
    if (source->hasText() && !inCodeBlock()) {
        QString label;
        QString href;
        if (pastedLinkTarget(source->text(), &label, &href)) {
            insertPastedLink(label, href);
            return;
        }
    }
    insertPlainTextWithLinks(source);
}

void NoteEditor::insertPastedLink(const QString &label, const QString &href)
{
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    // insertText replaces a selection in the same edit operation, keeping the
    // whole selection replacement as one undo step.
    QTextCharFormat format = cursor.charFormat();
    format.merge(linkCharFormat(href, m_palette.link));
    cursor.insertText(label, format);
    setTextCursor(cursor);

    // The next typed character must not inherit the anchor.
    resetLinkCharFormat();

    normalizeBlockLayout();
    applyTodoVisibility();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
}

void NoteEditor::loadMarkdown(const QString &markdown)
{
    m_imageCursor = QTextCursor();
    clearImageSelection();
    m_appliedFontFamily.clear();
    if (markdown.trimmed().isEmpty()) {
        m_legacyLayout = false;
        runCleanDocumentTransaction([this] { clear(); });
        return;
    }
    runCleanDocumentTransaction([this, &markdown] {
        clear();
        QTextCursor cursor = textCursor();
        cursor.movePosition(QTextCursor::Start);
        setTextCursor(cursor);
        insertMarkdownText(markdown);
    });
    applyTodoVisibility();
    refreshTablePalette();
    document()->clearUndoRedoStacks();
    document()->setModified(false);
}

void NoteEditor::replaceSelectionWithMarkdown(const QString &markdown)
{
    QTextCursor cursor = textCursor();
    if (!cursor.hasSelection() || markdown.trimmed().isEmpty())
        return;
    cursor.beginEditBlock();
    cursor.removeSelectedText();
    setTextCursor(cursor);
    insertMarkdownText(markdown);
    cursor.endEditBlock();
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
}

void NoteEditor::insertMarkdownText(const QString &text)
{
    static const QRegularExpression numberPrefix(QStringLiteral("^\\d+\\. "));
    static const QRegularExpression headingPrefix(QStringLiteral("^(#{1,6})\\s+"));

    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();

    const QStringList lines = text.split(QLatin1Char('\n'));
    bool inFence = false;
    bool first = true;
    bool reuseCursorBlock = false;
    for (int index = 0; index < lines.size(); ++index) {
        const QString &raw = lines.at(index);
        const QString line = raw.trimmed();
        if (line.isEmpty() && !inFence)
            continue; // a blank line separates blocks; it is not a paragraph
        if (line.startsWith(QStringLiteral("```"))) {
            inFence = !inFence;
            continue; // the fence line itself produces no paragraph
        }
        if (!inFence && index + 1 < lines.size() && line.contains(QLatin1Char('|'))
            && isMarkdownTableSeparator(lines.at(index + 1))) {
            if (!first)
                cursor.movePosition(QTextCursor::EndOfBlock);
            first = false;
            if (insertMarkdownTable(lines, index, cursor)) {
                reuseCursorBlock = true;
                continue;
            }
        }

        if (!first && !(reuseCursorBlock && cursor.block().text().isEmpty())) {
            // Start each Markdown block with a neutral character format so a
            // link/underline from the previous line does not leak into the
            // next paragraph or list item's block format.
            cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
        }
        reuseCursorBlock = false;
        first = false;

        MarkdownBlock kind = MarkdownBlock::Body;
        QString content = raw;
        bool todoChecked = false;
        if (inFence) {
            kind = MarkdownBlock::Code;
        } else if (const QRegularExpressionMatch match = headingPrefix.match(line); match.hasMatch()) {
            // The editor models three heading levels; deeper ones use the deepest.
            const int level = match.captured(1).size();
            kind = level <= 1 ? MarkdownBlock::Heading1
                              : level == 2 ? MarkdownBlock::Heading2 : MarkdownBlock::Heading3;
            content = line.mid(match.capturedLength());
        } else if (line.startsWith(QStringLiteral("- [ ] ")) || line.startsWith(QStringLiteral("* [ ] "))
                   || line.startsWith(QStringLiteral("- [x] ")) || line.startsWith(QStringLiteral("* [x] "))
                   || line.startsWith(QStringLiteral("- [X] ")) || line.startsWith(QStringLiteral("* [X] "))) {
            kind = MarkdownBlock::Todo;
            todoChecked = line.contains(QStringLiteral("[x] "))
                || line.contains(QStringLiteral("[X] "));
            content = line.mid(6);
        } else if (line.startsWith(QStringLiteral("- ")) || line.startsWith(QStringLiteral("* "))
                   || line.startsWith(QStringLiteral("+ "))) {
            kind = MarkdownBlock::Bullet;
            content = line.mid(2);
        } else if (const QRegularExpressionMatch match = numberPrefix.match(line); match.hasMatch()) {
            kind = MarkdownBlock::Number;
            content = line.mid(match.capturedLength());
        } else if (line.startsWith(QStringLiteral("[ ] ")) || line.startsWith(QStringLiteral("[x] "))
                   || line.startsWith(QStringLiteral("[X] "))) {
            kind = MarkdownBlock::Todo;
            todoChecked = line.startsWith(QStringLiteral("[x] "))
                || line.startsWith(QStringLiteral("[X] "));
            content = line.mid(4);
        } else if (line.startsWith(QStringLiteral("> "))) {
            kind = MarkdownBlock::Quote;
            content = line.mid(2);
        } else if (line == QStringLiteral("---") || line == QStringLiteral("***")) {
            kind = MarkdownBlock::Rule;
            content.clear();
        }

        // Link/underline formats from the previous line must not leak into the
        // next list item or paragraph through the cursor's current format.
        QTextCharFormat neutral;
        cursor.setCharFormat(neutral);
        applyMarkdownBlock(cursor, kind, m_baseFontPointSize);

        QTextCharFormat base;
        base.setFontFamilies(bodyFontFamilies());
        base.setFontPointSize(m_baseFontPointSize);
        base.setForeground(m_palette.ink);
        switch (kind) {
        case MarkdownBlock::Heading1:
            base.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale1));
            base.setFontWeight(QFont::Bold);
            break;
        case MarkdownBlock::Heading2:
            base.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale2));
            base.setFontWeight(QFont::Bold);
            break;
        case MarkdownBlock::Heading3:
            base.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale3));
            base.setFontWeight(QFont::Bold);
            break;
        case MarkdownBlock::Code:
            base.setFontFamilies(Theme::codeFontFamilies());
            base.setFontPointSize(CodeBlockPointSize);
            base.setFontFixedPitch(true);
            break;
        default:
            break;
        }

        if (kind == MarkdownBlock::Code) {
            cursor.insertText(content, base); // code is literal, no inline marks
        } else if (kind == MarkdownBlock::Rule) {
            QTextCharFormat rule = base;
            rule.setForeground(QColor(0, 0, 0, 0));
            cursor.insertText(horizontalRuleText(), rule);
        } else {
            if (kind == MarkdownBlock::Todo) {
                QTextCharFormat glyph = base;
                glyph.setForeground(QColor(0, 0, 0, 0));
                cursor.insertText(todoChecked ? QStringLiteral("☑") : QStringLiteral("☐"), glyph);
                cursor.insertText(QStringLiteral(" "), base);
                // Pasted checklists need the same gutter as typed ones.
                QTextBlockFormat todoFormat = cursor.blockFormat();
                todoFormat.setLeftMargin(std::max<qreal>(todoFormat.leftMargin(), TodoGutter));
                applyLineHeight(todoFormat);
                cursor.setBlockFormat(todoFormat);
            }
            insertMarkdownInline(cursor, content, base);
        }
    }

    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    setTextCursor(cursor);
    normalizeEmptyDocument();
}

bool NoteEditor::insertMarkdownTable(const QStringList &lines, int &index, QTextCursor &cursor)
{
    const QStringList header = splitMarkdownTableRow(lines.at(index));
    const QStringList separators = splitMarkdownTableRow(lines.at(index + 1));
    if (header.isEmpty())
        return false;

    if (cursor.hasSelection())
        cursor.removeSelectedText();
    if (!cursor.block().text().isEmpty())
        cursor.movePosition(QTextCursor::EndOfBlock);

    QList<QStringList> rows;
    int next = index + 2;
    while (next < lines.size()) {
        const QString line = lines.at(next).trimmed();
        if (line.isEmpty() || !line.contains(QLatin1Char('|')))
            break;
        rows.append(splitMarkdownTableRow(line));
        ++next;
    }

    int columns = header.size();
    for (const QStringList &row : rows)
        columns = std::max(columns, int(row.size()));
    columns = std::min(columns, 12);
    if (columns <= 0)
        return false;

    QTextTableFormat format;
    format.setBorder(1);
    format.setBorderBrush(m_palette.separator);
    format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    format.setBorderCollapse(true);
    format.setCellPadding(0);
    format.setCellSpacing(0);
    format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    format.setHeaderRowCount(1);
    QTextTable *table = cursor.insertTable(rows.size() + 1, columns, format);

    auto fillCell = [this, table, &separators](int row, int column, const QString &value, bool) {
        const QTextTableCell cell = table->cellAt(row, column);
        QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
        applyTableCellFormat(cellFormat, m_palette.separator);
        table->cellAt(row, column).setFormat(cellFormat);

        QTextCursor cellCursor = cell.firstCursorPosition();
        QTextBlockFormat blockFormat = cellCursor.blockFormat();
        blockFormat.setAlignment(column < separators.size()
                                     ? markdownColumnAlignment(separators.at(column))
                                     : Qt::AlignLeft);
        applyLineHeight(blockFormat);
        cellCursor.setBlockFormat(blockFormat);

        QTextCharFormat charFormat;
        charFormat.setFontPointSize(m_baseFontPointSize);
        charFormat.setFontFamilies(bodyFontFamilies());
        charFormat.setFontWeight(QFont::Normal);
        charFormat.setForeground(m_palette.ink);
        insertMarkdownInline(cellCursor, value, charFormat);
    };

    for (int column = 0; column < columns; ++column)
        fillCell(0, column, header.value(column), true);
    for (int row = 0; row < rows.size(); ++row) {
        for (int column = 0; column < columns; ++column)
            fillCell(row + 1, column, rows.at(row).value(column), false);
    }
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);

    QTextCursor after(document());
    after.setPosition(std::min(table->lastPosition() + 1, document()->characterCount() - 1));
    if (!after.atEnd())
        after.movePosition(QTextCursor::StartOfBlock);
    QTextBlockFormat afterFormat = after.blockFormat();
    if (applyLineHeight(afterFormat))
        after.setBlockFormat(afterFormat);
    cursor = after;
    index = next - 1;
    return true;
}

void NoteEditor::insertMarkdownInline(QTextCursor &cursor, const QString &text,
                                      const QTextCharFormat &base)
{
    static const QRegularExpression pattern(QStringLiteral(
        "(\\*\\*(.+?)\\*\\*)"                      // 1,2 bold
        "|(\\*(.+?)\\*)"                           // 3,4 italic
        "|(~~(.+?)~~)"                             // 5,6 strikethrough
        "|(`([^`\\n]+)`)"                          // 7,8 inline code
        "|(\\[([^\\]\\n]+)\\]\\(([^)\\n]+)\\))")); // 9,10,11 link

    int offset = 0;
    auto matches = pattern.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        if (match.capturedStart() > offset) {
            insertTextWithLinks(cursor, text.mid(offset, match.capturedStart() - offset), base);
        }

        QTextCharFormat format = base;
        if (!match.captured(2).isEmpty()) {
            format.setFontWeight(QFont::Bold);
            insertTextWithLinks(cursor, match.captured(2), format);
        } else if (!match.captured(4).isEmpty()) {
            format.setFontItalic(true);
            insertTextWithLinks(cursor, match.captured(4), format);
        } else if (!match.captured(6).isEmpty()) {
            format.setFontStrikeOut(true);
            insertTextWithLinks(cursor, match.captured(6), format);
        } else if (!match.captured(8).isEmpty()) {
            format.setFontFamilies(Theme::codeFontFamilies());
            format.setFontPointSize(m_baseFontPointSize);
            format.setFontFixedPitch(true);
            format.setBackground(QColor(0, 0, 0, 1));
            cursor.insertText(match.captured(8), format);
        } else if (!match.captured(10).isEmpty()) {
            const QUrl url(match.captured(11));
            if (isSafeLinkUrl(url)) {
                format.merge(linkCharFormat(url.toString(), m_palette.link));
                cursor.insertText(match.captured(10), format);
            } else {
                cursor.insertText(match.captured(0), base); // unsafe scheme stays literal
            }
        }
        offset = match.capturedEnd();
    }
    if (offset < text.size())
        insertTextWithLinks(cursor, text.mid(offset), base);
}

void NoteEditor::insertTextWithLinks(QTextCursor &cursor, const QString &text,
                                     const QTextCharFormat &base)
{
    if (text.isEmpty())
        return;
    const QList<LinkSpan> spans = linkSpansInText(text);
    if (spans.isEmpty()) {
        cursor.insertText(text, base);
        return;
    }
    int offset = 0;
    for (const LinkSpan &span : spans) {
        if (span.start > offset)
            cursor.insertText(text.mid(offset, span.start - offset), base);
        QTextCharFormat format = base;
        format.merge(linkCharFormat(span.href, m_palette.link));
        cursor.insertText(text.mid(span.start, span.length), format);
        offset = span.start + span.length;
    }
    if (offset < text.size())
        cursor.insertText(text.mid(offset), base);
}

bool NoteEditor::canInsertFromMimeData(const QMimeData *source) const
{
    return source->hasImage() || source->hasUrls() || QTextEdit::canInsertFromMimeData(source);
}
