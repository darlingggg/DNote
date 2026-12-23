#include "StatusNotifierItem.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDebug>
#include <QFile>
#include <QIcon>
#include <QStandardPaths>
#include <QTimer>

namespace {

// The panel may still be starting when DNote launches, so retry for a while.
constexpr int MaxRegistrationAttempts = 15;
// Size of the fallback icon sent as IconPixmap.
constexpr int TrayIconSize = 22;

} // namespace

QDBusArgument &operator<<(QDBusArgument &argument, const StatusNotifierIcon &icon)
{
    argument.beginStructure();
    argument << icon.width << icon.height << icon.data;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, StatusNotifierIcon &icon)
{
    argument.beginStructure();
    argument >> icon.width >> icon.height >> icon.data;
    argument.endStructure();
    return argument;
}

StatusNotifierItem::StatusNotifierItem(QObject *parent)
    : QObject(parent)
{
}

void StatusNotifierItem::registerMetaTypes()
{
    static const bool registered = [] {
        qDBusRegisterMetaType<StatusNotifierIcon>();
        qDBusRegisterMetaType<QList<StatusNotifierIcon>>();
        return true;
    }();
    Q_UNUSED(registered)
}

StatusNotifierItem::~StatusNotifierItem()
{
    unregisterItem();
}

QImage StatusNotifierItem::iconImage() const
{
    if (!m_fallbackIcon.isNull())
        return m_fallbackIcon;
    QIcon icon = QIcon::fromTheme(QStringLiteral("dnote"));
    if (icon.isNull()) {
        // An uninstalled build has no theme icon, so fall back to the shipped
        // SVG next to the binary (installed layout) or in the source tree
        // (build directory next to data/).
        QStringList candidates{
            QCoreApplication::applicationDirPath() + QStringLiteral("/data/dnote.svg"),
            QCoreApplication::applicationDirPath() + QStringLiteral("/../data/dnote.svg")};
        const QString installed = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                          QStringLiteral("icons/hicolor/scalable/apps/dnote.svg"));
        if (!installed.isEmpty())
            candidates.append(installed);
        for (const QString &path : candidates) {
            if (!QFile::exists(path))
                continue;
            icon = QIcon(path);
            if (!icon.isNull())
                break;
        }
    }
    if (icon.isNull())
        return QImage();
    return icon.pixmap(TrayIconSize, TrayIconSize).toImage();
}

bool StatusNotifierItem::registerItem()
{
    if (m_registered)
        return true;
    registerMetaTypes();
    m_serviceName = QStringLiteral("org.kde.StatusNotifierItem-%1-1")
                        .arg(QCoreApplication::applicationPid());
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(m_serviceName)) {
        qWarning() << "DNote: cannot register SNI service" << m_serviceName
                   << bus.lastError().message();
        return false;
    }
    m_adaptor = new StatusNotifierItemAdaptor(this);
    if (!bus.registerObject(QStringLiteral("/StatusNotifierItem"), m_adaptor,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties)) {
        qWarning() << "DNote: cannot export SNI object" << bus.lastError().message();
        bus.unregisterService(m_serviceName);
        m_serviceName.clear();
        return false;
    }

    if (!m_retryTimer) {
        m_retryTimer = new QTimer(this);
        m_retryTimer->setInterval(2000);
        connect(m_retryTimer, &QTimer::timeout, this, &StatusNotifierItem::announce);
    }
    m_attempts = 0;
    announce();
    m_retryTimer->start();
    return true;
}

void StatusNotifierItem::announce()
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("RegisterStatusNotifierItem"));
    message << m_serviceName;
    // Asynchronous: a slow or missing watcher must not freeze the GUI thread.
    const QDBusPendingCall call = QDBusConnection::sessionBus().asyncCall(message, 1000);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *self) {
                if (self->isError()) {
                    qWarning() << "DNote: SNI watcher registration failed:" << self->error().message();
                    if (++m_attempts >= MaxRegistrationAttempts) {
                        qWarning() << "DNote: giving up on the tray icon";
                        m_retryTimer->stop();
                    }
                    return;
                }
                m_registered = true;
                m_retryTimer->stop();
                qInfo() << "DNote: tray registered" << m_serviceName;
            });
}

void StatusNotifierItem::unregisterItem()
{
    if (m_retryTimer)
        m_retryTimer->stop();
    if (m_serviceName.isEmpty())
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterObject(QStringLiteral("/StatusNotifierItem"));
    bus.unregisterService(m_serviceName);
    m_serviceName.clear();
    m_registered = false;
}

StatusNotifierItemAdaptor::StatusNotifierItemAdaptor(StatusNotifierItem *item)
    : QDBusAbstractAdaptor(item)
    , m_item(item)
{
    setAutoRelaySignals(false);
}

QString StatusNotifierItemAdaptor::iconName() const
{
    // An empty name tells the host to use IconPixmap instead of a missing
    // theme icon.
    return QIcon::fromTheme(QStringLiteral("dnote")).isNull() ? QString() : QStringLiteral("dnote");
}

QList<StatusNotifierIcon> StatusNotifierItemAdaptor::iconPixmap() const
{
    QList<StatusNotifierIcon> icons;
    const QImage image = m_item->iconImage();
    if (image.isNull())
        return icons;

    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    QByteArray pixels;
    pixels.reserve(argb.width() * argb.height() * 4);
    for (int y = 0; y < argb.height(); ++y) {
        for (int x = 0; x < argb.width(); ++x) {
            // QRgb decoding keeps this independent of the platform byte order;
            // the protocol wants A,R,G,B per pixel.
            const QRgb pixel = argb.pixel(x, y);
            pixels.append(static_cast<char>(qAlpha(pixel)));
            pixels.append(static_cast<char>(qRed(pixel)));
            pixels.append(static_cast<char>(qGreen(pixel)));
            pixels.append(static_cast<char>(qBlue(pixel)));
        }
    }

    StatusNotifierIcon icon;
    icon.width = argb.width();
    icon.height = argb.height();
    icon.data = pixels;
    icons.append(icon);
    return icons;
}

QDBusObjectPath StatusNotifierItemAdaptor::menu() const
{
    const QString path = m_item->menuPath();
    return QDBusObjectPath(path.isEmpty() ? QStringLiteral("/NO_DBUSMENU") : path);
}

void StatusNotifierItemAdaptor::Activate(int, int)
{
    emit m_item->activateRequested();
}

void StatusNotifierItemAdaptor::SecondaryActivate(int, int)
{
    emit m_item->secondaryActivateRequested();
}

void StatusNotifierItemAdaptor::ContextMenu(int, int)
{
    emit m_item->contextMenuRequested();
}

void StatusNotifierItemAdaptor::Scroll(int delta, const QString &orientation)
{
    emit m_item->scrollRequested(delta, orientation);
}
