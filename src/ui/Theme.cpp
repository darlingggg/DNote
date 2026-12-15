#include "Theme.h"

#include <QDebug>
#include <QFontDatabase>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace {

const QString &bundledFamily()
{
    static const QString family = QStringLiteral("JetBrains Mono");
    return family;
}

const QStringList &cjkFallbacks()
{
    static const QStringList families = {
        QStringLiteral("Source Han Sans SC"),
        QStringLiteral("Noto Sans CJK SC"),
        QStringLiteral("WenQuanYi Micro Hei"),
    };
    return families;
}

int &fontLoadState()
{
    // 0 = not attempted, 1 = loaded, -1 = failed.
    static int state = 0;
    return state;
}

QColor mixColor(const QColor &from, const QColor &to, qreal factor)
{
    const qreal clamped = std::clamp(factor, 0.0, 1.0);
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * clamped,
                            from.greenF() + (to.greenF() - from.greenF()) * clamped,
                            from.blueF() + (to.blueF() - from.blueF()) * clamped,
                            from.alphaF() + (to.alphaF() - from.alphaF()) * clamped);
}

bool validCustomColor(const QString &color)
{
    static const QRegularExpression pattern(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return pattern.match(color).hasMatch();
}

} // namespace

namespace Theme {

bool isDarkPaper(const QColor &paper)
{
    // Relative luminance in linear light; the threshold matches the Windows
    // client so dark custom colors get light text.
    auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(paper.redF())
        + 0.7152 * linear(paper.greenF())
        + 0.0722 * linear(paper.blueF());
    return luminance < 0.18;
}

NotePalette notePalette(NoteColor color, const QString &customColor)
{
    NotePalette palette;
    switch (color) {
    case NoteColor::Mint:
        palette.paper = QColor(QStringLiteral("#D8F6E5"));
        break;
    case NoteColor::Blue:
        palette.paper = QColor(QStringLiteral("#DDE8FF"));
        break;
    case NoteColor::Pink:
        palette.paper = QColor(QStringLiteral("#FFD8E4"));
        break;
    case NoteColor::Yellow:
    default:
        palette.paper = QColor(QStringLiteral("#FFF3C4"));
        break;
    }

    if (validCustomColor(customColor)) {
        palette.paper = QColor(customColor);
    }

    palette.topBar = isDarkPaper(palette.paper) ? palette.paper.lighter(115)
                                                : palette.paper.darker(103);
    palette.ink = isDarkPaper(palette.paper) ? QColor(QStringLiteral("#F4F4F4"))
                                             : QColor(QStringLiteral("#2B2B2B"));
    palette.secondary = mixColor(palette.ink, palette.paper, 0.30);
    palette.muted = mixColor(palette.ink, palette.paper, 0.55);
    const QColor separatorBase = isDarkPaper(palette.paper) ? QColor(Qt::white) : QColor(Qt::black);
    palette.separator = separatorBase;
    palette.separator.setAlpha(isDarkPaper(palette.paper) ? 30 : 22);
    palette.link = isDarkPaper(palette.paper) ? QColor(QStringLiteral("#8AB4FF"))
                                              : QColor(QStringLiteral("#2F6FEB"));
    return palette;
}

QColor noteBackground(NoteColor color)
{
    switch (color) {
    case NoteColor::Mint: return QColor(QStringLiteral("#D8F6E5"));
    case NoteColor::Blue: return QColor(QStringLiteral("#DDE8FF"));
    case NoteColor::Pink: return QColor(QStringLiteral("#FFD8E4"));
    case NoteColor::Yellow:
    default: return QColor(QStringLiteral("#FFF3C4"));
    }
}

QColor textPrimary()
{
    return QColor(QStringLiteral("#2B2B2B"));
}

QColor textSecondary()
{
    return QColor(QStringLiteral("#5A5A5A"));
}

QColor link()
{
    return QColor(QStringLiteral("#2F6FEB"));
}

QColor shadow()
{
    return QColor(0, 0, 0, 42);
}


QList<QPair<QString, QColor>> highlightColors()
{
    return {
        {QStringLiteral("黄色高亮"), QColor(QStringLiteral("#FFE58A"))},
        {QStringLiteral("绿色高亮"), QColor(QStringLiteral("#B8F0C8"))},
        {QStringLiteral("蓝色高亮"), QColor(QStringLiteral("#B7D4FF"))},
        {QStringLiteral("粉色高亮"), QColor(QStringLiteral("#FFC2D8"))},
        {QStringLiteral("清除高亮"), QColor(Qt::transparent)},
    };
}

bool ensureFontsLoaded()
{
    if (fontLoadState() > 0)
        return true;
    const QStringList resources = {
        QStringLiteral(":/fonts/JetBrainsMono-Regular.ttf"),
        QStringLiteral(":/fonts/JetBrainsMono-Bold.ttf"),
        QStringLiteral(":/fonts/JetBrainsMono-Italic.ttf"),
        QStringLiteral(":/fonts/JetBrainsMono-BoldItalic.ttf"),
    };
    bool ok = true;
    for (const QString &resource : resources) {
        const int id = QFontDatabase::addApplicationFont(resource);
        if (id < 0) {
            qWarning("DNote: failed to register bundled font %s", qPrintable(resource));
            ok = false;
        }
    }
    fontLoadState() = ok ? 1 : -1;
    return ok;
}

QString defaultFontFamily()
{
    ensureFontsLoaded();
    return bundledFamily();
}

QStringList defaultFontFamilies()
{
    ensureFontsLoaded();
    QStringList families;
    families.reserve(cjkFallbacks().size() + 1);
    families.append(bundledFamily());
    families.append(cjkFallbacks());
    return families;
}

QString builtinFontDisplayName()
{
    return defaultFontFamily() + QStringLiteral("（内置）");
}

QStringList fontFamiliesFor(const QString &family)
{
    ensureFontsLoaded();
    const QString primary = family.trimmed();
    if (primary.isEmpty())
        return defaultFontFamilies();
    QStringList families;
    families.reserve(cjkFallbacks().size() + 1);
    families.append(primary);
    for (const QString &fallback : cjkFallbacks()) {
        if (fallback != primary)
            families.append(fallback);
    }
    return families;
}

QStringList codeFontFamilies()
{
    ensureFontsLoaded();
    QStringList families = {
        bundledFamily(),
        QStringLiteral("Noto Sans Mono"),
        QStringLiteral("DejaVu Sans Mono"),
    };
    families.append(cjkFallbacks());
    return families;
}

QFont uiFont(int pointSize)
{
    QFont font;
    font.setFamilies(defaultFontFamilies());
    font.setPointSizeF(pointSize);
    font.setStyleStrategy(QFont::PreferAntialias);
    return font;
}

QFont editorFont(int pointSize)
{
    QFont font = uiFont(pointSize);
    font.setPointSizeF(pointSize);
    return font;
}

QFont titleFont(int level)
{
    QFont font = uiFont(level <= 1 ? 19 : (level == 2 ? 17 : 15));
    font.setBold(true);
    return font;
}

QString colorName(NoteColor color)
{
    switch (color) {
    case NoteColor::Mint: return QStringLiteral("薄荷绿");
    case NoteColor::Blue: return QStringLiteral("蓝色");
    case NoteColor::Pink: return QStringLiteral("粉色");
    case NoteColor::Yellow:
    default: return QStringLiteral("黄色");
    }
}

} // namespace Theme
