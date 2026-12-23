#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusVariant>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class QAction;
class QMenu;

/**
 * @brief One item of a com.canonical.dbusmenu layout.
 *
 * The D-Bus signature is (ia{sv}av): identifier, properties, children. The
 * children are stored as variants because the structure is recursive.
 */
struct DBusMenuItem {
    int id = 0;              ///< Protocol identifier, unique per menu.
    QVariantMap properties;  ///< label/enabled/visible/type.
    QList<QVariant> children; ///< Child DBusMenuItem values, empty for a leaf.
};

/**
 * @brief One entry of a GetGroupProperties reply.
 *
 * The D-Bus signature is (ia{sv}).
 */
struct DBusMenuGroupEntry {
    int id = 0;             ///< Protocol identifier.
    QVariantMap properties; ///< label/enabled/visible/type.
};

/**
 * @brief One entry of an EventGroup call.
 *
 * The D-Bus signature is (isvu): id, event id, data, timestamp.
 */
struct DBusMenuEvent {
    int id = 0;               ///< Protocol identifier.
    QString eventId;          ///< "clicked", "hovered", ...
    QDBusVariant data;        ///< Event payload.
    uint timestamp = 0;       ///< Event time in milliseconds.
};

Q_DECLARE_METATYPE(DBusMenuItem)
Q_DECLARE_METATYPE(DBusMenuGroupEntry)
Q_DECLARE_METATYPE(DBusMenuEvent)

QDBusArgument &operator<<(QDBusArgument &argument, const DBusMenuItem &item);
const QDBusArgument &operator>>(const QDBusArgument &argument, DBusMenuItem &item);
QDBusArgument &operator<<(QDBusArgument &argument, const DBusMenuGroupEntry &entry);
const QDBusArgument &operator>>(const QDBusArgument &argument, DBusMenuGroupEntry &entry);
QDBusArgument &operator<<(QDBusArgument &argument, const DBusMenuEvent &event);
const QDBusArgument &operator>>(const QDBusArgument &argument, DBusMenuEvent &event);

/**
 * @brief com.canonical.dbusmenu object backed by a QMenu.
 *
 * The tray host renders the menu itself from the layout exported here, so the
 * application no longer has to pop up a QMenu at the cursor.
 */
class DBusMenu : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Wraps a menu without exporting it.
     * @param menu Menu whose actions become the exported items.
     */
    explicit DBusMenu(QMenu *menu, QObject *parent = nullptr);

    /**
     * @brief Registers the custom D-Bus structs used by this interface.
     *
     * Must run before the object is exported, because exporting computes the
     * D-Bus signature of every method and property.
     */
    static void registerMetaTypes();

    /**
     * @brief Exports the menu on the session bus.
     * @param path Object path to export, for example "/MenuBar".
     * @return true when the object was exported.
     */
    bool registerObject(const QString &path);

    /**
     * @brief Returns the exported object path, empty when not registered.
     */
    QString path() const { return m_path; }

    /**
     * @brief Returns the number of exported top-level items.
     */
    int itemCount() const;

    /**
     * @brief Returns the identifiers of the items below a parent.
     *
     * Only the root has children: the tray menu is a flat list.
     */
    QList<int> childIds(int parentId) const;

    /**
     * @brief Returns the dbusmenu properties of one item.
     */
    QVariantMap itemProperties(int id) const;

    /**
     * @brief Returns whether an identifier belongs to an exported item.
     *
     * Zero is the protocol's root item and is always valid.
     */
    bool hasItem(int id) const { return id == 0 || actionAt(id) != nullptr; }

    /**
     * @brief Returns the layout subtree rooted at a parent.
     * @param parentId Identifier of the parent item, 0 for the root.
     * @param depth How deep to descend, -1 for the whole tree, 0 for no children.
     */
    DBusMenuItem layoutFor(int parentId, int depth) const;

    /**
     * @brief Triggers the item with the given identifier.
     * @return true when an enabled item was triggered.
     */
    bool trigger(int id);

    /**
     * @brief Returns the revision reported with every layout.
     */
    uint revision() const { return m_revision; }

signals:
    /**
     * @brief Emitted when the exported layout changed.
     */
    void layoutUpdated(uint revision, int parentId);

private:
    /**
     * @brief Returns the action behind an identifier, or nullptr.
     */
    QAction *actionAt(int id) const;

    QMenu *m_menu = nullptr;
    QString m_path;
    uint m_revision = 1;
};

/**
 * @brief D-Bus adaptor exposing com.canonical.dbusmenu.
 */
class DBusMenuAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(uint Version READ version CONSTANT)
    Q_PROPERTY(QString TextDirection READ textDirection CONSTANT)
    Q_PROPERTY(QString Status READ status CONSTANT)
    Q_PROPERTY(QStringList IconThemePath READ iconThemePath CONSTANT)

public:
    /**
     * @brief Creates the adaptor and attaches it to the menu object.
     */
    explicit DBusMenuAdaptor(DBusMenu *menu);

    /**
     * @brief Returns the supported protocol version.
     */
    uint version() const { return 3; }

    /**
     * @brief Returns the text direction of the labels.
     */
    QString textDirection() const { return QStringLiteral("ltr"); }

    /**
     * @brief Returns the menu status.
     */
    QString status() const { return QStringLiteral("normal"); }

    /**
     * @brief Returns extra icon theme paths, none for DNote.
     */
    QStringList iconThemePath() const { return QStringList(); }

public slots:
    /**
     * @brief Returns the layout item for a parent, with children nested.
     * @param parentId Identifier of the parent item, 0 for the root.
     * @param recursionDepth How deep to descend, -1 for the whole tree, 0 for none.
     * @param propertyNames Properties to include, empty for all.
     * @param layout Output layout item with signature (ia{sv}av).
     * @return Revision of the returned layout.
     */
    uint GetLayout(int parentId, int recursionDepth, const QStringList &propertyNames,
                   DBusMenuItem &layout);

    /**
     * @brief Returns the properties of a group of items.
     * @param ids Identifiers to report.
     * @param propertyNames Properties to include, empty for all.
     * @return Property array with signature a(ia{sv}).
     */
    QList<DBusMenuGroupEntry> GetGroupProperties(const QList<int> &ids,
                                                 const QStringList &propertyNames);

    /**
     * @brief Delivers one item event, for example "clicked".
     */
    void Event(int id, const QString &eventId, const QDBusVariant &data, uint timestamp);

    /**
     * @brief Calls EventGroup and reports the identifiers that failed.
     * @param events Batched events in protocol order.
     * @return Identifiers whose event could not be applied.
     */
    QList<int> EventGroup(const QList<DBusMenuEvent> &events);

    /**
     * @brief Returns a single property of an item.
     */
    QDBusVariant GetProperty(int id, const QString &name);

    /**
     * @brief Announces that a group of items is about to be shown.
     * @param ids Identifiers to check.
     * @param idErrors Output identifiers that no longer exist.
     * @return Identifiers whose layout changed, none for a static menu.
     */
    QList<int> AboutToShowGroup(const QList<int> &ids, QList<int> &idErrors);

    /**
     * @brief Announces that an item is about to be shown.
     * @return true when the layout changed and must be fetched again.
     */
    bool AboutToShow(int id);

signals:
    /**
     * @brief Emitted when the layout changed.
     */
    void LayoutUpdated(uint revision, int parentId);

private:
    DBusMenu *m_menu = nullptr;
};
