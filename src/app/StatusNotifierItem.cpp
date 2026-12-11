#include "StatusNotifierItem.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDebug>
#include <QTimer>

namespace {

// The panel may still be starting when DNote launches, so retry for a while.
constexpr int MaxRegistrationAttempts = 15;

} // namespace

StatusNotifierItem::StatusNotifierItem(QObject *parent)
    : QObject(parent)
{
}

StatusNotifierItem::~StatusNotifierItem()
{
    unregisterItem();
}

bool StatusNotifierItem::registerItem()
{
    if (m_registered)
        return true;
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
