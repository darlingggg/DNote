#include "IconFactory.h"

#include <QByteArray>
#include <QDebug>
#include <QFile>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

#include <algorithm>

namespace {

const char *iconSlug(IconType type)
{
    switch (type) {
    case IconType::Grip: return "grip";
    case IconType::Plus: return "plus";
    case IconType::Pin: return "pin";
    case IconType::PinOff: return "pin-off";
    case IconType::Bell: return "bell";
    case IconType::EyeOff: return "eye-off";
    case IconType::CheckCircle: return "circle-check";
    case IconType::Trash: return "trash-2";
    case IconType::ChevronDown: return "chevron-down";
    case IconType::Bold: return "bold";
    case IconType::Italic: return "italic";
    case IconType::Underline: return "underline";
    case IconType::Strike: return "strikethrough";
    case IconType::BulletList: return "list";
    case IconType::NumberList: return "list-ordered";
    case IconType::Todo: return "list-checks";
    case IconType::Code: return "code";
    case IconType::CodeBlock: return "code-xml";
    case IconType::TextColor: return "highlighter";
    case IconType::TextInk: return "palette";
    case IconType::Palette: return "palette";
    case IconType::Link: return "link-2";
    case IconType::Image: return "image-plus";
    case IconType::Undo: return "undo-2";
    case IconType::Redo: return "redo-2";
    case IconType::HorizontalRule: return "minus";
    case IconType::ClearFormat: return "eraser";
    case IconType::Table: return "table-2";
    case IconType::AlignLeft: return "align-left";
    case IconType::AlignCenter: return "align-center";
    case IconType::AlignRight: return "align-right";
    case IconType::More: return "ellipsis";
    case IconType::Restore: return "rotate-ccw";
    case IconType::Folder: return "folder-open";
    case IconType::Close: return "x";
    case IconType::Settings: return "settings-2";
    case IconType::Archive: return "archive";
    case IconType::Markdown: return "markdown";
    case IconType::Check: return "check";
    case IconType::Keyboard: return "keyboard";
    case IconType::Sparkles: return "sparkles";
    case IconType::Cloud: return "cloud";
    case IconType::Power: return "power";
    case IconType::Database: return "database";
    case IconType::FileDown: return "file-down";
    case IconType::FileUp: return "file-up";
    case IconType::Refresh: return "rotate-ccw";
    }
    return "";
}

QByteArray iconSource(IconType type)
{
    const QString slug = QString::fromLatin1(iconSlug(type));
    if (slug.isEmpty())
        return QByteArray();
    static QHash<QString, QByteArray> *sources = new QHash<QString, QByteArray>();
    const auto existing = sources->constFind(slug);
    if (existing != sources->constEnd())
        return *existing;

    const QString path = QStringLiteral(":/icons/lucide/%1.svg").arg(slug);
    QFile file(path);
    QByteArray data;
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning().noquote() << QStringLiteral("DNote: missing icon resource") << path;
    } else {
        data = file.readAll();
        if (data.isEmpty())
            qWarning().noquote() << QStringLiteral("DNote: empty icon resource") << path;
    }
    sources->insert(slug, data);
    return data;
}

QPixmap renderPixmap(IconType type, const QColor &color, int logicalSize, qreal dpr)
{
    const int pixelSize = std::max(1, qRound(logicalSize * dpr));
    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.fill(Qt::transparent);

    QByteArray svg = iconSource(type);
    if (!svg.isEmpty()) {
        // The bundled Lucide files use currentColor for both strokes and dots;
        // resolve the RGB here and apply the alpha through painter opacity so
        // translucent palette colors stay exact.
        svg.replace("currentColor", color.name(QColor::HexRgb).toLatin1());
        QSvgRenderer renderer(svg);
        if (renderer.isValid()) {
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.setOpacity(color.alphaF());
            renderer.render(&painter, QRectF(0, 0, pixelSize, pixelSize));
            painter.end();
        } else {
            qWarning().noquote() << QStringLiteral("DNote: invalid icon SVG")
                                 << iconSlug(type);
        }
    }
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}

QPixmap cachedPixmap(IconType type, const QColor &color, int logicalSize, qreal dpr)
{
    static QHash<QString, QPixmap> *cache = new QHash<QString, QPixmap>();
    const QString key = QStringLiteral("%1:%2:%3:%4")
                            .arg(static_cast<int>(type))
                            .arg(color.rgba(), 8, 16, QLatin1Char('0'))
                            .arg(logicalSize)
                            .arg(qRound(dpr * 100));
    const auto found = cache->constFind(key);
    if (found != cache->constEnd())
        return *found;
    if (cache->size() > 1024)
        cache->clear();
    const QPixmap rendered = renderPixmap(type, color, logicalSize, dpr);
    cache->insert(key, rendered);
    return rendered;
}

} // namespace

namespace IconFactory {

QIcon make(IconType type, const QColor &color, int size)
{
    const QColor effective = color.isValid() ? color : QColor(Qt::black);
    const int logicalSize = std::max(1, size);
    QIcon icon;
    // Add a 1x and 2x pixmap so HiDPI screens pick the crisp rendering.
    for (qreal dpr : {1.0, 2.0})
        icon.addPixmap(cachedPixmap(type, effective, logicalSize, dpr));
    return icon;
}

} // namespace IconFactory
