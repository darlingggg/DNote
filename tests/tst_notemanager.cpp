#include <QtTest>

#include "EditorToolBar.h"
#include "DockRail.h"
#include "NoteManager.h"
#include "NoteStore.h"
#include "NoteWindow.h"
#include "Settings.h"
#include "Theme.h"

#include <QApplication>
#include <QFile>
#include <QLayout>
#include <QScreen>
#include <QTemporaryDir>

class TestNoteManager : public QObject
{
    Q_OBJECT
private slots:
    // The default note width must be able to show the toolbar without
    // overflowing, otherwise controls get clipped or the window grows.
    void toolbarFitsDefaultNoteWidth()
    {
        EditorToolBar toolbar;
        toolbar.resize(Theme::NoteDefaultWidth - Theme::ShadowMargin * 2, Theme::ToolBarHeight);
        toolbar.layout()->activate(); // hidden buttons stop counting only after activation
        QVERIFY2(toolbar.layout()->minimumSize().width() <= toolbar.width(),
                 qPrintable(QStringLiteral("toolbar needs %1 px but only %2 px are available")
                                .arg(toolbar.layout()->minimumSize().width())
                                .arg(toolbar.width())));
    }

    // The same must hold at the smallest note width, where the low-frequency
    // buttons are collapsed into the overflow menu.
    void toolbarFitsMinimumNoteWidth()
    {
        EditorToolBar toolbar;
        toolbar.resize(Theme::NoteMinWidth - Theme::ShadowMargin * 2, Theme::ToolBarHeight);
        toolbar.layout()->activate();
        QVERIFY2(toolbar.layout()->minimumSize().width() <= toolbar.width(),
                 qPrintable(QStringLiteral("toolbar needs %1 px but only %2 px are available")
                                .arg(toolbar.layout()->minimumSize().width())
                                .arg(toolbar.width())));
    }

    static int visibleDockRails()
    {
        int count = 0;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (qobject_cast<DockRail *>(widget) && widget->isVisible())
                ++count;
        }
        return count;
    }

    static NoteWindow *visibleWindowFor(const QString &id)
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<NoteWindow *>(widget)) {
                if (window->isVisible() && window->note().id == id)
                    return window;
            }
        }
        return nullptr;
    }

    // Docking hides the note window and shows one rail tab; show/hide all and
    // expanding must keep the docked state consistent.
    void dockExpandAndVisibility()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);

        QVERIFY(manager.dockNote(id, DockEdge::Left, screen->name()));
        QCOMPARE(manager.notes().first().dockEdge, DockEdge::Left);
        QCOMPARE(manager.notes().first().dockScreen, screen->name());
        const Note stored = store.loadAll().first();
        QCOMPARE(stored.dockEdge, DockEdge::Left);
        QCOMPARE(stored.dockScreen, screen->name());
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(!visibleWindowFor(id));

        manager.hideAll();
        QCOMPARE(manager.notes().first().hidden, true);
        QCOMPARE(visibleDockRails(), 0);
        manager.showAll();
        QCOMPARE(manager.notes().first().hidden, false);
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(!visibleWindowFor(id));

        manager.expandDockedNote(id);
        QCOMPARE(manager.notes().first().dockEdge, DockEdge::None);
        QVERIFY(manager.notes().first().dockScreen.isEmpty());
        QCOMPARE(visibleDockRails(), 0);
        QVERIFY(visibleWindowFor(id));

        // Archiving a docked note must clear the dock state and remove the rail.
        QVERIFY(manager.dockNote(id, DockEdge::Right, screen->name()));
        QCOMPARE(visibleDockRails(), 1);
        manager.archiveNote(id);
        QCOMPARE(manager.notes().first().dockEdge, DockEdge::None);
        QVERIFY(manager.notes().first().archived);
        QCOMPARE(visibleDockRails(), 0);
    }

    void hideShowDoesNotOverwriteHidden()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        QCOMPARE(manager.notes().size(), 1);
        const QString id = manager.notes().first().id;

        NoteWindow *window = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<NoteWindow *>(widget)) {
                if (candidate->note().id == id) {
                    window = candidate;
                    break;
                }
            }
        }
        QVERIFY(window);

        // Close through the window itself: closeEvent sets the window-local
        // hidden flag to true. The manager must not copy that stale flag back
        // when the note is shown again and later autosaved.
        window->close();
        QCOMPARE(store.loadAll().first().hidden, true);

        manager.showAll();
        QCOMPARE(store.loadAll().first().hidden, false);

        window->flushSave();
        const QList<Note> reloaded = store.loadAll();
        QCOMPARE(reloaded.size(), 1);
        QCOMPARE(reloaded.first().id, id);
        QCOMPARE(reloaded.first().hidden, false);
    }

    void archiveRestore()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;

        manager.archiveNote(id);
        QCOMPARE(manager.archivedCount(), 1);
        QCOMPARE(store.loadAll().first().archived, true);

        manager.restoreNote(id);
        QCOMPARE(manager.archivedCount(), 0);
        QCOMPARE(store.loadAll().first().archived, false);
    }

    void deleteSuccessAndFailure()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString firstId = manager.notes().first().id;

        QVERIFY(manager.deleteNotePermanently(firstId));
        QVERIFY(!QFile::exists(store.noteFilePath(firstId)));
        QCOMPARE(manager.notes().size(), 0);

        manager.createNote();
        QCOMPARE(manager.notes().size(), 1);
        const QString secondId = manager.notes().first().id;
        QFile::setPermissions(store.notesDir(),
                              QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        QVERIFY(!manager.deleteNotePermanently(secondId));
        QCOMPARE(manager.notes().size(), 1);
        QFile::setPermissions(store.notesDir(),
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
};

QTEST_MAIN(TestNoteManager)
#include "tst_notemanager.moc"
