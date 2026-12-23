#include "DBusMenu.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMetaType>
#include <QDebug>
#include <QMenu>

namespace {

// The root of a dbusmenu tree is always item 0; real items start at 1.
constexpr int RootId = 0;

QString labelOf(const QAction *action)
{
    // Qt marks mnemonics with '&', which dbusmenu would show as text.
    QString label = action->text();
    label.remove(QLatin1Char('&'));
    return label;
}

} // namespace

QDBusArgument &operator<<(QDBusArgument &argument, const DBusMenuItem &item)
{
    argument.beginStructure();
    argument << item.id << item.properties;
    argument.beginArray(qMetaTypeId<QDBusVariant>());
    for (const QVariant &child : item.children)
        argument << QDBusVariant(child);
    argument.endArray();
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, DBusMenuItem &item)
{
    argument.beginStructure();
    argument >> item.id >> item.properties;
    argument.beginArray();
    while (!argument.atEnd()) {
        QDBusVariant variant;
        argument >> variant;
        QVariant value = variant.variant();
        // Nested variant contents arrive as QDBusArgument; convert them back to
        // the menu item type so a demarshalled layout can be traversed directly.
        if (value.metaType() == QMetaType::fromType<QDBusArgument>())
            value = QVariant::fromValue(qdbus_cast<DBusMenuItem>(value));
        item.children.append(value);
    }
    argument.endArray();
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const DBusMenuGroupEntry &entry)
{
    argument.beginStructure();
    argument << entry.id << entry.properties;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, DBusMenuGroupEntry &entry)
{
    argument.beginStructure();
    argument >> entry.id >> entry.properties;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const DBusMenuEvent &event)
{
    argument.beginStructure();
    argument << event.id << event.eventId << event.data << event.timestamp;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, DBusMenuEvent &event)
{
    argument.beginStructure();
    argument >> event.id >> event.eventId >> event.data >> event.timestamp;
    argument.endStructure();
    return argument;
}

DBusMenu::DBusMenu(QMenu *menu, QObject *parent)
    : QObject(parent)
    , m_menu(menu)
{
}

void DBusMenu::registerMetaTypes()
{
    static const bool registered = [] {
        qDBusRegisterMetaType<DBusMenuItem>();
        qDBusRegisterMetaType<QList<DBusMenuItem>>();
        qDBusRegisterMetaType<DBusMenuGroupEntry>();
        qDBusRegisterMetaType<QList<DBusMenuGroupEntry>>();
        qDBusRegisterMetaType<DBusMenuEvent>();
        qDBusRegisterMetaType<QList<DBusMenuEvent>>();
        return true;
    }();
    Q_UNUSED(registered)
}

bool DBusMenu::registerObject(const QString &path)
{
    if (path.isEmpty() || !m_menu)
        return false;
    registerMetaTypes();
    QDBusConnection bus = QDBusConnection::sessionBus();
    new DBusMenuAdaptor(this);
    if (!bus.registerObject(path, this, QDBusConnection::ExportAdaptors)) {
        qWarning() << "DNote: cannot export dbusmenu object" << path << bus.lastError().message();
        return false;
    }
    m_path = path;
    return true;
}

int DBusMenu::itemCount() const
{
    return m_menu ? static_cast<int>(m_menu->actions().size()) : 0;
}

QList<int> DBusMenu::childIds(int parentId) const
{
    QList<int> ids;
    if (parentId != RootId)
        return ids;
    for (int id = 1; id <= itemCount(); ++id)
        ids.append(id);
    return ids;
}

QAction *DBusMenu::actionAt(int id) const
{
    if (!m_menu || id <= 0)
        return nullptr;
    const QList<QAction *> actions = m_menu->actions();
    if (id > actions.size())
        return nullptr;
    return actions.at(id - 1);
}

QVariantMap DBusMenu::itemProperties(int id) const
{
    QVariantMap properties;
    if (id == RootId) {
        // The root only carries the children list, never a label.
        return properties;
    }
    const QAction *action = actionAt(id);
    if (!action)
        return properties;
    if (action->isSeparator()) {
        properties.insert(QStringLiteral("type"), QStringLiteral("separator"));
        properties.insert(QStringLiteral("visible"), action->isVisible());
        return properties;
    }
    properties.insert(QStringLiteral("label"), labelOf(action));
    properties.insert(QStringLiteral("enabled"), action->isEnabled());
    properties.insert(QStringLiteral("visible"), action->isVisible());
    return properties;
}

DBusMenuItem DBusMenu::layoutFor(int parentId, int depth) const
{
    DBusMenuItem item;
    item.id = parentId;
    item.properties = itemProperties(parentId);
    if (depth == 0)
        return item; // depth 0 means: this item only, no children
    const int nextDepth = depth > 0 ? depth - 1 : depth;
    for (int childId : childIds(parentId)) {
        DBusMenuItem child = layoutFor(childId, nextDepth);
        item.children.append(QVariant::fromValue(child));
    }
    if (!item.children.isEmpty())
        item.properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
    return item;
}

bool DBusMenu::trigger(int id)
{
    QAction *action = actionAt(id);
    if (!action || action->isSeparator() || !action->isEnabled())
        return false;
    action->trigger();
    return true;
}

DBusMenuAdaptor::DBusMenuAdaptor(DBusMenu *menu)
    : QDBusAbstractAdaptor(menu)
    , m_menu(menu)
{
    setAutoRelaySignals(false);
    connect(menu, &DBusMenu::layoutUpdated, this, &DBusMenuAdaptor::LayoutUpdated);
}

uint DBusMenuAdaptor::GetLayout(int parentId, int recursionDepth, const QStringList &propertyNames,
                                DBusMenuItem &layout)
{
    Q_UNUSED(propertyNames)
    layout = m_menu->layoutFor(parentId, recursionDepth);
    return m_menu->revision();
}

QList<DBusMenuGroupEntry> DBusMenuAdaptor::GetGroupProperties(const QList<int> &ids,
                                                              const QStringList &propertyNames)
{
    Q_UNUSED(propertyNames)
    // An empty list means "all menu items" in the protocol.
    const QList<int> wanted = ids.isEmpty() ? m_menu->childIds(0) : ids;
    QList<DBusMenuGroupEntry> entries;
    entries.reserve(wanted.size());
    for (int id : wanted) {
        DBusMenuGroupEntry entry;
        entry.id = id;
        entry.properties = m_menu->itemProperties(id);
        entries.append(entry);
    }
    return entries;
}

void DBusMenuAdaptor::Event(int id, const QString &eventId, const QDBusVariant &data, uint timestamp)
{
    Q_UNUSED(data)
    Q_UNUSED(timestamp)
    if (eventId != QLatin1String("clicked"))
        return;
    m_menu->trigger(id);
}

QList<int> DBusMenuAdaptor::EventGroup(const QList<DBusMenuEvent> &events)
{
    QList<int> failed;
    for (const DBusMenuEvent &event : events) {
        if (event.eventId != QLatin1String("clicked"))
            continue;
        if (!m_menu->trigger(event.id))
            failed.append(event.id);
    }
    return failed;
}

QDBusVariant DBusMenuAdaptor::GetProperty(int id, const QString &name)
{
    return QDBusVariant(m_menu->itemProperties(id).value(name));
}

QList<int> DBusMenuAdaptor::AboutToShowGroup(const QList<int> &ids, QList<int> &idErrors)
{
    QList<int> updatesNeeded;
    for (int id : ids) {
        if (!m_menu->hasItem(id))
            idErrors.append(id);
    }
    return updatesNeeded; // the layout never changes on demand
}

bool DBusMenuAdaptor::AboutToShow(int id)
{
    Q_UNUSED(id)
    return false; // the layout never changes on demand
}
