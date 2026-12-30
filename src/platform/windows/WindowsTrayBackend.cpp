#include "platform/windows/WindowsTrayBackend.h"

#include "platform/windows/WindowsTrayIcon.h"

#include <QApplication>
#include <QDebug>
#include <QIcon>
#include <QMenu>
#include <QPointer>
#include <QSystemTrayIcon>

namespace Platform::Windows {

QSystemTrayIcon *sharedTrayIcon()
{
    static QPointer<QSystemTrayIcon> icon;
    if (!icon) {
        QIcon trayIcon(QStringLiteral(":/icons/app/dnote.ico"));
        if (trayIcon.isNull())
            trayIcon = QIcon(QStringLiteral(":/icons/app/dnote.svg"));
        icon = new QSystemTrayIcon(trayIcon, qApp);
        icon->setToolTip(QStringLiteral("DNote"));
    }
    return icon;
}

} // namespace Platform::Windows

WindowsTrayBackend::WindowsTrayBackend(QObject *parent)
    : TrayBackend(parent)
{
}

WindowsTrayBackend::~WindowsTrayBackend()
{
    if (m_icon)
        m_icon->hide();
}

bool WindowsTrayBackend::start(QMenu *menu)
{
    Q_UNUSED(menu)
    m_icon = Platform::Windows::sharedTrayIcon();
    if (!m_icon || !QSystemTrayIcon::isSystemTrayAvailable()) {
        qWarning() << "DNote: system tray unavailable";
        return false;
    }
    // The menu is owned by TrayController and popped explicitly so left click
    // and context-menu activation share the same positioning behavior.
    connect(m_icon, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                switch (reason) {
                case QSystemTrayIcon::Trigger:
                    emit activateRequested();
                    break;
                case QSystemTrayIcon::DoubleClick:
                    emit secondaryActivateRequested();
                    break;
                case QSystemTrayIcon::Context:
                    emit contextMenuRequested();
                    break;
                default:
                    break;
                }
            });
    m_icon->show();
    return m_icon->isVisible();
}

TrayBackend *createTrayBackend(QObject *parent)
{
    return new WindowsTrayBackend(parent);
}
