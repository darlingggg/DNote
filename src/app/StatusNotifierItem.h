#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>

class StatusNotifierItemAdaptor;
class QTimer;

/**
 * @brief StatusNotifierItem D-Bus object for the DDE tray.
 */
class StatusNotifierItem : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Constructs an unregistered tray item.
     */
    explicit StatusNotifierItem(QObject *parent = nullptr);

    /**
     * @brief Unregisters the D-Bus service and object.
     */
    ~StatusNotifierItem() override;

    /**
     * @brief Registers the SNI service and announces it to the tray watcher.
     *
     * The watcher call is asynchronous and retried, because the panel may not
     * be on the bus yet when DNote starts.
     *
     * @return true when the service and object were exported.
     */
    bool registerItem();

    /**
     * @brief Unregisters the SNI service and object.
     */
    void unregisterItem();

signals:
    /**
     * @brief Emitted when the tray host activates the item.
     */
    void activateRequested();

    /**
     * @brief Emitted for a secondary (middle-click) activation.
     */
    void secondaryActivateRequested();

    /**
     * @brief Emitted when the host requests the context menu.
     */
    void contextMenuRequested();

    /**
     * @brief Emitted for a scroll event over the tray icon.
     */
    void scrollRequested(int delta, const QString &orientation);

private:
    /**
     * @brief Sends RegisterStatusNotifierItem and retries while it fails.
     */
    void announce();

    QString m_serviceName;
    StatusNotifierItemAdaptor *m_adaptor = nullptr;
    QTimer *m_retryTimer = nullptr;
    int m_attempts = 0;
    bool m_registered = false;
};

/**
 * @brief D-Bus adaptor exposing org.kde.StatusNotifierItem.
 */
class StatusNotifierItemAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category CONSTANT)
    Q_PROPERTY(QString Id READ id CONSTANT)
    Q_PROPERTY(QString Title READ title CONSTANT)
    Q_PROPERTY(QString Status READ status CONSTANT)
    Q_PROPERTY(int WindowId READ windowId CONSTANT)
    Q_PROPERTY(QString IconName READ iconName CONSTANT)
    Q_PROPERTY(QString OverlayIconName READ overlayIconName CONSTANT)
    Q_PROPERTY(QString AttentionIconName READ attentionIconName CONSTANT)
    Q_PROPERTY(QString AttentionMovieName READ attentionMovieName CONSTANT)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu CONSTANT)
    Q_PROPERTY(QDBusObjectPath Menu READ menu CONSTANT)

public:
    /**
     * @brief Creates the adaptor and attaches it to the item.
     */
    explicit StatusNotifierItemAdaptor(StatusNotifierItem *item);

    /**
     * @brief Returns the SNI category.
     */
    QString category() const { return QStringLiteral("ApplicationStatus"); }

    /**
     * @brief Returns the stable item ID.
     */
    QString id() const { return QStringLiteral("dnote"); }

    /**
     * @brief Returns the tray tooltip title.
     */
    QString title() const { return QStringLiteral("DNote"); }

    /**
     * @brief Returns the SNI status string.
     */
    QString status() const { return QStringLiteral("Active"); }

    /**
     * @brief Returns the associated X11 window ID (0 for none).
     */
    int windowId() const { return 0; }

    /**
     * @brief Returns the theme icon name.
     */
    QString iconName() const { return QStringLiteral("dnote"); }

    /**
     * @brief Returns an optional overlay icon name.
     */
    QString overlayIconName() const { return QString(); }

    /**
     * @brief Returns an optional attention icon name.
     */
    QString attentionIconName() const { return QString(); }

    /**
     * @brief Returns an optional attention movie name.
     */
    QString attentionMovieName() const { return QString(); }

    /**
     * @brief Returns whether activation should open a menu.
     */
    bool itemIsMenu() const { return true; }

    /**
     * @brief Returns the DBusMenu object path.
     */
    QDBusObjectPath menu() const { return QDBusObjectPath(QStringLiteral("/NO_DBUSMENU")); }

public slots:
    /**
     * @brief Handles a primary activation request.
     */
    void Activate(int x, int y);

    /**
     * @brief Handles a secondary activation request.
     */
    void SecondaryActivate(int x, int y);

    /**
     * @brief Handles a context-menu request.
     */
    void ContextMenu(int x, int y);

    /**
     * @brief Handles a scroll request.
     */
    void Scroll(int delta, const QString &orientation);

private:
    StatusNotifierItem *m_item = nullptr;
};
