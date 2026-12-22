#include "memory/MemoryQuery.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace {

bool isCjk(QChar ch)
{
    const ushort value = ch.unicode();
    return (value >= 0x3400 && value <= 0x4dbf)
        || (value >= 0x4e00 && value <= 0x9fff)
        || (value >= 0xf900 && value <= 0xfaff);
}

bool isWordSymbol(QChar ch)
{
    return ch == QLatin1Char('+') || ch == QLatin1Char('#') || ch == QLatin1Char('_');
}

bool isStopSingleCjk(const QString &token)
{
    static const QSet<QChar> stops = {
        QChar(0x6211), QChar(0x4f60), QChar(0x4ed6), QChar(0x5979), QChar(0x5b83), // 我你他她它
        QChar(0x7684), QChar(0x4e86), QChar(0x548c), QChar(0x662f), QChar(0x5728), // 的了和是在
        QChar(0x6709), QChar(0x5c31), QChar(0x4e0d), QChar(0x4e5f), QChar(0x90fd), // 有就不也都
        QChar(0x5f88), QChar(0x8fd9), QChar(0x90a3),                                 // 很这那
        QChar(0x4e8b), QChar(0x8bb2), QChar(0x8bf4), QChar(0x770b),                 // 事讲说看
    };
    return token.size() == 1 && isCjk(token.at(0)) && stops.contains(token.at(0));
}

void appendUnique(QStringList *tokens, QSet<QString> *seen, const QString &token)
{
    if (token.isEmpty() || seen->contains(token))
        return;
    seen->insert(token);
    tokens->append(token);
}

QStringList tokenize(const QString &text, bool forIndex)
{
    const QString lower = text.toLower();
    QStringList tokens;
    QSet<QString> seen;
    QString latin;
    auto flushLatin = [&]() {
        while (latin.endsWith(QLatin1Char('.')) || latin.endsWith(QLatin1Char('-')))
            latin.chop(1);
        bool hasAlnum = false;
        for (const QChar ch : latin) {
            if (ch.isLetterOrNumber()) {
                hasAlnum = true;
                break;
            }
        }
        if (hasAlnum)
            appendUnique(&tokens, &seen, latin);
        latin.clear();
    };
    for (int i = 0; i < lower.size();) {
        const QChar ch = lower.at(i);
        if (isCjk(ch)) {
            flushLatin();
            int end = i;
            while (end < lower.size() && isCjk(lower.at(end)))
                ++end;
            const QString run = lower.mid(i, end - i);
            if (run.size() == 1) {
                appendUnique(&tokens, &seen, run);
            } else {
                if (forIndex) {
                    for (int index = 0; index < run.size(); ++index)
                        appendUnique(&tokens, &seen, run.mid(index, 1));
                }
                for (int index = 0; index + 1 < run.size(); ++index)
                    appendUnique(&tokens, &seen, run.mid(index, 2));
            }
            i = end;
            continue;
        }
        if (ch.isLetterOrNumber() || isWordSymbol(ch)
            || ((ch == QLatin1Char('.') || ch == QLatin1Char('-')) && !latin.isEmpty())) {
            latin.append(ch);
            ++i;
            continue;
        }
        flushLatin();
        ++i;
    }
    flushLatin();
    if (!forIndex) {
        QStringList filtered;
        for (const QString &token : tokens) {
            if (!isStopSingleCjk(token))
                filtered.append(token);
        }
        tokens = filtered;
    }
    return tokens;
}

bool resolveMonthDay(int month, int day, const QDate &today, QDate *date)
{
    const QDate current(today.year(), month, day);
    if (!current.isValid())
        return false;
    if (current <= today) {
        *date = current;
        return true;
    }
    const QDate previous(today.year() - 1, month, day);
    if (!previous.isValid()) {
        *date = current;
        return true;
    }
    const qint64 forward = today.daysTo(current);
    const qint64 backward = previous.daysTo(today);
    *date = forward <= backward ? current : previous;
    return true;
}

bool resolveMonthDayRange(int month1, int day1, int month2, int day2, const QDate &today,
                          QDate *from, QDate *to)
{
    auto build = [&](int year, QDate *start, QDate *end) {
        QDate first(year, month1, day1);
        QDate second(year, month2, day2);
        if (!first.isValid() || !second.isValid())
            return false;
        if (second < first)
            second = QDate(year + 1, month2, day2);
        if (!second.isValid())
            return false;
        *start = first;
        *end = second;
        return true;
    };
    int year = today.year();
    QDate start;
    QDate end;
    if (!build(year, &start, &end))
        return false;
    if (end > today) {
        --year;
        if (!build(year, &start, &end))
            return false;
    }
    *from = start;
    *to = end;
    return true;
}

bool resolveDayRange(int day1, int day2, const QDate &today, QDate *from, QDate *to)
{
    auto build = [&](int year, int month, QDate *start, QDate *end) {
        QDate first(year, month, day1);
        QDate second(year, month, day2);
        if (!first.isValid() || !second.isValid())
            return false;
        if (second < first)
            second = QDate(year, month + 1, day2);
        if (!second.isValid())
            return false;
        *start = first;
        *end = second;
        return true;
    };
    int year = today.year();
    int month = today.month();
    QDate start;
    QDate end;
    if (!build(year, month, &start, &end))
        return false;
    if (end > today) {
        const QDate previousMonth = QDate(year, month, 1).addDays(-1);
        year = previousMonth.year();
        month = previousMonth.month();
        if (!build(year, month, &start, &end))
            return false;
    }
    *from = start;
    *to = end;
    return true;
}

bool tryDateRanges(const QString &input, const QDate &today, QDate *from, QDate *to,
                   QString *working)
{
    auto accept = [&](const QRegularExpressionMatch &match, const QDate &first,
                      const QDate &second) {
        if (!first.isValid() || !second.isValid())
            return false;
        *from = std::min(first, second);
        *to = std::max(first, second);
        *working = input;
        working->replace(match.capturedStart(), match.capturedLength(), QStringLiteral(" "));
        return true;
    };

    static const QRegularExpression fullRange(QStringLiteral(
        "(20\\d{2})\\s*[-/.年]\\s*(\\d{1,2})\\s*[-/.月]\\s*(\\d{1,2})\\s*[日号]?\\s*"
        "(?:到|至|~|～|—|–|-)\\s*"
        "(20\\d{2})\\s*[-/.年]\\s*(\\d{1,2})\\s*[-/.月]\\s*(\\d{1,2})\\s*[日号]?"));
    QRegularExpressionMatch match = fullRange.match(input);
    if (match.hasMatch()) {
        const QDate first(match.captured(1).toInt(), match.captured(2).toInt(),
                          match.captured(3).toInt());
        const QDate second(match.captured(4).toInt(), match.captured(5).toInt(),
                           match.captured(6).toInt());
        if (accept(match, first, second))
            return true;
    }

    auto startYearRange = [&](const QRegularExpression &pattern, bool secondHasMonth,
                              bool monthOnlySecond) {
        const QRegularExpressionMatch m = pattern.match(input);
        if (!m.hasMatch())
            return false;
        const int year = m.captured(1).toInt();
        const int month1 = m.captured(2).toInt();
        const int day1 = m.captured(3).toInt();
        int month2 = month1;
        int day2 = day1;
        if (monthOnlySecond) {
            month2 = m.captured(4).toInt();
            day2 = m.captured(5).toInt();
        } else if (secondHasMonth) {
            month2 = m.captured(4).toInt();
            day2 = m.captured(5).toInt();
        } else {
            day2 = m.captured(4).toInt();
        }
        const QDate first(year, month1, day1);
        QDate second(year, month2, day2);
        if (second.isValid() && first.isValid() && second < first)
            second = QDate(year + 1, month2, day2);
        return accept(m, first, second);
    };

    static const QRegularExpression startYearMonth(QStringLiteral(
        "(20\\d{2})\\s*[-/.年]\\s*(\\d{1,2})\\s*[-/.月]\\s*(\\d{1,2})\\s*[日号]?\\s*"
        "(?:到|至|~|～|—|–|-)\\s*(\\d{1,2})\\s*月\\s*(\\d{1,2})\\s*[日号]?"));
    if (startYearRange(startYearMonth, true, true))
        return true;
    static const QRegularExpression startYearDash(QStringLiteral(
        "(20\\d{2})\\s*[-/.年]\\s*(\\d{1,2})\\s*[-/.月]\\s*(\\d{1,2})\\s*[日号]?\\s*"
        "(?:到|至|~|～|—|–|-)\\s*(\\d{1,2})\\s*[-/.]\\s*(\\d{1,2})(?!\\d)"));
    if (startYearRange(startYearDash, true, true))
        return true;
    static const QRegularExpression startYearDay(QStringLiteral(
        "(20\\d{2})\\s*[-/.年]\\s*(\\d{1,2})\\s*[-/.月]\\s*(\\d{1,2})\\s*[日号]?\\s*"
        "(?:到|至|~|～|—|–|-)\\s*(\\d{1,2})\\s*[日号]"));
    if (startYearRange(startYearDay, false, false))
        return true;

    auto monthDayRange = [&](const QRegularExpression &pattern, bool hasSecondMonth,
                             bool dayOnlySecond) {
        const QRegularExpressionMatch m = pattern.match(input);
        if (!m.hasMatch())
            return false;
        const int month1 = m.captured(1).toInt();
        const int day1 = m.captured(2).toInt();
        int month2 = month1;
        int day2 = day1;
        if (hasSecondMonth) {
            month2 = m.captured(3).toInt();
            day2 = m.captured(4).toInt();
        } else if (dayOnlySecond) {
            day2 = m.captured(3).toInt();
        } else {
            month2 = m.captured(3).toInt();
            day2 = m.captured(4).toInt();
        }
        QDate start;
        QDate end;
        if (!resolveMonthDayRange(month1, day1, month2, day2, today, &start, &end))
            return false;
        return accept(m, start, end);
    };
    static const QRegularExpression monthDayToMonthDay(QStringLiteral(
        "(?<![\\d年])(\\d{1,2})\\s*月\\s*(\\d{1,2})\\s*[日号]?\\s*(?:到|至|~|～|—|–|-)\\s*"
        "(\\d{1,2})\\s*月\\s*(\\d{1,2})\\s*[日号]?"));
    if (monthDayRange(monthDayToMonthDay, true, false))
        return true;
    static const QRegularExpression monthDayToDash(QStringLiteral(
        "(?<![\\d年])(\\d{1,2})\\s*月\\s*(\\d{1,2})\\s*[日号]?\\s*(?:到|至|~|～|—|–|-)\\s*"
        "(\\d{1,2})\\s*[-/.]\\s*(\\d{1,2})(?!\\d)"));
    if (monthDayRange(monthDayToDash, true, false))
        return true;
    static const QRegularExpression monthDayToDay(QStringLiteral(
        "(?<![\\d年])(\\d{1,2})\\s*月\\s*(\\d{1,2})\\s*[日号]?\\s*(?:到|至|~|～|—|–|-)\\s*"
        "(\\d{1,2})\\s*[日号]"));
    if (monthDayRange(monthDayToDay, false, true))
        return true;

    static const QRegularExpression dayRange(QStringLiteral(
        "(?<![\\d年月])(\\d{1,2})\\s*[日号]\\s*(?:到|至|~|～|—|–|-)\\s*(\\d{1,2})\\s*[日号]"));
    match = dayRange.match(input);
    if (match.hasMatch()) {
        if (resolveDayRange(match.captured(1).toInt(), match.captured(2).toInt(), today,
                            from, to)) {
            *working = input;
            working->replace(match.capturedStart(), match.capturedLength(), QStringLiteral(" "));
            return true;
        }
    }
    return false;
}

void extractAllRegexDates(const QRegularExpression &pattern, QString *working,
                          const QDate &today, bool monthDayOnly, QList<QDate> *dates)
{
    QRegularExpressionMatchIterator iterator = pattern.globalMatch(*working);
    QString result;
    int last = 0;
    bool changed = false;
    while (iterator.hasNext()) {
        const QRegularExpressionMatch match = iterator.next();
        result += working->mid(last, match.capturedStart() - last);
        last = match.capturedEnd();
        changed = true;
        QDate date;
        if (monthDayOnly) {
            if (resolveMonthDay(match.captured(1).toInt(), match.captured(2).toInt(), today,
                                &date)) {
                dates->append(date);
            }
        } else {
            date = QDate(match.captured(1).toInt(), match.captured(2).toInt(),
                         match.captured(3).toInt());
            if (date.isValid())
                dates->append(date);
        }
    }
    if (!changed)
        return;
    result += working->mid(last);
    *working = result;
}

bool extractRelativeDate(const QString &working, const QDate &today, QDate *from, QDate *to,
                         QString *matched)
{
    struct Phrase
    {
        const char *text;
        int fromDelta;
        int toDelta;
    };
    static const Phrase phrases[] = {
        {"大前天", -3, -3},
        {"前天", -2, -2},
        {"昨天", -1, -1},
        {"今天", 0, 0},
        {"明天", 1, 1},
        {"后天", 2, 2},
    };
    for (const Phrase &phrase : phrases) {
        const QString text = QString::fromUtf8(phrase.text);
        if (working.contains(text)) {
            *from = today.addDays(phrase.fromDelta);
            *to = today.addDays(phrase.toDelta);
            *matched = text;
            return true;
        }
    }
    const QRegularExpression recentPattern(QStringLiteral("最近\\s*(\\d+)\\s*天"));
    const QRegularExpressionMatch recent = recentPattern.match(working);
    if (recent.hasMatch()) {
        int days = recent.captured(1).toInt();
        days = qBound(1, days, 3660);
        *from = today.addDays(-(days - 1));
        *to = today;
        *matched = recent.captured(0);
        return true;
    }
    struct RangePhrase
    {
        QStringList texts;
        int kind;
    };
    static const QList<RangePhrase> ranges = {
        {{QStringLiteral("上周"), QStringLiteral("上星期")}, 1},
        {{QStringLiteral("本周"), QStringLiteral("这周"), QStringLiteral("这个星期")}, 2},
        {{QStringLiteral("上个月"), QStringLiteral("上月")}, 3},
        {{QStringLiteral("本月"), QStringLiteral("这个月")}, 4},
        {{QStringLiteral("去年")}, 5},
        {{QStringLiteral("今年")}, 6},
        {{QStringLiteral("前段时间")}, 7},
        {{QStringLiteral("前几天"), QStringLiteral("前阵子")}, 7},
    };
    for (const RangePhrase &range : ranges) {
        for (const QString &text : range.texts) {
            if (!working.contains(text))
                continue;
            switch (range.kind) {
            case 1: {
                const QDate monday = today.addDays(1 - today.dayOfWeek());
                *from = monday.addDays(-7);
                *to = monday.addDays(-1);
                break;
            }
            case 2:
                *from = today.addDays(1 - today.dayOfWeek());
                *to = today;
                break;
            case 3: {
                const QDate first(today.year(), today.month(), 1);
                const QDate last = first.addDays(-1);
                *from = QDate(last.year(), last.month(), 1);
                *to = last;
                break;
            }
            case 4:
                *from = QDate(today.year(), today.month(), 1);
                *to = today;
                break;
            case 5:
                *from = QDate(today.year() - 1, 1, 1);
                *to = QDate(today.year() - 1, 12, 31);
                break;
            case 6:
                *from = QDate(today.year(), 1, 1);
                *to = today;
                break;
            case 7:
                *from = today.addDays(text == QLatin1String("前段时间") ? -29 : -6);
                *to = today;
                break;
            default:
                break;
            }
            *matched = text;
            return true;
        }
    }
    return false;
}

QStringList splitKeywords(const QString &text)
{
    QStringList keywords;
    QString current;
    int currentType = 0; // 1 = CJK, 2 = Latin/digits/symbols
    auto flush = [&]() {
        const QString trimmed = current.trimmed();
        if (!trimmed.isEmpty() && !isStopSingleCjk(trimmed)) {
            bool hasContent = false;
            for (const QChar ch : trimmed) {
                if (ch.isLetterOrNumber() || isWordSymbol(ch)) {
                    hasContent = true;
                    break;
                }
            }
            if (hasContent)
                keywords.append(trimmed);
        }
        current.clear();
        currentType = 0;
    };
    for (int index = 0; index < text.size(); ++index) {
        const QChar ch = text.at(index);
        const bool connector = (ch == QLatin1Char('.') || ch == QLatin1Char('-'))
            && currentType == 2 && !current.isEmpty() && index + 1 < text.size()
            && text.at(index + 1).isLetterOrNumber();
        const bool sep = ch.isSpace()
            || ((ch.isPunct() || ch.isSymbol()) && !isWordSymbol(ch) && !connector);
        if (sep) {
            flush();
            continue;
        }
        const int type = isCjk(ch) ? 1 : 2;
        if (currentType != 0 && type != currentType)
            flush();
        currentType = type;
        current.append(ch);
    }
    flush();
    return keywords;
}

} // namespace

QStringList memorySearchTokens(const QString &text)
{
    return tokenize(text, false);
}

QStringList memoryIndexTokens(const QString &text)
{
    return tokenize(text, true);
}

QString memoryIndexTokenText(const QString &text)
{
    return memoryIndexTokens(text).join(QLatin1Char(' '));
}

MemoryQuery parseMemoryQuery(const QString &question, const QDate &today)
{
    MemoryQuery query;
    query.original = question;
    const QDate reference = today.isValid() ? today : QDate::currentDate();
    QString working = question;

    const bool hasRange =
        tryDateRanges(question, reference, &query.from, &query.to, &working);
    static const QRegularExpression dashDate(
        QStringLiteral("(20\\d{2})\\s*[-/.]\\s*(\\d{1,2})\\s*[-/.]\\s*(\\d{1,2})\\s*[日号]?"));
    static const QRegularExpression cnDate(
        QStringLiteral("(20\\d{2})\\s*年\\s*(\\d{1,2})\\s*月\\s*(\\d{1,2})\\s*[日号]?"));
    static const QRegularExpression monthDayDate(
        QStringLiteral("(?<!\\d)(\\d{1,2})\\s*月\\s*(\\d{1,2})\\s*[日号]?"));
    static const QRegularExpression slashMonthDay(
        QStringLiteral("(?<!\\d)(\\d{1,2})/(\\d{1,2})(?!\\d)"));
    QList<QDate> dates;
    if (hasRange) {
        dates.append(query.from);
        dates.append(query.to);
    }
    extractAllRegexDates(dashDate, &working, reference, false, &dates);
    extractAllRegexDates(cnDate, &working, reference, false, &dates);
    extractAllRegexDates(monthDayDate, &working, reference, true, &dates);
    extractAllRegexDates(slashMonthDay, &working, reference, true, &dates);
    if (!dates.isEmpty()) {
        std::sort(dates.begin(), dates.end());
        query.from = dates.first();
        query.to = dates.last();
    } else if (!hasRange) {
        QString matched;
        if (extractRelativeDate(working, reference, &query.from, &query.to, &matched))
            working.replace(working.indexOf(matched), matched.size(), QStringLiteral(" "));
    }

    static const QStringList fillers = {
        QStringLiteral("你还记得"), QStringLiteral("你记不记得"), QStringLiteral("还记不记得"),
        QStringLiteral("还记得"), QStringLiteral("记得"), QStringLiteral("麻烦"),
        QStringLiteral("帮我"), QStringLiteral("帮忙"), QStringLiteral("请问"),
        QStringLiteral("找一下"), QStringLiteral("查一下"), QStringLiteral("回忆一下"),
        QStringLiteral("想一想"), QStringLiteral("关于"), QStringLiteral("那篇文章"),
        QStringLiteral("那篇"), QStringLiteral("那件事"), QStringLiteral("那件"),
        QStringLiteral("那个"), QStringLiteral("那次"), QStringLiteral("那条"),
        QStringLiteral("那段"), QStringLiteral("之前"), QStringLiteral("以前"),
        QStringLiteral("上次"), QStringLiteral("曾经"), QStringLiteral("前阵子"),
        QStringLiteral("讲的是"), QStringLiteral("讲的"), QStringLiteral("讲过"),
        QStringLiteral("说的是"), QStringLiteral("说的"), QStringLiteral("提到的"),
        QStringLiteral("提到"), QStringLiteral("文章"), QStringLiteral("便签"),
        QStringLiteral("笔记"), QStringLiteral("内容"), QStringLiteral("事情"),
        QStringLiteral("事儿"), QStringLiteral("东西"), QStringLiteral("是什么来着"),
        QStringLiteral("是什么"), QStringLiteral("什么"), QStringLiteral("回忆"),
        QStringLiteral("搜索"), QStringLiteral("来着"), QStringLiteral("以及"),
        QStringLiteral("相关记录"), QStringLiteral("有关记录"),
        QStringLiteral("相关便签"), QStringLiteral("有关便签"),
        QStringLiteral("相关内容"), QStringLiteral("有关内容"),
    };
    QStringList orderedFillers = fillers;
    std::sort(orderedFillers.begin(), orderedFillers.end(),
              [](const QString &a, const QString &b) { return a.size() > b.size(); });
    for (const QString &filler : orderedFillers)
        working.replace(filler, QStringLiteral(" "));
    // Strip only conversational wrappers around the real query terms; avoid
    // globally deleting characters such as 的/和 so words like 过程/在线 stay.
    static const QRegularExpression recordPrefix(QStringLiteral(
        "^\\s*记录(?:的|过|了)?(?=[\\s和与跟及]|[A-Za-z0-9]|$)"));
    working.replace(recordPrefix, QStringLiteral(" "));
    static const QRegularExpression relatedLatinConnector(QStringLiteral(
        "(?:和|与|跟|同)\\s*([A-Za-z0-9_.+#-]{2,})\\s*"
        "(?:相关|有关)(?:的)?(?:记录|便签|内容|资料)?"));
    working.replace(relatedLatinConnector, QStringLiteral(" \\1 "));
    static const QRegularExpression relatedLatinSuffix(QStringLiteral(
        "([A-Za-z0-9_.+#-]{2,})\\s*(?:相关|有关)(?:的)?(?:记录|便签|内容|资料)?"));
    working.replace(relatedLatinSuffix, QStringLiteral(" \\1 "));
    static const QRegularExpression relatedCjk(QStringLiteral(
        "([\\x{4e00}-\\x{9fff}]{2,}?)\\s*(?:相关|有关)(?![系数联性度于])"
        "(?:的)?(?:记录|便签|内容|资料)?"));
    working.replace(relatedCjk, QStringLiteral(" \\1 "));
    static const QRegularExpression particles(QStringLiteral("[吗呢啊吧嘛]"));
    working.replace(particles, QStringLiteral(" "));
    static const QRegularExpression punctuation(
        QStringLiteral("[\\s,，。、；;：:!?！？（）()\\[\\]【】<>《》\"'“”‘’]+"));
    working.replace(punctuation, QStringLiteral(" "));
    working = working.simplified();

    query.keywords = splitKeywords(working);
    query.searchText = query.keywords.join(QLatin1Char(' '));
    return query;
}
