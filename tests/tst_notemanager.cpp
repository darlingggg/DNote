#include <QtTest>

#include "EditorToolBar.h"
#include "DockRail.h"
#include "IconButton.h"
#include "IconFactory.h"
#include "NoteEditor.h"
#include "NoteManager.h"
#include "NoteStore.h"
#include "NoteTopBar.h"
#include "NoteWindow.h"
#include "PreferencesWindow.h"
#include "Settings.h"
#include "Theme.h"
#include "Toast.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUuid>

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

    void toolbarHasNoStyleOrFontSizeCombos()
    {
        EditorToolBar toolbar;
        QVERIFY(toolbar.findChildren<QComboBox *>().isEmpty());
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

    static DockRail *visibleDockRail()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *rail = qobject_cast<DockRail *>(widget)) {
                if (rail->isVisible())
                    return rail;
            }
        }
        return nullptr;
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
        // Docking is an in-memory UI state and must not write the note file.
        const Note stored = store.loadAll().first();
        QCOMPARE(stored.dockEdge, DockEdge::None);
        QVERIFY(stored.dockScreen.isEmpty());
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

    void expandingDockedNotePlacesFirstClickCaretAtClick()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>hello world</p><p>second line</p>");
        note.plainText = QStringLiteral("hello world\nsecond line");
        QVERIFY(store.save(note));

        NoteManager manager(&store, &settings);
        manager.load();
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        QVERIFY(manager.dockNote(note.id, DockEdge::Left, screen->name()));
        QCOMPARE(visibleDockRails(), 1);

        manager.expandDockedNote(note.id);
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        QApplication::processEvents();
        QVERIFY(editor->isReadOnly());

        QTextCursor probe(editor->document()->firstBlock());
        probe.setPosition(probe.position() + 6);
        const QRect rect = editor->cursorRect(probe);
        const QPoint click(rect.center().x() + 2, rect.center().y());
        const int expected = editor->cursorForPosition(click).position();
        QVERIFY(expected > 0);
        QVERIFY(expected < editor->document()->firstBlock().length() - 1);

        QMouseEvent press(QEvent::MouseButtonPress, click, click,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(editor->viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, click, click,
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(editor->viewport(), &release);
        QApplication::processEvents();

        QVERIFY(!editor->isReadOnly());
        QCOMPARE(editor->textCursor().position(), expected);
    }

    void dockedTabCarriesPreviewTextAndPaper()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.color = NoteColor::Pink;
        note.customColor = QStringLiteral("#202126");
        note.contentHtml = QStringLiteral("<p>第一行</p><p>第二行内容</p>");
        note.plainText = QStringLiteral("第一行\n第二行内容");
        QVERIFY(store.save(note));

        NoteManager manager(&store, &settings);
        manager.load();
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        QVERIFY(manager.dockNote(note.id, DockEdge::Left, screen->name()));
        DockRail *rail = visibleDockRail();
        QVERIFY(rail);
        QCOMPARE(rail->tabs().size(), 1);
        const DockTab tab = rail->tabs().first();
        QCOMPARE(tab.title, QStringLiteral("第一行"));
        QCOMPARE(tab.preview, QStringLiteral("第一行 第二行内容"));
        QCOMPARE(tab.paper, Theme::notePalette(NoteColor::Pink, QStringLiteral("#202126")).paper);
    }

    void collapseButtonDocksToNearestEdge()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;

        manager.collapseNote(id);
        QVERIFY(manager.notes().first().dockEdge != DockEdge::None);
        QVERIFY(!visibleWindowFor(id));
        QCOMPARE(visibleDockRails(), 1);

        manager.expandDockedNote(id);
        QVERIFY(manager.notes().first().dockEdge == DockEdge::None);
        QVERIFY(visibleWindowFor(id));
        QCOMPARE(visibleDockRails(), 0);
    }

    void collapseReusesExistingDockRail()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString firstId = manager.notes().first().id;
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);

        QVERIFY(manager.dockNote(firstId, DockEdge::Left, screen->name()));
        DockRail *rail = visibleDockRail();
        QVERIFY(rail);
        QCOMPARE(rail->edge(), DockEdge::Left);

        // A second note docked to the opposite edge still joins the same rail.
        manager.createNote(NoteColor::Blue);
        const QString secondId = manager.notes().last().id;
        QVERIFY(manager.dockNote(secondId, DockEdge::Right, screen->name()));
        const Note second = manager.notes().last();
        QCOMPARE(second.dockEdge, DockEdge::Left);
        QCOMPARE(second.dockScreen, screen->name());
        rail = visibleDockRail();
        QVERIFY(rail);
        QCOMPARE(rail->edge(), DockEdge::Left);
        QCOMPARE(rail->tabs().size(), 2);
        QCOMPARE(visibleDockRails(), 1);

        // Collapsing another note appends to that container as well.
        manager.createNote(NoteColor::Mint);
        const QString thirdId = manager.notes().last().id;
        manager.collapseNote(thirdId);
        const Note third = manager.notes().last();
        QCOMPARE(third.dockEdge, DockEdge::Left);
        QCOMPARE(third.dockScreen, screen->name());
        rail = visibleDockRail();
        QVERIFY(rail);
        QCOMPARE(rail->tabs().size(), 3);
        QCOMPARE(visibleDockRails(), 1);
    }

    void ctrlFInViewModeWindowOpensFindBar()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>alpha beta alpha</p>");
        note.plainText = QStringLiteral("alpha beta alpha");
        QVERIFY(store.save(note));

        NoteManager manager(&store, &settings);
        manager.load();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->setFocus();
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QApplication::processEvents();

        QWidget *bar = editor->viewport()->findChild<QWidget *>(QStringLiteral("findBar"));
        QVERIFY(bar && bar->isVisible());
        auto *query = bar->findChild<QLineEdit *>(QStringLiteral("findEdit"));
        QVERIFY(query);
        query->setText(QStringLiteral("alpha"));
        QApplication::processEvents();
        QCOMPARE(editor->extraSelections().size(), 2);
        QVERIFY(editor->isReadOnly());

        // Escape closes the find bar instead of collapsing the whole note.
        QTest::keyClick(query, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!bar->isVisible());
        QVERIFY(editor->extraSelections().isEmpty());
        QCOMPARE(manager.notes().first().dockEdge, DockEdge::None);
        QVERIFY(visibleWindowFor(note.id));
    }

    void escapeInFocusedNoteCollapsesToRail()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;
        NoteWindow *window = visibleWindowFor(id);
        QVERIFY(window);
        window->raise();
        window->activateWindow();
        window->setEditing(true);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        editor->setFocus();
        QApplication::processEvents();

        QTest::keyClick(editor, Qt::Key_Escape);
        QVERIFY(manager.notes().first().dockEdge != DockEdge::None);
        QVERIFY(!visibleWindowFor(id));
        QCOMPARE(visibleDockRails(), 1);
    }

    void escapeInViewModeNoteCollapsesToRail()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;
        NoteWindow *window = visibleWindowFor(id);
        QVERIFY(window);
        window->raise();
        window->activateWindow();
        window->setEditing(false);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        editor->setFocus();
        QApplication::processEvents();

        QTest::keyClick(editor, Qt::Key_Escape);
        QVERIFY(manager.notes().first().dockEdge != DockEdge::None);
        QVERIFY(!visibleWindowFor(id));
        QCOMPARE(visibleDockRails(), 1);
    }

    void escapeClosesSlashMenuBeforeCollapsingNote()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;
        NoteWindow *window = visibleWindowFor(id);
        QVERIFY(window);
        window->raise();
        window->activateWindow();
        window->setEditing(true);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        editor->setFocus();
        editor->openInsertMenu();
        QVERIFY(editor->isSlashMenuVisible());

        QTest::keyClick(editor, Qt::Key_Escape);
        QVERIFY(!editor->isSlashMenuVisible());
        QVERIFY(manager.notes().first().dockEdge == DockEdge::None);
        QVERIFY(visibleWindowFor(id));

        QTest::keyClick(editor, Qt::Key_Escape);
        QVERIFY(manager.notes().first().dockEdge != DockEdge::None);
        QVERIFY(!visibleWindowFor(id));
        QCOMPARE(visibleDockRails(), 1);
    }

    void collapseSkipsDiskSaveAndPreservesUnsavedContent()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.color = NoteColor::Blue;
        note.fontPointSize = 16;
        note.opacity = 0.8;
        note.pinned = false;
        note.geometry = QRect(100, 60, 420, 520);
        note.reminderAt = QDateTime::currentDateTime().addDays(1);
        note.contentHtml = QStringLiteral("<p>saved content</p>");
        note.plainText = QStringLiteral("saved content");
        QVERIFY(store.save(note));
        const Note savedNote = store.loadAll().first();

        NoteManager manager(&store, &settings);
        manager.load();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        const QRect windowGeometry = window->geometry();
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->setEditing(true);
        editor->moveCursor(QTextCursor::End);
        QTest::keyClicks(editor, QStringLiteral(" unsaved"));
        QApplication::processEvents();
        QVERIFY(editor->toPlainText().contains(QStringLiteral("unsaved")));

        manager.collapseNote(note.id);

        const Note collapsed = manager.notes().first();
        QVERIFY(collapsed.dockEdge != DockEdge::None);
        QCOMPARE(collapsed.geometry, windowGeometry);
        QCOMPARE(collapsed.color, NoteColor::Blue);
        QCOMPARE(collapsed.fontPointSize, 16);
        QCOMPARE(collapsed.opacity, 0.8);
        QVERIFY(!collapsed.pinned);
        QCOMPARE(collapsed.reminderAt, note.reminderAt);
        QVERIFY(collapsed.plainText.contains(QStringLiteral("unsaved")));
        QVERIFY(!visibleWindowFor(note.id));
        QCOMPARE(visibleDockRails(), 1);
        // The debounced save must not land after the window hides either.
        QTest::qWait(600);
        const QList<Note> storedAfterCollapse = store.loadAll();
        QCOMPARE(storedAfterCollapse.size(), 1);
        QCOMPARE(storedAfterCollapse.first().toJson(), savedNote.toJson());
        QCOMPARE(storedAfterCollapse.first().dockEdge, DockEdge::None);

        manager.expandDockedNote(note.id);
        NoteWindow *expanded = visibleWindowFor(note.id);
        QVERIFY(expanded);
        NoteEditor *expandedEditor = expanded->findChild<NoteEditor *>();
        QVERIFY(expandedEditor);
        QVERIFY(expandedEditor->toPlainText().contains(QStringLiteral("unsaved")));
        QCOMPARE(manager.notes().first().color, NoteColor::Blue);
        QCOMPARE(manager.notes().first().fontPointSize, 16);
        QCOMPARE(manager.notes().first().opacity, 0.8);
        QVERIFY(!manager.notes().first().pinned);
    }

    void escapeInEditModeSkipsDiskSave()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>saved content</p>");
        note.plainText = QStringLiteral("saved content");
        QVERIFY(store.save(note));
        const Note savedNote = store.loadAll().first();

        NoteManager manager(&store, &settings);
        manager.load();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->setEditing(true);
        editor->moveCursor(QTextCursor::End);
        QTest::keyClicks(editor, QStringLiteral(" typed"));
        QApplication::processEvents();
        QVERIFY(editor->toPlainText().contains(QStringLiteral("typed")));

        QTest::keyClick(editor, Qt::Key_Escape);
        QApplication::processEvents();

        QVERIFY(manager.notes().first().dockEdge != DockEdge::None);
        QVERIFY(!visibleWindowFor(note.id));
        QCOMPARE(visibleDockRails(), 1);
        QTest::qWait(600);
        const QList<Note> storedAfterCollapse = store.loadAll();
        QCOMPARE(storedAfterCollapse.size(), 1);
        QCOMPARE(storedAfterCollapse.first().toJson(), savedNote.toJson());
        QCOMPARE(storedAfterCollapse.first().dockEdge, DockEdge::None);

        manager.expandDockedNote(note.id);
        NoteWindow *expanded = visibleWindowFor(note.id);
        QVERIFY(expanded);
        NoteEditor *expandedEditor = expanded->findChild<NoteEditor *>();
        QVERIFY(expandedEditor);
        QVERIFY(expandedEditor->toPlainText().contains(QStringLiteral("typed")));
    }

    void failedSaveDoesNotBlockDock()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        // A directory at the database path blocks opening the SQLite store so
        // every save fails, while docking must still work from memory.
        QVERIFY(QDir().mkpath(directory.path() + QStringLiteral("/dnote.db")));

        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        QVERIFY(visibleWindowFor(id));

        QVERIFY(manager.dockNote(id, DockEdge::Left, screen->name()));
        QVERIFY(!visibleWindowFor(id));
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(manager.notes().first().dockEdge != DockEdge::None);
    }

    void railDragMovesDockedNoteToNewEdge()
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
        QCOMPARE(visibleDockRails(), 1);

        DockRail *rail = visibleDockRail();
        QVERIFY(rail);
        const QPoint local(10, 18);
        const QPoint global = rail->mapToGlobal(local);
        const QPoint target(screen->availableGeometry().right() - 10, global.y());
        QMouseEvent press(QEvent::MouseButtonPress, local, global,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(rail, &press);
        QMouseEvent move(QEvent::MouseMove, local + (target - global), target,
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(rail, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, local + (target - global), target,
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(rail, &release);
        QApplication::processEvents();

        QCOMPARE(manager.notes().first().dockEdge, DockEdge::Right);
        QCOMPARE(store.loadAll().first().dockEdge, DockEdge::Right);
        QCOMPARE(visibleDockRails(), 1);
    }

    void deactivationKeepsWindowSize()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        // Start with an empty note so the old content-height shrink would
        // certainly have reduced the resized window.
        settings.setFirstRun(false);
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;
        NoteWindow *window = visibleWindowFor(id);
        QVERIFY(window);
        QVERIFY(!window->isActiveWindow());
        QVERIFY(!window->underMouse());
        window->resize(520, 620);
        window->setEditing(true);
        auto *topBar = window->findChild<NoteTopBar *>();
        auto *toolBar = window->findChild<EditorToolBar *>();
        QVERIFY(topBar);
        QVERIFY(toolBar);
        QVERIFY(topBar->isVisible());
        QVERIFY(toolBar->isVisible());
        const QSize before = window->size();

        QEvent activation(QEvent::ActivationChange);
        QApplication::sendEvent(window, &activation);
        QApplication::processEvents();

        QCOMPARE(window->size(), before);
        QVERIFY(!window->isEditing());
        QVERIFY(topBar->isVisible());
        QVERIFY(!toolBar->isVisible());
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
        QVERIFY(store.loadAll().isEmpty());
        QCOMPARE(manager.notes().size(), 0);

        manager.createNote();
        QCOMPARE(manager.notes().size(), 1);
        const QString secondId = manager.notes().first().id;
        const QString dbPath = store.databasePath();
        QStringList readonlyPaths;
        readonlyPaths << dbPath;
        if (QFile::exists(dbPath + QStringLiteral("-wal")))
            readonlyPaths << dbPath + QStringLiteral("-wal");
        if (QFile::exists(dbPath + QStringLiteral("-shm")))
            readonlyPaths << dbPath + QStringLiteral("-shm");
        QVERIFY(QFile::setPermissions(store.rootPath(),
                                      QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        for (const QString &path : readonlyPaths)
            QVERIFY(QFile::setPermissions(path, QFileDevice::ReadOwner));
        QCOMPARE(manager.deleteNotePermanently(secondId), false);
        QCOMPARE(manager.notes().size(), 1);
        QVERIFY(QFile::setPermissions(store.rootPath(),
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                          | QFileDevice::ExeOwner));
        for (const QString &path : readonlyPaths)
            QVERIFY(QFile::setPermissions(path,
                                          QFileDevice::ReadOwner | QFileDevice::WriteOwner));
    }
    void emptyNotesSkipDeleteConfirmation()
    {
        Note empty;
        QVERIFY(!NoteManager::requiresDeleteConfirmation(empty));

        Note withText = empty;
        withText.plainText = QStringLiteral("hello");
        QVERIFY(NoteManager::requiresDeleteConfirmation(withText));

        Note withImage = empty;
        withImage.attachments = {QStringLiteral("/tmp/image.png")};
        QVERIFY(NoteManager::requiresDeleteConfirmation(withImage));

        Note withTable = empty;
        withTable.contentHtml = QStringLiteral("<table><tr><td></td></tr></table>");
        QVERIFY(NoteManager::requiresDeleteConfirmation(withTable));
    }

    void pinButtonSwitchesBetweenPinAndPinOff()
    {
        NoteTopBar bar;
        IconButton *pin = nullptr;
        for (IconButton *button : bar.findChildren<IconButton *>()) {
            if (button->toolTip() == QStringLiteral("取消置顶")
                || button->toolTip() == QStringLiteral("置顶")) {
                pin = button;
                break;
            }
        }
        QVERIFY(pin);
        const QColor ink = Theme::notePalette(NoteColor::Yellow).ink;
        bar.setPinned(true);
        QCOMPARE(pin->toolTip(), QStringLiteral("取消置顶"));
        const QImage pinned = pin->icon().pixmap(22, 22).toImage().convertToFormat(QImage::Format_ARGB32);
        const QImage expectedPin = IconFactory::make(IconType::Pin, ink, 22)
                                       .pixmap(22, 22)
                                       .toImage()
                                       .convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(pinned, expectedPin);
        bar.setPinned(false);
        QCOMPARE(pin->toolTip(), QStringLiteral("置顶"));
        const QImage unpinned = pin->icon().pixmap(22, 22).toImage().convertToFormat(QImage::Format_ARGB32);
        const QImage expectedPinOff = IconFactory::make(IconType::PinOff, ink, 22)
                                          .pixmap(22, 22)
                                          .toImage()
                                          .convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(unpinned, expectedPinOff);
        QVERIFY(pinned != unpinned);
    }

    void legacyNoteMigratesAndPersistsOnHide()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        const Theme::NotePalette oldPalette = Theme::notePalette(NoteColor::Blue);
        Note legacy;
        legacy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        legacy.color = NoteColor::Blue;
        legacy.fontPointSize = 13;
        legacy.layoutVersion = 1;
        legacy.contentHtml = QStringLiteral(
            "<p><span style=\"font-size:13pt\">body</span></p>"
            "<h1><span style=\"font-size:19pt\">title</span></h1>"
            "<p style=\"margin-left:16px; color:%1\">quote</p>"
            "<p style=\"margin-left:60px\">☐ task</p>")
            .arg(oldPalette.secondary.name());
        legacy.plainText = QStringLiteral("body\ntitle\nquote\n☐ task");
        QVERIFY(store.save(legacy));

        NoteManager manager(&store, &settings);
        manager.load();
        NoteWindow *window = visibleWindowFor(legacy.id);
        QVERIFY(window);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);

        auto findBlock = [editor](const QString &text) {
            for (QTextBlock block = editor->document()->firstBlock(); block.isValid(); block = block.next()) {
                if (block.text().startsWith(text))
                    return block;
            }
            return QTextBlock();
        };
        const QTextBlock bodyBlock = findBlock(QStringLiteral("body"));
        const QTextBlock titleBlock = findBlock(QStringLiteral("title"));
        const QTextBlock quoteBlock = findBlock(QStringLiteral("quote"));
        const QTextBlock todoBlock = findBlock(QStringLiteral("☐"));
        QVERIFY(bodyBlock.isValid());
        QVERIFY(titleBlock.isValid());
        QVERIFY(quoteBlock.isValid());
        QVERIFY(todoBlock.isValid());
        QTextCursor bodyProbe(bodyBlock);
        bodyProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(bodyProbe.charFormat().fontPointSize(), 11.0);
        QTextCursor titleProbe(titleBlock);
        titleProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(titleProbe.charFormat().fontPointSize(), 21.0);
        QCOMPARE(quoteBlock.blockFormat().leftMargin(), 10.0);
        QTextCursor quoteProbe(quoteBlock);
        quoteProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(quoteProbe.charFormat().foreground().color(), oldPalette.ink);
        QCOMPARE(todoBlock.blockFormat().leftMargin(), 72.0);

        // Hiding/closing must flush the migrated HTML and layout version.
        window->close();
        QApplication::processEvents();
        const QList<Note> saved = store.loadAll();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.first().layoutVersion, 2);
        QCOMPARE(saved.first().fontPointSize, 11);
        QVERIFY(saved.first().hidden);
        QVERIFY(saved.first().contentHtml.contains(QStringLiteral("11pt")));
        QVERIFY(!saved.first().contentHtml.contains(QStringLiteral("13pt")));
        QVERIFY(!saved.first().contentHtml.contains(QStringLiteral("19pt")));

        // Reopening the migrated HTML must be idempotent for nested todo levels.
        NoteEditor reloaded;
        reloaded.loadHtml(saved.first().contentHtml);
        QTextBlock reloadedTodo;
        for (QTextBlock block = reloaded.document()->firstBlock(); block.isValid(); block = block.next()) {
            if (block.text().startsWith(QStringLiteral("☐"))) {
                reloadedTodo = block;
                break;
            }
        }
        QVERIFY(reloadedTodo.isValid());
        QCOMPARE(reloadedTodo.blockFormat().leftMargin(), 72.0);
    }

    void topBarFitsMinimumNoteWidth()
    {
        NoteTopBar topBar;
        topBar.resize(Theme::NoteMinWidth, Theme::TopBarHeight);
        topBar.layout()->activate();
        QVERIFY2(topBar.layout()->minimumSize().width() <= topBar.width(),
                 qPrintable(QStringLiteral("top bar needs %1 px but only %2 px are available")
                                .arg(topBar.layout()->minimumSize().width())
                                .arg(topBar.width())));
    }

    void topBarCopiesMarkdownToClipboard()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<h1>标题</h1><p>正文</p>");
        note.plainText = QStringLiteral("标题\n正文");
        QVERIFY(store.save(note));

        NoteManager manager(&store, &settings);
        manager.load();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        NoteTopBar *topBar = window->findChild<NoteTopBar *>();
        QVERIFY(topBar);
        IconButton *copyButton = nullptr;
        for (IconButton *button : window->findChildren<IconButton *>()) {
            if (button->iconType() == IconType::Markdown) {
                copyButton = button;
                break;
            }
        }
        QVERIFY(copyButton);
        QCOMPARE(copyButton->toolTip(), QStringLiteral("复制为 Markdown"));
        QHBoxLayout *layout = qobject_cast<QHBoxLayout *>(topBar->layout());
        QVERIFY(layout);
        int appearanceIndex = -1;
        int copyIndex = -1;
        int newIndex = -1;
        for (int i = 0; i < layout->count(); ++i) {
            auto *button = qobject_cast<IconButton *>(layout->itemAt(i)->widget());
            if (!button)
                continue;
            if (button->iconType() == IconType::Palette)
                appearanceIndex = i;
            else if (button->iconType() == IconType::Markdown)
                copyIndex = i;
            else if (button->iconType() == IconType::Plus)
                newIndex = i;
        }
        QVERIFY(appearanceIndex >= 0 && appearanceIndex < copyIndex && copyIndex < newIndex);
        QSignalSpy copiedSpy(window, &NoteWindow::markdownCopied);
        QApplication::clipboard()->clear();
        QTest::mouseClick(copyButton, Qt::LeftButton);
        QApplication::processEvents();
        QCOMPARE(copiedSpy.count(), 1);
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("# 标题\n\n正文"));
        const QString toastText = QStringLiteral("已复制markdown格式到粘贴板");
        Toast *toast = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *candidate = qobject_cast<Toast *>(widget);
            if (!candidate || !candidate->isVisible())
                continue;
            QLabel *label = candidate->findChild<QLabel *>();
            if (label && label->text() == toastText) {
                toast = candidate;
                break;
            }
        }
        QVERIFY(toast);
        QLabel *toastLabel = toast->findChild<QLabel *>();
        QVERIFY(toastLabel);
        QCOMPARE(toastLabel->text(), toastText);
        QPushButton *undoButton = toast->findChild<QPushButton *>();
        QVERIFY(undoButton);
        QVERIFY(undoButton->isHidden());
        const QRect noteCard = window->geometry().adjusted(
            Theme::ShadowMargin, Theme::ShadowMargin,
            -Theme::ShadowMargin, -Theme::ShadowMargin);
        QCOMPARE(toast->geometry().bottom(), noteCard.bottom() - 20);
        QVERIFY(qAbs(toast->geometry().center().x() - noteCard.center().x()) <= 1);
    }

    void preferencesShowsBuiltinFontAndResetsToIt()
    {
        PreferencesWindow preferences;
        auto findButton = [&preferences](const QString &text) -> QPushButton * {
            for (QPushButton *button : preferences.findChildren<QPushButton *>()) {
                if (button->text() == text)
                    return button;
            }
            return nullptr;
        };
        QPushButton *fontButton = findButton(QStringLiteral("JetBrains Mono（内置）"));
        QVERIFY(fontButton);
        QPushButton *resetButton = findButton(QStringLiteral("恢复内置字体"));
        QVERIFY(resetButton);
        QVERIFY(resetButton->isHidden());

        QSignalSpy spy(&preferences, &PreferencesWindow::defaultFontFamilyChanged);
        preferences.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
        QCOMPARE(fontButton->text(), QStringLiteral("DejaVu Sans"));
        QVERIFY(!resetButton->isHidden());

        resetButton->click();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toString(), QString());
        QCOMPARE(fontButton->text(), QStringLiteral("JetBrains Mono（内置）"));
        QVERIFY(resetButton->isHidden());
    }
};

QTEST_MAIN(TestNoteManager)
#include "tst_notemanager.moc"
