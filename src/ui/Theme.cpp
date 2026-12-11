#include "Theme.h"

#include <QFontDatabase>

namespace {

QString uiFontFamily()
{
    static const QString family = [] {
        const QStringList families = QFontDatabase::families();
        const QStringList preferred = {
            QStringLiteral("Source Han Sans SC"),
            QStringLiteral("Noto Sans CJK SC"),
            QStringLiteral("WenQuanYi Micro Hei"),
        };
        for (const QString &candidate : preferred) {
            if (families.contains(candidate))
                return candidate;
        }
        return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
    }();
    return family;
}

} // namespace

namespace Theme {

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

QColor noteTopBar(NoteColor color)
{
    return noteBackground(color).darker(103);
}

QColor textPrimary()
{
    return QColor(QStringLiteral("#2B2B2B"));
}

QColor textSecondary()
{
    return QColor(QStringLiteral("#5A5A5A"));
}

QColor textMuted()
{
    return QColor(QStringLiteral("#8A8A8A"));
}

QColor separator()
{
    return QColor(0, 0, 0, 22);
}

QColor link()
{
    return QColor(QStringLiteral("#2F6FEB"));
}

QColor shadow()
{
    return QColor(0, 0, 0, 42);
}

QColor highlight(NoteColor color)
{
    switch (color) {
    case NoteColor::Mint: return QColor(QStringLiteral("#B8F0C8"));
    case NoteColor::Blue: return QColor(QStringLiteral("#B7D4FF"));
    case NoteColor::Pink: return QColor(QStringLiteral("#FFC2D8"));
    case NoteColor::Yellow:
    default: return QColor(QStringLiteral("#FFE58A"));
    }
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

QFont uiFont(int pointSize)
{
    QFont font(uiFontFamily());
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
