#include <QtTest>

#include "platform/linux/DBusMenu.h"
#include "platform/linux/StatusNotifierItem.h"

#include <QAction>
#include <QDBusArgument>
#include <QDBusMetaType>
#include <QImage>
#include <QMenu>
#include <QMetaMethod>
#include <QMetaProperty>

namespace {

// The tray host demarshals the layout by its wire signature, so every type used
// by an exported method or property must map to the protocol signature.
void verifyExportable(const QMetaObject &metaObject)
{
    for (int i = 0; i < metaObject.methodCount(); ++i) {
        const QMetaMethod method = metaObject.method(i);
        if (method.enclosingMetaObject() != &metaObject)
            continue;
        if (method.access() != QMetaMethod::Public)
            continue;
        if (method.methodType() != QMetaMethod::Slot && method.methodType() != QMetaMethod::Method)
            continue;
        if (method.returnMetaType().id() != QMetaType::Void)
            QVERIFY2(QDBusMetaType::typeToSignature(method.returnMetaType()),
                     method.methodSignature().constData());
        for (int p = 0; p < method.parameterCount(); ++p) {
            // QtDBus resolves output parameters by stripping the reference from
            // the declared type name, because moc leaves it in the raw name.
            QByteArray name = method.parameterTypeName(p);
            if (name.endsWith('&'))
                name.chop(1);
            if (name.startsWith("const "))
                name = name.mid(6);
            const QMetaType type = QMetaType::fromName(name);
            QVERIFY2(QDBusMetaType::typeToSignature(type), method.methodSignature().constData());
        }
    }
    for (int i = 0; i < metaObject.propertyCount(); ++i) {
        const QMetaProperty property = metaObject.property(i);
        if (property.enclosingMetaObject() != &metaObject)
            continue;
        QVERIFY2(QDBusMetaType::typeToSignature(property.metaType()),
                 property.name());
    }
}

} // namespace

class TestTray : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        DBusMenu::registerMetaTypes();
        StatusNotifierItem::registerMetaTypes();
    }

    void dbusSignaturesMatchProtocol()
    {
        QCOMPARE(QString::fromLatin1(
                     QDBusMetaType::typeToSignature(QMetaType::fromType<DBusMenuItem>())),
                 QStringLiteral("(ia{sv}av)"));
        QCOMPARE(QString::fromLatin1(
                     QDBusMetaType::typeToSignature(QMetaType::fromType<DBusMenuEvent>())),
                 QStringLiteral("(isvu)"));
        QCOMPARE(QString::fromLatin1(QDBusMetaType::typeToSignature(
                     QMetaType::fromType<QList<DBusMenuGroupEntry>>())),
                 QStringLiteral("a(ia{sv})"));
        QCOMPARE(QString::fromLatin1(QDBusMetaType::typeToSignature(
                     QMetaType::fromType<QList<StatusNotifierIcon>>())),
                 QStringLiteral("a(iiay)"));

        // Every exported method and property must be representable on the bus.
        verifyExportable(DBusMenuAdaptor::staticMetaObject);
        verifyExportable(StatusNotifierItemAdaptor::staticMetaObject);

        // Guard the exact wire signature the tray host expects.
        const QMetaObject &metaObject = DBusMenuAdaptor::staticMetaObject;
        bool checkedLayout = false;
        for (int i = 0; i < metaObject.methodCount(); ++i) {
            const QMetaMethod method = metaObject.method(i);
            if (method.name() != QByteArrayLiteral("GetLayout"))
                continue;
            QByteArray inputs;
            QByteArray outputs;
            for (int p = 0; p < method.parameterCount(); ++p) {
                QByteArray name = method.parameterTypeName(p);
                const bool output = name.endsWith('&');
                if (output)
                    name.chop(1);
                if (name.startsWith("const "))
                    name = name.mid(6);
                const char *signature = QDBusMetaType::typeToSignature(QMetaType::fromName(name));
                QVERIFY(signature);
                (output ? outputs : inputs) += signature;
            }
            if (method.returnMetaType().id() != QMetaType::Void)
                outputs.prepend(QDBusMetaType::typeToSignature(method.returnMetaType()));
            QCOMPARE(QString::fromLatin1(inputs), QStringLiteral("iias"));
            QCOMPARE(QString::fromLatin1(outputs), QStringLiteral("u(ia{sv}av)"));
            checkedLayout = true;
        }
        QVERIFY(checkedLayout);
    }

    void menuLayoutExportsActions()
    {
        QMenu menu;
        menu.addAction(QStringLiteral("偏好设置"));
        menu.addSeparator();
        menu.addAction(QStringLiteral("退出"));

        DBusMenu dbusMenu(&menu);
        const DBusMenuItem root = dbusMenu.layoutFor(0, -1);
        QCOMPARE(root.id, 0);
        // The host only opens a submenu when the root advertises children.
        QCOMPARE(root.properties.value(QStringLiteral("children-display")).toString(),
                 QStringLiteral("submenu"));
        QCOMPARE(root.children.size(), 3);

        const DBusMenuItem first = root.children.at(0).value<DBusMenuItem>();
        QCOMPARE(first.id, 1);
        QCOMPARE(first.properties.value(QStringLiteral("label")).toString(),
                 QStringLiteral("偏好设置"));
        const DBusMenuItem separator = root.children.at(1).value<DBusMenuItem>();
        QCOMPARE(separator.properties.value(QStringLiteral("type")).toString(),
                 QStringLiteral("separator"));
        QCOMPARE(root.children.at(2).value<DBusMenuItem>().properties
                     .value(QStringLiteral("label")).toString(),
                 QStringLiteral("退出"));

        // A depth of zero asks for the item only, never its children.
        const DBusMenuItem shallow = dbusMenu.layoutFor(0, 0);
        QCOMPARE(shallow.id, 0);
        QVERIFY(shallow.children.isEmpty());

        // Adaptors are owned by their target object and must be heap-allocated.
        auto *adaptor = new DBusMenuAdaptor(&dbusMenu);
        DBusMenuItem layout;
        QCOMPARE(adaptor->GetLayout(0, -1, QStringList(), layout), dbusMenu.revision());
        QCOMPARE(layout.id, 0);
        QCOMPARE(layout.children.size(), 3);
    }

    void groupPropertiesReportItems()
    {
        QMenu menu;
        menu.addAction(QStringLiteral("新建便签"));
        menu.addAction(QStringLiteral("退出"));

        DBusMenu dbusMenu(&menu);
        auto *adaptor = new DBusMenuAdaptor(&dbusMenu);
        const QList<DBusMenuGroupEntry> entries =
            adaptor->GetGroupProperties({2, 99}, QStringList());
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries.at(0).id, 2);
        QCOMPARE(entries.at(0).properties.value(QStringLiteral("label")).toString(),
                 QStringLiteral("退出"));
        // An unknown identifier is reported without properties, not dropped.
        QCOMPARE(entries.at(1).id, 99);
        QVERIFY(entries.at(1).properties.isEmpty());

        // An empty id list means all menu items.
        const QList<DBusMenuGroupEntry> all =
            adaptor->GetGroupProperties(QList<int>(), QStringList());
        QCOMPARE(all.size(), 2);
        QCOMPARE(all.at(1).properties.value(QStringLiteral("label")).toString(),
                 QStringLiteral("退出"));
    }

    void clickingAnItemTriggersItsAction()
    {
        QMenu menu;
        QAction *action = menu.addAction(QStringLiteral("新建便签"));
        int triggered = 0;
        connect(action, &QAction::triggered, this, [&triggered] { ++triggered; });

        DBusMenu dbusMenu(&menu);
        QVERIFY(dbusMenu.trigger(1));
        QCOMPARE(triggered, 1);

        // Separators and unknown identifiers must never trigger anything.
        menu.addSeparator();
        QVERIFY(!dbusMenu.trigger(2));
        QVERIFY(!dbusMenu.trigger(99));
        QCOMPARE(triggered, 1);

        auto *adaptor = new DBusMenuAdaptor(&dbusMenu);
        DBusMenuEvent event;
        event.id = 1;
        event.eventId = QStringLiteral("clicked");
        QCOMPARE(adaptor->EventGroup({event}).size(), 0);
        QCOMPARE(triggered, 2);

        // Failed identifiers are reported back instead of being swallowed.
        DBusMenuEvent missing;
        missing.id = 99;
        missing.eventId = QStringLiteral("clicked");
        QCOMPARE(adaptor->EventGroup({event, missing}), QList<int>{99});
        QCOMPARE(triggered, 3);
    }

    void singlePropertiesAndAboutToShow()
    {
        QMenu menu;
        menu.addAction(QStringLiteral("退出"));

        DBusMenu dbusMenu(&menu);
        auto *adaptor = new DBusMenuAdaptor(&dbusMenu);
        QCOMPARE(adaptor->GetProperty(1, QStringLiteral("label"))
                     .variant().toString(),
                 QStringLiteral("退出"));
        QVERIFY(adaptor->GetProperty(1, QStringLiteral("missing")).variant().isNull());

        QList<int> errors;
        QCOMPARE(adaptor->AboutToShowGroup({1}, errors), QList<int>());
        QVERIFY(errors.isEmpty());
        adaptor->AboutToShowGroup({1, 42}, errors);
        QCOMPARE(errors, QList<int>{42});
        QVERIFY(!adaptor->AboutToShow(1));
    }

    // An uninstalled build has no theme icon, so IconPixmap has to arrive as
    // A,R,G,B bytes in the order the protocol defines.
    void iconPixmapUsesProtocolByteOrder()
    {
        StatusNotifierItem item;
        QImage image(2, 1, QImage::Format_ARGB32);
        image.setPixelColor(0, 0, QColor(128, 64, 32, 255)); // R=128 G=64 B=32 A=255
        image.setPixelColor(1, 0, QColor(0, 0, 0, 0));
        item.setFallbackIcon(image);

        auto *adaptor = new StatusNotifierItemAdaptor(&item);
        const QList<StatusNotifierIcon> icons = adaptor->iconPixmap();
        QCOMPARE(icons.size(), 1);
        QCOMPARE(icons.at(0).width, 2);
        QCOMPARE(icons.at(0).height, 1);
        const QByteArray &bytes = icons.at(0).data;
        QCOMPARE(bytes.size(), 8);
        QCOMPARE(static_cast<uchar>(bytes.at(0)), uchar(255)); // alpha
        QCOMPARE(static_cast<uchar>(bytes.at(1)), uchar(128)); // red
        QCOMPARE(static_cast<uchar>(bytes.at(2)), uchar(64));  // green
        QCOMPARE(static_cast<uchar>(bytes.at(3)), uchar(32));  // blue

        // Transparent pixels must stay transparent.
        QCOMPARE(static_cast<uchar>(bytes.at(4)), uchar(0));
    }

    void menuPathIsReportedToTheHost()
    {
        StatusNotifierItem item;
        auto *adaptor = new StatusNotifierItemAdaptor(&item);
        // Without an exported menu the host is told so explicitly.
        QCOMPARE(adaptor->menu().path(), QStringLiteral("/NO_DBUSMENU"));

        item.setMenuPath(QStringLiteral("/MenuBar"));
        QCOMPARE(adaptor->menu().path(), QStringLiteral("/MenuBar"));
    }
};

QTEST_MAIN(TestTray)
#include "tst_tray.moc"
