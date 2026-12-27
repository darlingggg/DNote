#include <QtTest>

#include "EditorToolBar.h"
#include "DNoteVersion.h"
#include "DockRail.h"
#include "AiResultPopup.h"
#include "IconButton.h"
#include "IconFactory.h"
#include "LibraryWindow.h"
#include "NewNoteLocationDialog.h"
#include "NoteEditor.h"
#include "NoteManager.h"
#include "NoteStore.h"
#include "NoteTopBar.h"
#include "NoteWindow.h"
#include "PreferencesWindow.h"
#include "RecallWindow.h"
#include "Settings.h"
#include "Theme.h"
#include "Toast.h"
#include "TransferProgressDialog.h"
#include "controller/AiController.h"
#include "memory/MemoryExtractor.h"
#include "memory/MemoryStore.h"
#include "fakecloud.h"
#include "mockhttpserver.h"
#include "update/UpdateService.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QStackedWidget>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>

#include <functional>

using namespace fakecloud;

namespace {

struct ScopedApplicationPalette
{
    explicit ScopedApplicationPalette(const QPalette &palette)
        : original(QApplication::palette())
    {
        QApplication::setPalette(palette);
    }

    ~ScopedApplicationPalette()
    {
        QApplication::setPalette(original);
    }

    QPalette original;
};

QPalette darkTestPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#202020")));
    palette.setColor(QPalette::WindowText, Qt::white);
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#303030")));
    palette.setColor(QPalette::Text, Qt::white);
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#303030")));
    palette.setColor(QPalette::ButtonText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#D0D0D0")));
    return palette;
}

} // namespace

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

    static LibraryWindow *visibleEmbeddedLibrary()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *preferences = qobject_cast<PreferencesWindow *>(widget);
            if (!preferences || !preferences->isVisible())
                continue;
            auto *library = preferences->findChild<LibraryWindow *>(
                QStringLiteral("embeddedLibrary"));
            if (library && library->isVisible())
                return library;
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

        // Storing a docked note in the library clears the dock state and removes the rail.
        QVERIFY(manager.dockNote(id, DockEdge::Right, screen->name()));
        QCOMPARE(visibleDockRails(), 1);
        manager.storeNote(id);
        QCOMPARE(manager.notes().first().dockEdge, DockEdge::None);
        QVERIFY(manager.notes().first().inLibrary);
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

    void libraryStoreAndRestore()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString id = manager.notes().first().id;

        manager.storeNote(id);
        QCOMPARE(manager.libraryCount(), 1);
        QCOMPARE(store.loadAll().first().inLibrary, true);

        manager.restoreNote(id);
        QCOMPARE(manager.libraryCount(), 0);
        QCOMPARE(store.loadAll().first().inLibrary, false);
    }

    void libraryWindowViewKeepsNoteInLibrary()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note libraryNote;
        libraryNote.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        libraryNote.inLibrary = true;
        libraryNote.location = QStringLiteral("英语/语法");
        libraryNote.createdAt = QDateTime::currentDateTime();
        libraryNote.updatedAt = libraryNote.createdAt;
        libraryNote.contentHtml = QStringLiteral("<p>语法笔记</p>");
        libraryNote.plainText = QStringLiteral("语法笔记");
        QVERIFY(store.save(libraryNote));

        NoteManager manager(&store, &settings);
        manager.load();
        QCOMPARE(manager.libraryCount(), 1);
        QCOMPARE(manager.activeCount(), 0);
        QVERIFY(!visibleWindowFor(libraryNote.id));

        manager.showLibrary();
        LibraryWindow *libraryWindow = visibleEmbeddedLibrary();
        QVERIFY(libraryWindow);
        auto *viewButton =
            libraryWindow->findChild<QToolButton *>(QStringLiteral("libraryViewButton"));
        auto *restoreButton =
            libraryWindow->findChild<QToolButton *>(QStringLiteral("libraryRestoreButton"));
        QVERIFY(viewButton);
        QCOMPARE(viewButton->text(), QStringLiteral("查看"));
        QVERIFY(!restoreButton);

        QSignalSpy viewSpy(libraryWindow, &LibraryWindow::viewRequested);
        viewButton->click();
        QApplication::processEvents();
        QCOMPARE(viewSpy.count(), 1);
        QCOMPARE(viewSpy.takeFirst().at(0).toString(), libraryNote.id);
        NoteWindow *window = visibleWindowFor(libraryNote.id);
        QVERIFY(window);
        QVERIFY(!window->isEditing());
        QCOMPARE(manager.libraryCount(), 1);
        QCOMPARE(manager.activeCount(), 0);
        Note stored = store.loadAll().first();
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));
        // Opening a view window must not write the note or change its timestamp.
        QCOMPARE(stored.updatedAt, libraryNote.updatedAt);

        // Saving edits inside the view window keeps the note in its folder and
        // refreshes the visible library row without rebuilding the whole tree.
        auto rowFor = [libraryWindow](const QString &id) -> QWidget * {
            for (QWidget *row : libraryWindow->findChildren<QWidget *>(
                     QStringLiteral("libraryNoteRow"))) {
                if (row->isVisible() && row->property("noteId").toString() == id)
                    return row;
            }
            return nullptr;
        };
        QWidget *row = rowFor(libraryNote.id);
        QVERIFY(row);
        auto *titleLabel = row->findChild<QLabel *>(QStringLiteral("libraryNoteTitle"));
        auto *metaLabel = row->findChild<QLabel *>(QStringLiteral("libraryNoteMeta"));
        QVERIFY(titleLabel);
        QVERIFY(metaLabel);
        QCOMPARE(titleLabel->text(), QStringLiteral("语法笔记"));
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->setEditing(true);
        editor->setFocus();
        QApplication::processEvents();
        QTest::keyClicks(editor, QStringLiteral(" renamed"));
        window->flushSave();
        QApplication::processEvents();
        stored = store.loadAll().first();
        QVERIFY(stored.plainText.contains(QStringLiteral("renamed")));
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));
        QVERIFY(titleLabel->text().contains(QStringLiteral("renamed")));
        QVERIFY(metaLabel->text().contains(QStringLiteral("英语/语法")));

        // The window's own hide button hides the view without writing a
        // desktop hidden flag into the library note.
        QToolButton *hideButton = nullptr;
        for (QToolButton *button : window->findChildren<QToolButton *>()) {
            if (button->toolTip() == QStringLiteral("暂时收起")) {
                hideButton = button;
                break;
            }
        }
        QVERIFY(hideButton);
        hideButton->click();
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(libraryNote.id));
        stored = store.loadAll().first();
        QCOMPARE(stored.hidden, false);
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));

        manager.showAll();
        QApplication::processEvents();
        QVERIFY(visibleWindowFor(libraryNote.id));
        manager.hideAll();
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(libraryNote.id));
        stored = store.loadAll().first();
        QCOMPARE(stored.hidden, false);
        QCOMPARE(stored.inLibrary, true);
        manager.toggleNotes();
        QApplication::processEvents();
        QVERIFY(visibleWindowFor(libraryNote.id));

        // Hitting the store button while already in the library closes only
        // the view window and never creates a restore/undo path or toast.
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *toast = qobject_cast<Toast *>(widget))
                toast->hide();
        }
        IconButton *storeButton = nullptr;
        for (IconButton *button : window->findChildren<IconButton *>()) {
            if (button->iconType() == IconType::CheckCircle) {
                storeButton = button;
                break;
            }
        }
        QVERIFY(storeButton);
        storeButton->click();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(libraryNote.id));
        bool hasStoreToast = false;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *toast = qobject_cast<Toast *>(widget);
            auto *label = toast && toast->isVisible()
                ? toast->findChild<QLabel *>()
                : nullptr;
            if (label && label->text() == QStringLiteral("便签已入库"))
                hasStoreToast = true;
        }
        QVERIFY(!hasStoreToast);
        QCOMPARE(manager.libraryCount(), 1);
        QCOMPARE(manager.activeCount(), 0);
        stored = store.loadAll().first();
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));
        libraryWindow->window()->close();
    }

    void libraryViewEditReorganizesMemory()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            const QJsonObject request = QJsonDocument::fromJson(body).object();
            const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
            const QString user = messages.at(1).toObject()
                                     .value(QStringLiteral("content")).toString();
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            QJsonArray results;
            for (const QJsonValue &value : payload.value(QStringLiteral("notes")).toArray()) {
                const QString key = value.toObject()
                                        .value(QStringLiteral("note_id")).toString();
                QJsonArray memories;
                memories.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("fact")},
                                            {QStringLiteral("title"), QStringLiteral("整理结果")},
                                            {QStringLiteral("content"), QStringLiteral("新记忆内容")}});
                results.append(QJsonObject{
                    {QStringLiteral("note_id"), key},
                    {QStringLiteral("summary"), QStringLiteral("新摘要")},
                    {QStringLiteral("event_time"), QJsonValue()},
                    {QStringLiteral("keywords"), QJsonArray{QStringLiteral("新关键词")}},
                    {QStringLiteral("memories"), memories}});
            }
            const QString content = QString::fromUtf8(
                QJsonDocument(QJsonObject{{QStringLiteral("notes"), results}})
                    .toJson(QJsonDocument::Compact));
            return MockResponse{200, apiSuccessBody(content).toUtf8(), QByteArray(), 0};
        };

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QJsonObject options;
        options.insert(QStringLiteral("baseURL"),
                       QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
        options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
        QJsonObject provider;
        provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
        provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
        provider.insert(QStringLiteral("options"), options);
        provider.insert(QStringLiteral("models"),
                        QJsonObject{{QStringLiteral("model-a"), QJsonObject()}});
        QFile configFile(configPath);
        QVERIFY(configFile.open(QIODevice::WriteOnly));
        configFile.write(QJsonDocument(QJsonObject{
            {QStringLiteral("provider"),
             QJsonObject{{QStringLiteral("good"), provider}}}}).toJson(QJsonDocument::Compact));
        configFile.close();

        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.inLibrary = true;
        note.location = QStringLiteral("学习/复习");
        note.contentHtml = QStringLiteral("<p>原始记忆</p>");
        note.plainText = QStringLiteral("原始记忆");
        QVERIFY(store.save(note));
        MemoryStore memoryStore(store.databasePath());
        MemoryItem oldMemory;
        oldMemory.kind = MemoryKind::Fact;
        oldMemory.title = QStringLiteral("旧记忆");
        oldMemory.content = QStringLiteral("旧记忆内容");
        QString memoryError;
        QVERIFY2(memoryStore.replaceNoteMemories(
                     note.id, MemoryStore::contentHash(note.plainText), {oldMemory},
                     QDateTime::currentDateTime(), kMemoryExtractorVersion, &memoryError),
                 qPrintable(memoryError));
        QVERIFY(!memoryStore.isNotePending(note));

        NoteManager manager(&store, &settings);
        manager.aiController()->setOpenCodeConfigPath(configPath);
        manager.aiController()->setSelectionStorePath(selectionPath);
        manager.memoryExtractor()->setOpenCodeConfigPath(configPath);
        manager.memoryExtractor()->setSelectionStorePath(selectionPath);
        QVERIFY(manager.aiController()->saveSelection(QStringLiteral("good"),
                                                      QStringLiteral("model-a")));
        manager.load();
        QVERIFY(!visibleWindowFor(note.id));

        manager.viewLibraryNote(note.id);
        QApplication::processEvents();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        QVERIFY(!window->isEditing());
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->activateWindow();
        window->setEditing(true);
        editor->setFocus();
        QApplication::processEvents();

        QSignalSpy finishedSpy(manager.memoryExtractor(), &MemoryExtractor::finished);
        QTest::keyClicks(editor, QStringLiteral(" updated"));
        // Debounced autosave alone must not send a model request.
        QTest::qWait(650);
        QCOMPARE(server.requests.size(), 0);
        Note stored = store.loadAll().first();
        QVERIFY(stored.plainText.contains(QStringLiteral("updated")));
        QVERIFY(memoryStore.isNotePending(stored));

        QTest::keyClick(editor, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 1);
        stored = store.loadAll().first();
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("学习/复习"));
        QVERIFY(!memoryStore.isNotePending(stored));
        const QList<MemoryItem> memories = memoryStore.loadMemories(note.id);
        QCOMPARE(memories.size(), 2);
        bool hasOldMemory = false;
        bool hasNewMemory = false;
        for (const MemoryItem &item : memories) {
            if (item.content == QStringLiteral("旧记忆内容"))
                hasOldMemory = true;
            if (item.content == QStringLiteral("新记忆内容"))
                hasNewMemory = true;
        }
        QVERIFY(!hasOldMemory);
        QVERIFY(hasNewMemory);

        // Disabled memory still saves on Ctrl+S but sends no model request.
        settings.setMemoryEnabled(false);
        window->setEditing(true);
        editor->setFocus();
        QApplication::processEvents();
        QTest::keyClicks(editor, QStringLiteral(" disabled"));
        QTest::keyClick(editor, Qt::Key_S, Qt::ControlModifier);
        QApplication::processEvents();
        QCOMPARE(server.requests.size(), 1);
        stored = store.loadAll().first();
        QVERIFY(stored.plainText.contains(QStringLiteral("disabled")));
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("学习/复习"));
        QVERIFY(memoryStore.isNotePending(stored));

        // Re-enabling and editing without Ctrl+S: quitting saves the edit but
        // does not wait for model extraction; the note stays pending.
        settings.setMemoryEnabled(true);
        window->setEditing(true);
        editor->setFocus();
        QApplication::processEvents();
        QTest::keyClicks(editor, QStringLiteral(" before-quit"));
        manager.quit();
        QApplication::processEvents();
        QCOMPARE(server.requests.size(), 1);
        QCOMPARE(finishedSpy.count(), 1);
        stored = store.loadAll().first();
        QVERIFY(stored.plainText.contains(QStringLiteral("before-quit")));
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("学习/复习"));
        QVERIFY(memoryStore.isNotePending(stored));
        QVERIFY(!visibleWindowFor(note.id));
    }

    void libraryViewCollapseDocksToCapsuleAndKeepsLibraryState()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note libraryNote;
        libraryNote.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        libraryNote.inLibrary = true;
        libraryNote.location = QStringLiteral("英语/语法");
        libraryNote.geometry = QRect(120, 140, Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
        libraryNote.createdAt = QDateTime::currentDateTime();
        libraryNote.updatedAt = libraryNote.createdAt;
        libraryNote.contentHtml = QStringLiteral("<p>语法笔记</p>");
        libraryNote.plainText = QStringLiteral("语法笔记");
        QVERIFY(store.save(libraryNote));

        NoteManager manager(&store, &settings);
        manager.load();
        manager.showLibrary();
        LibraryWindow *libraryWindow = visibleEmbeddedLibrary();
        QVERIFY(libraryWindow);
        auto rowFor = [libraryWindow](const QString &id) -> QWidget * {
            for (QWidget *row : libraryWindow->findChildren<QWidget *>(
                     QStringLiteral("libraryNoteRow"))) {
                if (row->isVisible() && row->property("noteId").toString() == id)
                    return row;
            }
            return nullptr;
        };
        QVERIFY(rowFor(libraryNote.id));

        manager.viewLibraryNote(libraryNote.id);
        QApplication::processEvents();
        NoteWindow *window = visibleWindowFor(libraryNote.id);
        QVERIFY(window);
        const QDateTime updatedBefore = store.loadAll().first().updatedAt;
        auto collapseButtonFor = [](NoteWindow *noteWindow) -> QToolButton * {
            for (QToolButton *button : noteWindow->findChildren<QToolButton *>()) {
                if (button->toolTip() == QStringLiteral("收起"))
                    return button;
            }
            return nullptr;
        };
        QToolButton *collapseButton = collapseButtonFor(window);
        QVERIFY(collapseButton);
        collapseButton->click();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(libraryNote.id));
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(libraryWindow->isVisible());
        QVERIFY(rowFor(libraryNote.id));
        QCOMPARE(manager.libraryCount(), 1);
        QCOMPARE(manager.activeCount(), 0);
        Note stored = store.loadAll().first();
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));
        QCOMPARE(stored.updatedAt, updatedBefore);
        QVERIFY(manager.notes().first().dockEdge != DockEdge::None);

        // Hide/show/toggle handle capsule-stored library notes like active notes.
        manager.hideAll();
        QApplication::processEvents();
        QCOMPARE(visibleDockRails(), 0);
        QVERIFY(manager.notes().first().hidden);
        QVERIFY(rowFor(libraryNote.id));
        manager.showAll();
        QApplication::processEvents();
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(!manager.notes().first().hidden);
        QVERIFY(!visibleWindowFor(libraryNote.id));
        manager.toggleNotes();
        QApplication::processEvents();
        QCOMPARE(visibleDockRails(), 0);
        QVERIFY(manager.notes().first().hidden);
        manager.toggleNotes();
        QApplication::processEvents();
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(!manager.notes().first().hidden);

        // Viewing a docked library note expands it back into a window.
        manager.viewLibraryNote(libraryNote.id);
        QApplication::processEvents();
        QVERIFY(visibleWindowFor(libraryNote.id));
        QCOMPARE(visibleDockRails(), 0);
        QCOMPARE(manager.notes().first().dockEdge, DockEdge::None);
        stored = store.loadAll().first();
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));

        // Editing and collapsing updates memory and the library row; expanding
        // persists the edited content.
        window = visibleWindowFor(libraryNote.id);
        QVERIFY(window);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->setEditing(true);
        editor->setFocus();
        QApplication::processEvents();
        QTest::keyClicks(editor, QStringLiteral(" collapsed"));
        collapseButton = collapseButtonFor(window);
        QVERIFY(collapseButton);
        collapseButton->click();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(libraryNote.id));
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(manager.notes().first().plainText.contains(QStringLiteral("collapsed")));
        QWidget *row = rowFor(libraryNote.id);
        QVERIFY(row);
        auto *titleLabel = row->findChild<QLabel *>(QStringLiteral("libraryNoteTitle"));
        QVERIFY(titleLabel);
        QVERIFY(titleLabel->text().contains(QStringLiteral("collapsed")));
        manager.viewLibraryNote(libraryNote.id);
        QApplication::processEvents();
        stored = store.loadAll().first();
        QVERIFY(stored.plainText.contains(QStringLiteral("collapsed")));
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));

        // Esc follows the same collapse-to-capsule path.
        window = visibleWindowFor(libraryNote.id);
        QVERIFY(window);
        editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->setEditing(true);
        editor->setFocus();
        QApplication::processEvents();
        QTest::keyClicks(editor, QStringLiteral(" esc-saved"));
        QTest::keyClick(editor, Qt::Key_Escape);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(libraryNote.id));
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(manager.notes().first().plainText.contains(QStringLiteral("esc-saved")));
        manager.viewLibraryNote(libraryNote.id);
        QApplication::processEvents();
        stored = store.loadAll().first();
        QVERIFY(stored.plainText.contains(QStringLiteral("esc-saved")));
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));
        libraryWindow->window()->close();
    }

    void capsuleExpansionPersistsPendingGeometryAndQuitCleansAttachments()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        settings.setMemoryEnabled(false);
        Note libraryNote;
        libraryNote.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        libraryNote.inLibrary = true;
        libraryNote.location = QStringLiteral("英语/语法");
        libraryNote.geometry = QRect(120, 140, Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
        libraryNote.createdAt = QDateTime::currentDateTime();
        libraryNote.updatedAt = libraryNote.createdAt;
        libraryNote.contentHtml = QStringLiteral("<p>附件笔记</p>");
        libraryNote.plainText = QStringLiteral("附件笔记");
        QVERIFY(store.save(libraryNote));

        const QString sourcePath = directory.path() + QStringLiteral("/stale.txt");
        QFile source(sourcePath);
        QVERIFY(source.open(QIODevice::WriteOnly));
        source.write("stale");
        source.close();
        QString attachmentError;
        const QString attachmentPath = store.addAttachment(libraryNote.id, sourcePath, &attachmentError);
        QVERIFY2(!attachmentPath.isEmpty(), qPrintable(attachmentError));
        libraryNote.attachments.append(attachmentPath);
        QVERIFY(store.save(libraryNote));

        NoteManager manager(&store, &settings);
        manager.load();
        manager.viewLibraryNote(libraryNote.id);
        QApplication::processEvents();
        NoteWindow *window = visibleWindowFor(libraryNote.id);
        QVERIFY(window);
        const QDateTime updatedBefore = store.loadAll().first().updatedAt;
        window->move(window->geometry().topLeft() + QPoint(35, 25));
        QCoreApplication::processEvents();
        const QRect movedGeometry = window->geometry();
        manager.collapseNote(libraryNote.id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(libraryNote.id));
        QCOMPARE(visibleDockRails(), 1);
        Note stored = store.loadAll().first();
        QCOMPARE(stored.updatedAt, updatedBefore);
        QVERIFY(manager.notes().first().geometry == movedGeometry);
        QCOMPARE(manager.notes().first().inLibrary, true);
        QCOMPARE(manager.notes().first().location, QStringLiteral("英语/语法"));

        manager.viewLibraryNote(libraryNote.id);
        QApplication::processEvents();
        QVERIFY(visibleWindowFor(libraryNote.id));
        stored = store.loadAll().first();
        QCOMPARE(stored.geometry, movedGeometry);
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));

        manager.quit();
        QApplication::processEvents();
        stored = store.loadAll().first();
        QVERIFY(stored.attachments.isEmpty());
        QVERIFY(!QFileInfo::exists(attachmentPath));
        QCOMPARE(stored.inLibrary, true);
        QCOMPARE(stored.location, QStringLiteral("英语/语法"));
    }

    void libraryListsAllNotesAndCapsuleRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        NoteManager manager(&store, &settings);
        manager.load();
        QCOMPARE(manager.notes().size(), 1);
        const QString defaultId = manager.notes().first().id;

        manager.showLibrary();
        LibraryWindow *libraryWindow = visibleEmbeddedLibrary();
        QVERIFY(libraryWindow);
        auto rowFor = [libraryWindow](const QString &id) -> QWidget * {
            for (QWidget *row : libraryWindow->findChildren<QWidget *>(
                     QStringLiteral("libraryNoteRow"))) {
                if (row->isVisible() && row->property("noteId").toString() == id)
                    return row;
            }
            return nullptr;
        };
        auto *countLabel = libraryWindow->findChild<QLabel *>(QStringLiteral("libraryCountLabel"));
        QVERIFY(countLabel);
        QCOMPARE(countLabel->text(), QStringLiteral("1 张"));
        QVERIFY(rowFor(defaultId));

        // An active note created after the library window opened appears there.
        manager.createNote(NoteColor::Blue, QStringLiteral("英语"));
        QApplication::processEvents();
        QCOMPARE(manager.notes().size(), 2);
        const Note activeNote = manager.notes().last();
        QVERIFY(!activeNote.inLibrary);
        QVERIFY(rowFor(activeNote.id));
        QCOMPARE(countLabel->text(), QStringLiteral("2 张"));

        // Viewing an already-open active window raises it without leaving edit mode.
        NoteWindow *activeWindow = visibleWindowFor(activeNote.id);
        QVERIFY(activeWindow);
        activeWindow->setEditing(true);
        manager.viewLibraryNote(activeNote.id);
        QApplication::processEvents();
        QCOMPARE(visibleWindowFor(activeNote.id), activeWindow);
        QVERIFY(activeWindow->isEditing());

        // Collapsing an active note hangs it in the capsule but keeps it in the library.
        manager.collapseNote(activeNote.id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(activeNote.id));
        QCOMPARE(visibleDockRails(), 1);
        QVERIFY(rowFor(activeNote.id));
        Note collapsed;
        for (const Note &note : manager.notes()) {
            if (note.id == activeNote.id)
                collapsed = note;
        }
        QVERIFY(collapsed.dockEdge != DockEdge::None);
        QCOMPARE(collapsed.inLibrary, false);
        QCOMPARE(collapsed.location, QStringLiteral("英语"));

        // Clicking view in the library expands the collapsed note from the capsule.
        QWidget *row = rowFor(activeNote.id);
        QVERIFY(row);
        auto *viewButton = row->findChild<QToolButton *>(QStringLiteral("libraryViewButton"));
        QVERIFY(viewButton);
        viewButton->click();
        QApplication::processEvents();
        QVERIFY(visibleWindowFor(activeNote.id));
        QCOMPARE(visibleDockRails(), 0);
        for (const Note &note : manager.notes()) {
            if (note.id == activeNote.id) {
                QCOMPARE(note.dockEdge, DockEdge::None);
                QCOMPARE(note.location, QStringLiteral("英语"));
            }
        }
        libraryWindow->window()->close();
        manager.deleteNotePermanently(activeNote.id);
        manager.deleteNotePermanently(defaultId);
        QApplication::processEvents();
    }

    void viewLibraryNoteUnhidesHiddenActiveNote()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note visibleNote;
        visibleNote.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        visibleNote.createdAt = QDateTime::currentDateTime();
        visibleNote.updatedAt = visibleNote.createdAt;
        visibleNote.contentHtml = QStringLiteral("<p>桌面便签</p>");
        visibleNote.plainText = QStringLiteral("桌面便签");
        QVERIFY(store.save(visibleNote));
        Note hiddenNote;
        hiddenNote.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        hiddenNote.hidden = true;
        hiddenNote.location = QStringLiteral("英语");
        hiddenNote.createdAt = QDateTime::currentDateTime();
        hiddenNote.updatedAt = hiddenNote.createdAt;
        hiddenNote.contentHtml = QStringLiteral("<p>隐藏便签</p>");
        hiddenNote.plainText = QStringLiteral("隐藏便签");
        QVERIFY(store.save(hiddenNote));

        NoteManager manager(&store, &settings);
        manager.load();
        QVERIFY(visibleWindowFor(visibleNote.id));
        QVERIFY(!visibleWindowFor(hiddenNote.id));
        manager.showLibrary();
        LibraryWindow *libraryWindow = visibleEmbeddedLibrary();
        QVERIFY(libraryWindow);
        manager.viewLibraryNote(hiddenNote.id);
        QApplication::processEvents();
        QVERIFY(visibleWindowFor(hiddenNote.id));
        bool hidden = true;
        for (const Note &note : manager.notes()) {
            if (note.id == hiddenNote.id)
                hidden = note.hidden;
        }
        QVERIFY(!hidden);
        for (const Note &note : store.loadAll()) {
            if (note.id == hiddenNote.id) {
                QCOMPARE(note.hidden, false);
                QCOMPARE(note.location, QStringLiteral("英语"));
            }
        }
        libraryWindow->window()->close();
        manager.deleteNotePermanently(hiddenNote.id);
        manager.deleteNotePermanently(visibleNote.id);
        QApplication::processEvents();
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
    void emptyNoteStoreDeletesWithoutEnteringLibrary()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note empty;
        empty.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        empty.createdAt = QDateTime::currentDateTime();
        empty.updatedAt = empty.createdAt;
        QVERIFY(store.save(empty));

        NoteManager manager(&store, &settings);
        manager.load();
        QCOMPARE(manager.notes().size(), 1);
        QVERIFY(visibleWindowFor(empty.id));

        manager.storeNote(empty.id);
        QCOMPARE(manager.notes().size(), 0);
        QCOMPARE(manager.libraryCount(), 0);
        QVERIFY(store.loadAll().isEmpty());
        QApplication::processEvents();
        QVERIFY(!visibleWindowFor(empty.id));
    }

    void storeNoteIgnoresStaleAttachmentWhenContentEmpty()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note empty;
        empty.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        empty.createdAt = QDateTime::currentDateTime();
        empty.updatedAt = empty.createdAt;
        // Simulate an image removed in the editor before closeWindow cleanup.
        empty.attachments = {directory.path() + QStringLiteral("/stale.png")};
        QVERIFY(store.save(empty));

        NoteManager manager(&store, &settings);
        manager.load();
        manager.storeNote(empty.id);
        QCOMPARE(manager.notes().size(), 0);
        QCOMPARE(manager.libraryCount(), 0);
        QVERIFY(store.loadAll().isEmpty());
    }

    void storeUsesLatestFlushedEditorContent()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note filled;
        filled.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        filled.createdAt = QDateTime::currentDateTime();
        filled.updatedAt = filled.createdAt;
        filled.contentHtml = QStringLiteral("<p>临时内容</p>");
        filled.plainText = QStringLiteral("临时内容");
        QVERIFY(store.save(filled));

        NoteManager manager(&store, &settings);
        manager.load();
        NoteWindow *window = visibleWindowFor(filled.id);
        QVERIFY(window);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        // Clear in the editor and store before the 500 ms save timer fires:
        // the flushed snapshot is empty, so the note must be deleted.
        editor->clear();
        manager.storeNote(filled.id);
        QCOMPARE(manager.notes().size(), 0);
        QVERIFY(store.loadAll().isEmpty());

        // A brand-new empty note with unsaved typing must be stored, not lost.
        manager.createNote();
        QCOMPARE(manager.notes().size(), 1);
        const QString id = manager.notes().first().id;
        NoteWindow *newWindow = visibleWindowFor(id);
        QVERIFY(newWindow);
        NoteEditor *newEditor = newWindow->findChild<NoteEditor *>();
        QVERIFY(newEditor);
        newEditor->insertPlainText(QStringLiteral("刚刚输入"));
        manager.storeNote(id);
        QCOMPARE(manager.libraryCount(), 1);
        const QList<Note> library = store.loadAll();
        QCOMPARE(library.size(), 1);
        QVERIFY(library.first().inLibrary);
        QVERIFY(library.first().plainText.contains(QStringLiteral("刚刚输入")));
    }

    void emptyNotesSkipDeleteConfirmation()
    {
        Note empty;
        QVERIFY(!NoteManager::requiresDeleteConfirmation(empty));

        Note withText = empty;
        withText.plainText = QStringLiteral("hello");
        QVERIFY(NoteManager::requiresDeleteConfirmation(withText));

        Note withImage = empty;
        withImage.attachments = {QDir::temp().filePath(QStringLiteral("image.png"))};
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

    void preferencesAiSelectionAndShortcuts()
    {
        PreferencesWindow preferences;
        preferences.setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                                 QKeySequence(QStringLiteral("Alt+2")),
                                 QKeySequence(QStringLiteral("Alt+3")));
        auto *providerCombo = preferences.findChild<QComboBox *>(QStringLiteral("aiProviderCombo"));
        auto *modelCombo = preferences.findChild<QComboBox *>(QStringLiteral("aiModelCombo"));
        auto *translateEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("aiTranslateShortcutEdit"));
        auto *explainEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("aiExplainShortcutEdit"));
        QVERIFY(providerCombo);
        QVERIFY(modelCombo);
        QVERIFY(translateEdit);
        QVERIFY(explainEdit);

        OpenCodeProvider first;
        first.id = QStringLiteral("good");
        first.displayName = QStringLiteral("Good");
        first.models = {QStringLiteral("m1"), QStringLiteral("m2")};
        OpenCodeProvider second;
        second.id = QStringLiteral("other");
        second.models = {QStringLiteral("m3")};
        const QList<OpenCodeProvider> providers{first, second};

        QSignalSpy selectionSpy(&preferences, &PreferencesWindow::aiSelectionChanged);
        preferences.setAiProviders(providers, QStringLiteral("good"), QStringLiteral("m1"));
        QCOMPARE(providerCombo->count(), 2);
        QCOMPARE(providerCombo->currentData().toString(), QStringLiteral("good"));
        QCOMPARE(modelCombo->count(), 2);
        QCOMPARE(modelCombo->currentData().toString(), QStringLiteral("m1"));
        QCOMPARE(selectionSpy.count(), 0);

        modelCombo->setCurrentIndex(1);
        QCOMPARE(selectionSpy.count(), 1);
        QCOMPARE(selectionSpy.takeFirst().at(1).toString(), QStringLiteral("m2"));

        providerCombo->setCurrentIndex(1);
        QCOMPARE(selectionSpy.count(), 1);
        const QList<QVariant> providerArgs = selectionSpy.takeFirst();
        QCOMPARE(providerArgs.at(0).toString(), QStringLiteral("other"));
        QCOMPARE(providerArgs.at(1).toString(), QStringLiteral("m3"));
        QCOMPARE(modelCombo->currentData().toString(), QStringLiteral("m3"));

        preferences.setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                                   QKeySequence(QStringLiteral("Alt+5")));
        QCOMPARE(translateEdit->keySequence(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(explainEdit->keySequence(), QKeySequence(QStringLiteral("Alt+5")));

        // Valid changes emit; duplicate AI shortcuts are rejected silently.
        QSignalSpy shortcutSpy(&preferences, &PreferencesWindow::aiShortcutsChanged);
        translateEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+4")));
        QCOMPARE(shortcutSpy.count(), 1);
        QCOMPARE(shortcutSpy.takeFirst().at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Alt+4")));
        preferences.setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                                   QKeySequence(QStringLiteral("Alt+5")));
        translateEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+1")));
        QCOMPARE(translateEdit->keySequence(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(shortcutSpy.count(), 0);
        explainEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(translateEdit->keySequence(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(explainEdit->keySequence(), QKeySequence(QStringLiteral("Alt+5")));
        QCOMPARE(shortcutSpy.count(), 0);

        preferences.setAiProviders({}, QString(), QString(), QStringLiteral("配置读取失败"));
        QVERIFY(!providerCombo->isEnabled());
        QVERIFY(!modelCombo->isEnabled());
        auto *status = preferences.findChild<QLabel *>(QStringLiteral("aiStatusLabel"));
        QVERIFY(status);
        QVERIFY(status->text().contains(QStringLiteral("配置读取失败")));
    }

    void aiShortcutTranslatesExplainsAndApplies()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QJsonObject options;
        options.insert(QStringLiteral("baseURL"),
                       QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
        options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
        QJsonObject provider;
        provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
        provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
        provider.insert(QStringLiteral("options"), options);
        QJsonObject models;
        models.insert(QStringLiteral("model-a"), QJsonObject());
        provider.insert(QStringLiteral("models"), models);
        QJsonObject providers;
        providers.insert(QStringLiteral("good"), provider);
        QJsonObject config;
        config.insert(QStringLiteral("provider"), providers);
        QFile configFile(configPath);
        QVERIFY(configFile.open(QIODevice::WriteOnly));
        configFile.write(QJsonDocument(config).toJson(QJsonDocument::Compact));
        configFile.close();

        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>你好</p>");
        note.plainText = QStringLiteral("你好");
        QVERIFY(store.save(note));
        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("Hello")).toUtf8(),
                                       QByteArray(), 0};

        NoteManager manager(&store, &settings);
        manager.aiController()->setOpenCodeConfigPath(configPath);
        manager.aiController()->setSelectionStorePath(selectionPath);
        QVERIFY(manager.aiController()->saveSelection(QStringLiteral("good"),
                                                      QStringLiteral("model-a")));
        manager.load();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        window->activateWindow();
        QApplication::processEvents();
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        QVERIFY(editor->isReadOnly());
        QTextCursor selection(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        editor->setFocus();
        QApplication::processEvents();

        // No selection: show a hint and do not send a request.
        QTextCursor none(editor->document());
        none.setPosition(0);
        editor->setTextCursor(none);
        QTest::keyClick(editor, Qt::Key_4, Qt::AltModifier);
        QApplication::processEvents();
        AiResultPopup *popup = window->aiPopup();
        QVERIFY(popup);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 1000);
        QVERIFY(popup->contentText().contains(QStringLiteral("请先选中")));
        QCOMPARE(server.requests.size(), 0);
        QTest::keyClick(editor, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!popup->isVisible());

        selection = QTextCursor(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        QTest::keyClick(editor, Qt::Key_4, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && !popup->isLoading(), 2000);
        QVERIFY(popup->contentText().contains(QStringLiteral("Hello")));
        QCOMPARE(server.requests.size(), 1);
        const QString headers = QString::fromLatin1(server.lastRequestHeaders).toLower();
        QVERIFY(headers.contains(QStringLiteral("authorization: bearer test-key")));

        QPushButton *copyButton = popup->findChild<QPushButton *>(QStringLiteral("aiCopyButton"));
        QVERIFY(copyButton);
        QVERIFY(copyButton->isVisible());
        QApplication::clipboard()->clear();
        copyButton->click();
        QApplication::processEvents();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("Hello"));
        QVERIFY(!popup->isVisible());

        // Translation results still support replacing the selection.
        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("- **World**")).toUtf8(),
                                       QByteArray(), 0};
        selection = QTextCursor(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        QTest::keyClick(editor, Qt::Key_4, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && !popup->isLoading(), 2000);
        QVERIFY(popup->contentText().contains(QStringLiteral("World")));
        QPushButton *replaceButton =
            popup->findChild<QPushButton *>(QStringLiteral("aiReplaceButton"));
        QVERIFY(replaceButton);
        QVERIFY(replaceButton->isVisible());
        replaceButton->click();
        QApplication::processEvents();
        QVERIFY(!popup->isVisible());
        QVERIFY(!editor->isReadOnly());
        QVERIFY(editor->toPlainText().contains(QStringLiteral("World")));
        window->flushSave();
        QCOMPARE(store.loadAll().first().plainText, editor->toPlainText());

        // Alt+5 now explains translation/grammar with copy/close only.
        const QString explanation = QStringLiteral(
            "## 译文\n- 世界\n## 句型结构\n- 主句主干\n## 一词多义\n- world: 世界；领域");
        server.response = MockResponse{200, apiSuccessBody(explanation).toUtf8(),
                                       QByteArray(), 0};
        selection = QTextCursor(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        const QString textBeforeExplain = editor->toPlainText();
        QTest::keyClick(editor, Qt::Key_5, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && !popup->isLoading(), 2000);
        QVERIFY(popup->contentText().contains(QStringLiteral("句型结构")));
        QVERIFY(popup->contentText().contains(QStringLiteral("一词多义")));
        QVERIFY(!replaceButton->isVisible());
        QVERIFY(copyButton->isVisible());
        QPushButton *cancelButton =
            popup->findChild<QPushButton *>(QStringLiteral("aiCancelButton"));
        QVERIFY(cancelButton);
        QCOMPARE(cancelButton->text(), QStringLiteral("关闭"));
        QApplication::clipboard()->clear();
        copyButton->click();
        QApplication::processEvents();
        QCOMPARE(QApplication::clipboard()->text(), explanation);
        QVERIFY(!popup->isVisible());
        QCOMPARE(editor->toPlainText(), textBeforeExplain);
        QCOMPARE(server.requests.size(), 3);
    }

    void aiResultPopupCanDragResizeAndKeepGeometry()
    {
        QWidget host;
        host.resize(800, 600);
        host.show();
        QApplication::processEvents();
        AiResultPopup popup(&host);
        popup.showHint(QStringLiteral("提示内容"));
        popup.placeNear(QPoint(600, 400), QRect(0, 0, 1200, 800));
        popup.show();
        QApplication::processEvents();
        QCOMPARE(popup.width(), 720);
        QCOMPARE(popup.height(), 405);

        auto sendMouse = [](QWidget *widget, QEvent::Type type, const QPoint &local,
                            const QPoint &global, Qt::MouseButton button,
                            Qt::MouseButtons buttons) {
            QMouseEvent event(type, local, global, button, buttons, Qt::NoModifier);
            QApplication::sendEvent(widget, &event);
            QApplication::processEvents();
        };

        // Dragging the card body moves the popup within the screen bounds.
        const QPoint startPos = popup.pos();
        const QPoint dragLocal(popup.width() / 2, 20);
        const QPoint dragGlobal = popup.mapToGlobal(dragLocal);
        const QPoint dragDelta(80, 60);
        sendMouse(&popup, QEvent::MouseButtonPress, dragLocal, dragGlobal,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseMove, dragLocal + dragDelta, dragGlobal + dragDelta,
                  Qt::NoButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseButtonRelease, dragLocal + dragDelta,
                  dragGlobal + dragDelta, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(popup.pos(), startPos + dragDelta);

        // Dragging the bottom-right corner resizes the popup.
        const QSize beforeResize = popup.size();
        const QPoint cornerLocal(popup.width() - 2, popup.height() - 2);
        const QPoint cornerGlobal = popup.mapToGlobal(cornerLocal);
        const QPoint resizeDelta(80, 50);
        sendMouse(&popup, QEvent::MouseButtonPress, cornerLocal, cornerGlobal,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseMove, cornerLocal + resizeDelta,
                  cornerGlobal + resizeDelta, Qt::NoButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseButtonRelease, cornerLocal + resizeDelta,
                  cornerGlobal + resizeDelta, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(popup.size(), beforeResize + QSize(resizeDelta.x(), resizeDelta.y()));

        // A user-resized popup keeps its geometry when loading becomes a result.
        const QPoint resizedPos = popup.pos();
        const QSize resizedSize = popup.size();
        popup.showResult(AiAction::Translate, QStringLiteral("- 第一项\n- 第二项"));
        QCOMPARE(popup.pos(), resizedPos);
        QCOMPARE(popup.size(), resizedSize);
        QVERIFY(popup.contentText().contains(QStringLiteral("第一项")));

        // Shrinking past the minimum size clamps to the minimum dimensions.
        const QPoint cornerLocal2(popup.width() - 2, popup.height() - 2);
        const QPoint cornerGlobal2 = popup.mapToGlobal(cornerLocal2);
        const QPoint tooSmall(-1000, -1000);
        sendMouse(&popup, QEvent::MouseButtonPress, cornerLocal2, cornerGlobal2,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseMove, cornerLocal2 + tooSmall,
                  cornerGlobal2 + tooSmall, Qt::NoButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseButtonRelease, cornerLocal2 + tooSmall,
                  cornerGlobal2 + tooSmall, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(popup.size(), popup.minimumSize());

        // Top-left resize moves the origin while keeping the bottom-right fixed.
        popup.showHint(QStringLiteral("提示内容"));
        popup.placeNear(QPoint(600, 400), QRect(0, 0, 1200, 800));
        QApplication::processEvents();
        const QRect beforeTopLeft = popup.geometry();
        const QPoint topLeftLocal(2, 2);
        const QPoint topLeftGlobal = popup.mapToGlobal(topLeftLocal);
        const QPoint topLeftDelta(-4, -6);
        sendMouse(&popup, QEvent::MouseButtonPress, topLeftLocal, topLeftGlobal,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseMove, topLeftLocal + topLeftDelta,
                  topLeftGlobal + topLeftDelta, Qt::NoButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseButtonRelease, topLeftLocal + topLeftDelta,
                  topLeftGlobal + topLeftDelta, Qt::LeftButton, Qt::NoButton);
        QCOMPARE(popup.geometry().bottomRight(), beforeTopLeft.bottomRight());
        QCOMPARE(popup.pos(), beforeTopLeft.topLeft() + topLeftDelta);
        QCOMPARE(popup.size(), beforeTopLeft.size()
                                   + QSize(-topLeftDelta.x(), -topLeftDelta.y()));

        // Dragging far away stays clamped inside the screen available bounds.
        const QRect bounds(0, 0, 1200, 800);
        const QPoint dragLocal2(popup.width() / 2, 20);
        const QPoint dragGlobal2 = popup.mapToGlobal(dragLocal2);
        const QPoint hugeDelta(2000, 2000);
        sendMouse(&popup, QEvent::MouseButtonPress, dragLocal2, dragGlobal2,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseMove, dragLocal2 + hugeDelta,
                  dragGlobal2 + hugeDelta, Qt::NoButton, Qt::LeftButton);
        sendMouse(&popup, QEvent::MouseButtonRelease, dragLocal2 + hugeDelta,
                  dragGlobal2 + hugeDelta, Qt::LeftButton, Qt::NoButton);
        QVERIFY(bounds.contains(popup.geometry()));
        popup.hide();
    }

    void aiShortcutCancelAbortsRequest()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QJsonObject options;
        options.insert(QStringLiteral("baseURL"),
                       QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
        options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
        QJsonObject provider;
        provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
        provider.insert(QStringLiteral("options"), options);
        QJsonObject models;
        models.insert(QStringLiteral("model-a"), QJsonObject());
        provider.insert(QStringLiteral("models"), models);
        QJsonObject providers;
        providers.insert(QStringLiteral("good"), provider);
        QJsonObject config;
        config.insert(QStringLiteral("provider"), providers);
        QFile configFile(configPath);
        QVERIFY(configFile.open(QIODevice::WriteOnly));
        configFile.write(QJsonDocument(config).toJson(QJsonDocument::Compact));
        configFile.close();
        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("late")).toUtf8(),
                                       QByteArray(), 500};

        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>待翻译</p>");
        note.plainText = QStringLiteral("待翻译");
        QVERIFY(store.save(note));

        NoteManager manager(&store, &settings);
        manager.aiController()->setOpenCodeConfigPath(configPath);
        manager.aiController()->setSelectionStorePath(selectionPath);
        QVERIFY(manager.aiController()->saveSelection(QStringLiteral("good"),
                                                      QStringLiteral("model-a")));
        bool cancelledSignal = false;
        QObject::connect(manager.aiController(), &AiController::failed, &manager,
                         [&](quint64, AiAction, AiError error, const QString &) {
                             if (error == AiError::Cancelled)
                                 cancelledSignal = true;
                         });
        manager.load();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        window->activateWindow();
        QApplication::processEvents();
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->setEditing(true);
        QTextCursor selection(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        editor->setFocus();
        QApplication::processEvents();

        // Cancel button closes the popup and aborts the request.
        QTest::keyClick(editor, Qt::Key_4, Qt::AltModifier);
        AiResultPopup *popup = window->aiPopup();
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && popup->isLoading(), 1000);
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 1000);
        QVERIFY(!cancelledSignal);
        QPushButton *cancelButton =
            popup->findChild<QPushButton *>(QStringLiteral("aiCancelButton"));
        QVERIFY(cancelButton);
        cancelButton->click();
        QApplication::processEvents();
        QVERIFY(!popup->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(cancelledSignal, 1000);
        cancelledSignal = false;
        QTest::qWait(550);
        QVERIFY(!popup->isVisible());
        QCOMPARE(editor->toPlainText(), QStringLiteral("待翻译"));

        // Esc while editing only dismisses the popup; editing mode stays on.
        selection = QTextCursor(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        QTest::keyClick(editor, Qt::Key_4, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && popup->isLoading(), 1000);
        QTest::keyClick(editor, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!popup->isVisible());
        QVERIFY(window->isEditing());
        QTRY_VERIFY_WITH_TIMEOUT(cancelledSignal, 1000);
        cancelledSignal = false;
        QCOMPARE(editor->toPlainText(), QStringLiteral("待翻译"));

        // Hiding the note cancels an in-flight request and dismisses the popup.
        const int requestsBeforeHide = server.requests.size();
        selection = QTextCursor(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        QTest::keyClick(editor, Qt::Key_4, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && popup->isLoading(), 1000);
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), requestsBeforeHide + 1, 1000);
        manager.hideAll();
        QApplication::processEvents();
        QVERIFY(!popup->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(cancelledSignal, 1000);
        manager.showAll();
        QApplication::processEvents();
        QVERIFY(!popup->isVisible());
        QCOMPARE(editor->toPlainText(), QStringLiteral("待翻译"));
    }

    void markdownImportBatchMarksResultAndOpensImportedNote()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note seed;
        seed.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        seed.createdAt = QDateTime::currentDateTime();
        seed.updatedAt = seed.createdAt;
        seed.contentHtml = QStringLiteral("<p>原有便签</p>");
        seed.plainText = QStringLiteral("原有便签");
        QVERIFY(store.save(seed));

        NoteManager manager(&store, &settings);
        manager.load();
        const int initialCount = manager.notes().size();

        const QString goodPath = directory.path() + QStringLiteral("/good.md");
        QFile goodFile(goodPath);
        QVERIFY(goodFile.open(QIODevice::WriteOnly));
        goodFile.write(QStringLiteral("# 导入测试\n\n导入正文").toUtf8());
        goodFile.close();
        const QString missingPath = directory.path() + QStringLiteral("/missing.md");

        manager.importMarkdownFiles({goodPath, missingPath});
        QPointer<TransferProgressDialog> dialog;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<TransferProgressDialog *>(widget);
                candidate && candidate->isVisible()) {
                dialog = candidate;
                break;
            }
        }
        QVERIFY(dialog);
        QTRY_VERIFY_WITH_TIMEOUT(dialog->isFinished(), 3000);
        QCOMPARE(dialog->count(), 2);
        QCOMPARE(dialog->statusAt(0), TransferProgressDialog::Status::Success);
        QCOMPARE(dialog->statusAt(1), TransferProgressDialog::Status::Failed);
        QCOMPARE(dialog->statusTextAt(1), QStringLiteral("导入失败"));
        QCOMPARE(dialog->footerText(), QStringLiteral("导入完成（成功 1，失败 1）"));
        QVERIFY(dialog->isViewButtonVisible());
        QCOMPARE(manager.notes().size(), initialCount + 1);
        QString importedId;
        for (const Note &note : manager.notes()) {
            if (note.plainText.contains(QStringLiteral("导入测试"))) {
                importedId = note.id;
                break;
            }
        }
        QVERIFY(!importedId.isEmpty());
        QVERIFY(visibleWindowFor(importedId));
        QCOMPARE(store.loadAll().size(), initialCount + 1);

        auto *viewButton =
            dialog->findChild<QPushButton *>(QStringLiteral("transferViewButton"));
        QVERIFY(viewButton);
        viewButton->click();
        QApplication::processEvents();
        QTRY_VERIFY(!dialog || !dialog->isVisible());
    }

    void markdownTransferCanCloseFinishedDialogAndRunAgain()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note seed;
        seed.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        seed.createdAt = QDateTime::currentDateTime();
        seed.updatedAt = seed.createdAt;
        seed.contentHtml = QStringLiteral("<p>seed</p>");
        seed.plainText = QStringLiteral("seed");
        QVERIFY(store.save(seed));
        NoteManager manager(&store, &settings);
        manager.load();
        const QString mdPath = directory.path() + QStringLiteral("/one.md");
        QFile file(mdPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QStringLiteral("# 第一篇\n\n正文").toUtf8());
        file.close();

        manager.importMarkdownFiles({mdPath});
        QPointer<TransferProgressDialog> first;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<TransferProgressDialog *>(widget);
                candidate && candidate->isVisible()) {
                first = candidate;
                break;
            }
        }
        QVERIFY(first);
        QTRY_VERIFY_WITH_TIMEOUT(first->isFinished(), 3000);
        QCOMPARE(first->statusAt(0), TransferProgressDialog::Status::Success);
        // Window-manager close (Alt+F4) must go through closeEvent/cancel path.
        first->close();
        QApplication::processEvents();
        QTRY_VERIFY(!first || !first->isVisible());

        manager.importMarkdownFiles({mdPath});
        QPointer<TransferProgressDialog> second;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<TransferProgressDialog *>(widget);
                candidate && candidate->isVisible()) {
                second = candidate;
                break;
            }
        }
        QVERIFY(second);
        QTRY_VERIFY_WITH_TIMEOUT(second->isFinished(), 3000);
        QCOMPARE(second->statusAt(0), TransferProgressDialog::Status::Success);
        second->close();
        QApplication::processEvents();
        QTRY_VERIFY(!second || !second->isVisible());
    }

    void markdownExportBatchWritesMarkdownAndMarksFailure()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note good;
        good.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        good.createdAt = QDateTime::currentDateTime();
        good.updatedAt = good.createdAt;
        good.contentHtml = QStringLiteral("<h1>导出标题</h1><p>导出正文</p>");
        good.plainText = QStringLiteral("导出标题\n导出正文");
        QVERIFY(store.save(good));
        Note bad;
        bad.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        bad.createdAt = QDateTime::currentDateTime();
        bad.updatedAt = bad.createdAt;
        bad.contentHtml = QStringLiteral(
            "<p><img src=\"file:///nonexistent-dnote-image.png\"></p>");
        bad.plainText = QStringLiteral("坏便签");
        QVERIFY(store.save(bad));

        NoteManager manager(&store, &settings);
        manager.load();
        const QString outputDir = directory.path() + QStringLiteral("/export");
        manager.exportNotesToDirectory({good.id, bad.id}, outputDir);
        QPointer<TransferProgressDialog> dialog;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<TransferProgressDialog *>(widget);
                candidate && candidate->isVisible()) {
                dialog = candidate;
                break;
            }
        }
        QVERIFY(dialog);
        QTRY_VERIFY_WITH_TIMEOUT(dialog->isFinished(), 3000);
        QCOMPARE(dialog->count(), 2);
        QCOMPARE(dialog->statusAt(0), TransferProgressDialog::Status::Success);
        QCOMPARE(dialog->statusAt(1), TransferProgressDialog::Status::Failed);
        QCOMPARE(dialog->statusTextAt(1), QStringLiteral("导出失败"));
        QCOMPARE(dialog->footerText(), QStringLiteral("导出完成（成功 1，失败 1）"));
        QVERIFY(dialog->isViewButtonVisible());
        const QString exported = outputDir + QStringLiteral("/导出标题.md");
        QVERIFY(QFileInfo::exists(exported));
        QFile file(exported);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString markdown = QString::fromUtf8(file.readAll());
        QVERIFY(markdown.contains(QStringLiteral("# 导出标题")));
        QVERIFY(markdown.contains(QStringLiteral("导出正文")));

        auto *closeButton =
            dialog->findChild<QToolButton *>(QStringLiteral("transferCloseButton"));
        QVERIFY(closeButton);
        closeButton->click();
        QApplication::processEvents();
        QTRY_VERIFY(!dialog || !dialog->isVisible());
    }

    void preferencesAiShowsMemoryControls()
    {
        PreferencesWindow preferences;
        auto *checkbox =
            preferences.findChild<QCheckBox *>(QStringLiteral("memoryEnabledCheckbox"));
        auto *status =
            preferences.findChild<QLabel *>(QStringLiteral("memoryStatusLabel"));
        auto *button =
            preferences.findChild<QPushButton *>(QStringLiteral("organizeMemoryButton"));
        QVERIFY(checkbox);
        QVERIFY(status);
        QVERIFY(button);
        QVERIFY(checkbox->isChecked());
        QVERIFY(button->isEnabled());

        QSignalSpy toggleSpy(&preferences, &PreferencesWindow::memoryEnabledChanged);
        checkbox->setChecked(false);
        QCOMPARE(toggleSpy.count(), 1);
        QCOMPARE(toggleSpy.takeFirst().at(0).toBool(), false);
        QVERIFY(!button->isEnabled());

        preferences.setMemoryEnabled(true);
        QVERIFY(checkbox->isChecked());
        QVERIFY(button->isEnabled());
        QCOMPARE(toggleSpy.count(), 0);

        preferences.setMemoryStatus(3, 2, QStringLiteral("网络不可用"));
        QVERIFY(status->text().contains(QStringLiteral("已整理 3 篇")));
        QVERIFY(status->text().contains(QStringLiteral("待整理 2 篇")));
        QVERIFY(status->text().contains(QStringLiteral("网络不可用")));

        preferences.setMemoryStatus(3, 2, QStringLiteral("网络不可用"), true);
        QCOMPARE(status->text(), QStringLiteral("正在整理..."));
        QVERIFY(!status->text().contains(QStringLiteral("上次错误")));
        QVERIFY(!status->text().contains(QStringLiteral("网络不可用")));

        preferences.setMemoryStatus(3, 0, QString(), false);
        QVERIFY(status->text().contains(QStringLiteral("已整理 3 篇")));
        QVERIFY(status->text().contains(QStringLiteral("待整理 0 篇")));
        QVERIFY(!status->text().contains(QStringLiteral("上次错误")));

        QSignalSpy organizeSpy(&preferences, &PreferencesWindow::organizeMemoryRequested);
        button->click();
        QCOMPARE(organizeSpy.count(), 1);
    }

    void memoryStatusShowsOrganizingAndClearsOldError()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        int calls = 0;
        server.responder = [&](const QByteArray &body) {
            ++calls;
            if (calls == 1) {
                // The client times out before this delayed response is written.
                return MockResponse{200, QByteArray(), QByteArray(), 300};
            }
            const QJsonObject request = QJsonDocument::fromJson(body).object();
            const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
            const QString user = messages.at(1).toObject()
                                     .value(QStringLiteral("content")).toString();
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            QJsonArray results;
            for (const QJsonValue &value : payload.value(QStringLiteral("notes")).toArray()) {
                const QString key = value.toObject()
                                        .value(QStringLiteral("note_id")).toString();
                QJsonArray memories;
                memories.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("fact")},
                                            {QStringLiteral("title"), QStringLiteral("事实")},
                                            {QStringLiteral("content"), QStringLiteral("内容")}});
                results.append(QJsonObject{
                    {QStringLiteral("note_id"), key},
                    {QStringLiteral("summary"), QStringLiteral("摘要")},
                    {QStringLiteral("event_time"), QJsonValue()},
                    {QStringLiteral("keywords"), QJsonArray{QStringLiteral("关键词")}},
                    {QStringLiteral("memories"), memories}});
            }
            const QString content = QString::fromUtf8(
                QJsonDocument(QJsonObject{{QStringLiteral("notes"), results}})
                    .toJson(QJsonDocument::Compact));
            return MockResponse{200, apiSuccessBody(content).toUtf8(), QByteArray(), 0};
        };

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QJsonObject options;
        options.insert(QStringLiteral("baseURL"),
                       QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
        options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
        QJsonObject provider;
        provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
        provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
        provider.insert(QStringLiteral("options"), options);
        QJsonObject models;
        models.insert(QStringLiteral("model-a"), QJsonObject());
        provider.insert(QStringLiteral("models"), models);
        QJsonObject config;
        config.insert(QStringLiteral("provider"),
                      QJsonObject{{QStringLiteral("good"), provider}});
        QFile configFile(configPath);
        QVERIFY(configFile.open(QIODevice::WriteOnly));
        configFile.write(QJsonDocument(config).toJson(QJsonDocument::Compact));
        configFile.close();

        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.contentHtml = QStringLiteral("<p>待整理便签</p>");
        note.plainText = QStringLiteral("待整理便签");
        QVERIFY(store.save(note));

        NoteManager manager(&store, &settings);
        manager.aiController()->setOpenCodeConfigPath(configPath);
        manager.aiController()->setSelectionStorePath(selectionPath);
        manager.memoryExtractor()->setOpenCodeConfigPath(configPath);
        manager.memoryExtractor()->setSelectionStorePath(selectionPath);
        manager.memoryExtractor()->setTimeoutMs(100);
        manager.memoryExtractor()->setRetryBaseDelayMs(400);
        QVERIFY(manager.aiController()->saveSelection(QStringLiteral("good"),
                                                      QStringLiteral("model-a")));
        manager.load();
        manager.showPreferences();
        QApplication::processEvents();

        PreferencesWindow *preferences = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (!widget->isVisible())
                continue;
            if (auto *candidate = qobject_cast<PreferencesWindow *>(widget)) {
                preferences = candidate;
                break;
            }
        }
        QVERIFY(preferences);
        auto *status =
            preferences->findChild<QLabel *>(QStringLiteral("memoryStatusLabel"));
        auto *organize =
            preferences->findChild<QPushButton *>(QStringLiteral("organizeMemoryButton"));
        QVERIFY(status);
        QVERIFY(organize);
        QVERIFY(status->text().contains(QStringLiteral("待整理 1 篇")));

        QSignalSpy finishedSpy(manager.memoryExtractor(), &MemoryExtractor::finished);
        organize->click();
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), QStringLiteral("正在整理..."), 1000);
        MemoryStore memoryStore(store.databasePath());
        QTRY_VERIFY_WITH_TIMEOUT(
            memoryStore.processingRows().value(note.id).lastError
                .contains(QStringLiteral("请求超时")),
            2000);
        // During automatic retry backoff the stale error stays in SQLite but
        // the preferences label keeps showing the organizing state.
        QCOMPARE(status->text(), QStringLiteral("正在整理..."));
        QVERIFY(!status->text().contains(QStringLiteral("上次错误")));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("已整理 1 篇")), 1000);
        QVERIFY(status->text().contains(QStringLiteral("待整理 0 篇")));
        QVERIFY(!status->text().contains(QStringLiteral("上次错误")));
        QVERIFY(!memoryStore.isNotePending(note));
        QCOMPARE(memoryStore.loadMemories(note.id).size(), 2);
        preferences->hide();
    }

    void memoryExtractsOnCtrlSAndStartupSilently()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            const QJsonObject request = QJsonDocument::fromJson(body).object();
            const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
            const QString user = messages.at(1).toObject()
                                     .value(QStringLiteral("content")).toString();
            const QJsonObject payload = QJsonDocument::fromJson(user.toUtf8()).object();
            QJsonArray results;
            for (const QJsonValue &value : payload.value(QStringLiteral("notes")).toArray()) {
                const QString key = value.toObject()
                                        .value(QStringLiteral("note_id")).toString();
                QJsonArray memories;
                memories.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("fact")},
                                            {QStringLiteral("title"), QStringLiteral("事实")},
                                            {QStringLiteral("content"), QStringLiteral("内容")}});
                results.append(QJsonObject{
                    {QStringLiteral("note_id"), key},
                    {QStringLiteral("summary"), QStringLiteral("摘要")},
                    {QStringLiteral("event_time"), QJsonValue()},
                    {QStringLiteral("keywords"), QJsonArray{QStringLiteral("关键词")}},
                    {QStringLiteral("memories"), memories}});
            }
            const QString content = QString::fromUtf8(
                QJsonDocument(QJsonObject{{QStringLiteral("notes"), results}})
                    .toJson(QJsonDocument::Compact));
            return MockResponse{200, apiSuccessBody(content).toUtf8(), QByteArray(), 0};
        };

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QJsonObject options;
        options.insert(QStringLiteral("baseURL"),
                       QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
        options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
        QJsonObject provider;
        provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
        provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
        provider.insert(QStringLiteral("options"), options);
        QJsonObject models;
        models.insert(QStringLiteral("model-a"), QJsonObject());
        provider.insert(QStringLiteral("models"), models);
        QJsonObject config;
        config.insert(QStringLiteral("provider"),
                      QJsonObject{{QStringLiteral("good"), provider}});
        QFile configFile(configPath);
        QVERIFY(configFile.open(QIODevice::WriteOnly));
        configFile.write(QJsonDocument(config).toJson(QJsonDocument::Compact));
        configFile.close();

        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note first;
        first.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        first.createdAt = QDateTime::currentDateTime();
        first.updatedAt = first.createdAt;
        first.contentHtml = QStringLiteral("<p>第一篇</p>");
        first.plainText = QStringLiteral("第一篇");
        QVERIFY(store.save(first));
        Note second;
        second.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        second.createdAt = QDateTime::currentDateTime();
        second.updatedAt = second.createdAt;
        second.contentHtml = QStringLiteral("<p>第二篇</p>");
        second.plainText = QStringLiteral("第二篇");
        QVERIFY(store.save(second));

        NoteManager manager(&store, &settings);
        manager.aiController()->setOpenCodeConfigPath(configPath);
        manager.aiController()->setSelectionStorePath(selectionPath);
        manager.memoryExtractor()->setOpenCodeConfigPath(configPath);
        manager.memoryExtractor()->setSelectionStorePath(selectionPath);
        QVERIFY(manager.aiController()->saveSelection(QStringLiteral("good"),
                                                      QStringLiteral("model-a")));
        manager.load();
        NoteWindow *window = visibleWindowFor(first.id);
        QVERIFY(window);
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        window->activateWindow();
        editor->setFocus();
        QApplication::processEvents();
        QSignalSpy finishedSpy(manager.memoryExtractor(), &MemoryExtractor::finished);

        // Ctrl+S saves and silently extracts only the active note.
        QTest::keyClick(editor, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 1);
        MemoryStore memoryStore(store.databasePath());
        QVERIFY(!memoryStore.isNotePending(first));
        QVERIFY(memoryStore.isNotePending(second));
        QCOMPARE(memoryStore.loadMemories(first.id).size(), 2);
        QVERIFY(!window->aiPopup()
                    || !window->aiPopup()->isVisible());

        // Repeating Ctrl+S without content changes does not send a request.
        QTest::keyClick(editor, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 2, 1000);
        QCOMPARE(server.requests.size(), 1);

        // Editing and pressing Ctrl+S extracts the latest saved text once more.
        window->setEditing(true);
        editor->setFocus();
        QTest::keyClicks(editor, QStringLiteral(" updated"));
        QTest::keyClick(editor, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 3, 3000);
        QCOMPARE(server.requests.size(), 2);
        auto storedFirst = [&]() {
            for (const Note &candidate : store.loadAll()) {
                if (candidate.id == first.id)
                    return candidate;
            }
            return Note();
        };
        QVERIFY(store.loadAll().first().plainText != first.plainText);
        QVERIFY(!memoryStore.isNotePending(storedFirst()));

        // Disabled memory still saves on Ctrl+S but sends no extraction request.
        settings.setMemoryEnabled(false);
        QTest::keyClicks(editor, QStringLiteral(" again"));
        QTest::keyClick(editor, Qt::Key_S, Qt::ControlModifier);
        QApplication::processEvents();
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(memoryStore.isNotePending(storedFirst()));

        // Re-enabling and editing without Ctrl+S: quitting saves the edit and
        // cancels extraction without waiting for model requests.
        settings.setMemoryEnabled(true);
        window->setEditing(true);
        editor->setFocus();
        QApplication::processEvents();
        QTest::keyClicks(editor, QStringLiteral(" before-startup"));
        manager.quit();
        QApplication::processEvents();
        QCOMPARE(server.requests.size(), 2);
        QCOMPARE(finishedSpy.count(), 3);
        QCOMPARE(store.loadAll().size(), 2);
        QVERIFY(storedFirst().plainText.contains(QStringLiteral("before-startup")));
        QVERIFY(memoryStore.isNotePending(storedFirst()));
        QVERIFY(memoryStore.isNotePending(second));
        QVERIFY(!visibleWindowFor(first.id));

        // A new startup organizes all pending notes silently in the background.
        NoteManager restarted(&store, &settings);
        restarted.aiController()->setOpenCodeConfigPath(configPath);
        restarted.aiController()->setSelectionStorePath(selectionPath);
        restarted.memoryExtractor()->setOpenCodeConfigPath(configPath);
        restarted.memoryExtractor()->setSelectionStorePath(selectionPath);
        QVERIFY(restarted.aiController()->saveSelection(QStringLiteral("good"),
                                                       QStringLiteral("model-a")));
        restarted.load();
        settings.setMemoryEnabled(false);
        restarted.startMemoryExtractionOnStartup();
        QTest::qWait(50);
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(!restarted.memoryExtractor()->isActive());
        settings.setMemoryEnabled(true);
        QSignalSpy restartedSpy(restarted.memoryExtractor(), &MemoryExtractor::finished);
        restarted.startMemoryExtractionOnStartup();
        QTRY_COMPARE_WITH_TIMEOUT(restartedSpy.count(), 1, 3000);
        QCOMPARE(server.requests.size(), 3);
        QVERIFY(memoryStore.pendingNotes(store.loadAll()).isEmpty());
    }

    void destroyingManagerCancelsInFlightExtractionSafely()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &) {
            return MockResponse{200, apiSuccessBody(QStringLiteral("{}")).toUtf8(),
                                QByteArray(), 500};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QJsonObject options;
        options.insert(QStringLiteral("baseURL"),
                       QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
        options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
        QJsonObject provider;
        provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
        provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
        provider.insert(QStringLiteral("options"), options);
        provider.insert(QStringLiteral("models"),
                        QJsonObject{{QStringLiteral("model-a"), QJsonObject()}});
        QFile configFile(configPath);
        QVERIFY(configFile.open(QIODevice::WriteOnly));
        configFile.write(QJsonDocument(QJsonObject{
            {QStringLiteral("provider"),
             QJsonObject{{QStringLiteral("good"), provider}}}}).toJson(QJsonDocument::Compact));
        configFile.close();

        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.inLibrary = true;
        note.location = QStringLiteral("英语");
        note.contentHtml = QStringLiteral("<p>析构测试</p>");
        note.plainText = QStringLiteral("析构测试");
        QVERIFY(store.save(note));

        auto *manager = new NoteManager(&store, &settings);
        manager->aiController()->setOpenCodeConfigPath(configPath);
        manager->aiController()->setSelectionStorePath(selectionPath);
        manager->memoryExtractor()->setOpenCodeConfigPath(configPath);
        manager->memoryExtractor()->setSelectionStorePath(selectionPath);
        QVERIFY(manager->aiController()->saveSelection(QStringLiteral("good"),
                                                       QStringLiteral("model-a")));
        manager->load();
        manager->startMemoryExtractionOnStartup();
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 1, 1500);
        QVERIFY(manager->memoryExtractor()->isActive());

        // Destroying the manager must stop and join the worker before its
        // MemoryStore is released; no callback may touch freed memory later.
        delete manager;
        QTest::qWait(650);
        MemoryStore memoryStore(store.databasePath());
        QVERIFY(memoryStore.isNotePending(note));
        QVERIFY(memoryStore.loadMemories(note.id).isEmpty());
        QCOMPARE(server.requests.size(), 1);
    }

    void openNoteByIdShowsHiddenAndDockedNotes()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.contentHtml = QStringLiteral("<p>便签</p>");
        note.plainText = QStringLiteral("便签");
        QVERIFY(store.save(note));
        NoteManager manager(&store, &settings);
        manager.load();
        QVERIFY(visibleWindowFor(note.id));

        manager.hideAll();
        QVERIFY(!visibleWindowFor(note.id));
        QVERIFY(manager.openNoteById(note.id));
        QVERIFY(visibleWindowFor(note.id));
        bool hidden = true;
        for (const Note &candidate : manager.notes()) {
            if (candidate.id == note.id)
                hidden = candidate.hidden;
        }
        QVERIFY(!hidden);

        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        QVERIFY(manager.dockNote(note.id, DockEdge::Left, screen->name()));
        QVERIFY(!visibleWindowFor(note.id));
        QVERIFY(manager.openNoteById(note.id));
        QVERIFY(visibleWindowFor(note.id));
        QString dockEdge;
        for (const Note &candidate : manager.notes()) {
            if (candidate.id == note.id)
                dockEdge = dockEdgeToKey(candidate.dockEdge);
        }
        QVERIFY(dockEdge.isEmpty());
    }

    void recallWindowSubmitsOnEnterAndCancelsOnEscape()
    {
        RecallWindow window;
        window.show();
        QApplication::processEvents();
        auto *edit = window.findChild<QLineEdit *>(QStringLiteral("recallQuestionEdit"));
        QVERIFY(edit);
        RecallSource source;
        source.index = 2;
        source.title = QStringLiteral("来源标题");
        source.date = QStringLiteral("2026-12-22");
        source.location = QStringLiteral("英语");
        source.snippet = QStringLiteral("来源摘要");
        window.showAnswer(QStringLiteral("回答 [2]"), {source});
        bool foundNumberedSource = false;
        bool foundSourceMeta = false;
        for (QLabel *label : window.findChildren<QLabel *>()) {
            if (label->text() == QStringLiteral("[2] 来源标题"))
                foundNumberedSource = true;
            if (label->text() == QStringLiteral("英语 · 2026-12-22"))
                foundSourceMeta = true;
        }
        QVERIFY(foundNumberedSource);
        QVERIFY(foundSourceMeta);
        QSignalSpy submitted(&window, &RecallWindow::questionSubmitted);
        QSignalSpy cancelled(&window, &RecallWindow::cancelRequested);
        window.setQuestionText(QString(1500, QLatin1Char('a')));
        QCOMPARE(window.questionText().size(), 1000);
        window.setQuestionText(QStringLiteral("还记得 SQLite 吗"));
        edit->setFocus();
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(submitted.count(), 1);
        QCOMPARE(submitted.takeFirst().at(0).toString(), QStringLiteral("还记得 SQLite 吗"));
        QVERIFY(window.isLoading());

        QTest::keyClick(&window, Qt::Key_Escape);
        QCOMPARE(cancelled.count(), 1);
        QVERIFY(!window.isLoading());
        QVERIFY(window.isVisible());
        QTest::keyClick(&window, Qt::Key_Escape);
        QVERIFY(!window.isVisible());
    }

    void preferencesRecallShortcutValidatesConflicts()
    {
        PreferencesWindow preferences;
        preferences.setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                                 QKeySequence(QStringLiteral("Alt+2")),
                                 QKeySequence(QStringLiteral("Alt+3")));
        preferences.setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                                   QKeySequence(QStringLiteral("Alt+5")));
        auto *recallEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("recallShortcutEdit"));
        auto *translateEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("aiTranslateShortcutEdit"));
        auto *newEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("newShortcutEdit"));
        auto *featureCenterEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("featureCenterShortcutEdit"));
        QVERIFY(recallEdit);
        QVERIFY(translateEdit);
        QVERIFY(newEdit);
        QVERIFY(featureCenterEdit);
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(featureCenterEdit->keySequence(), QKeySequence(QStringLiteral("Alt+6")));

        QSignalSpy recallSpy(&preferences, &PreferencesWindow::recallShortcutChanged);
        QSignalSpy featureCenterSpy(&preferences,
                                    &PreferencesWindow::featureCenterShortcutChanged);
        QSignalSpy aiSpy(&preferences, &PreferencesWindow::aiShortcutsChanged);

        recallEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+1")));
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(recallSpy.count(), 0);
        recallEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(recallSpy.count(), 0);
        // Global shortcuts must not steal editor/window shortcuts, single keys,
        // or lack a usable global modifier.
        recallEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+B")));
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(recallSpy.count(), 0);
        recallEdit->setKeySequence(QKeySequence(QStringLiteral("A")));
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(recallSpy.count(), 0);
        recallEdit->setKeySequence(QKeySequence(QStringLiteral("Delete")));
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(recallSpy.count(), 0);
        newEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+B")));
        QCOMPARE(newEdit->keySequence(), QKeySequence(QStringLiteral("Alt+1")));
        newEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Shift+Z")));
        QCOMPARE(newEdit->keySequence(), QKeySequence(QStringLiteral("Alt+1")));
        newEdit->setKeySequence(QKeySequence(QStringLiteral("Space")));
        QCOMPARE(newEdit->keySequence(), QKeySequence(QStringLiteral("Alt+1")));
        featureCenterEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+1")));
        QCOMPARE(featureCenterEdit->keySequence(), QKeySequence(QStringLiteral("Alt+6")));
        QCOMPARE(featureCenterSpy.count(), 0);
        featureCenterEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(featureCenterEdit->keySequence(), QKeySequence(QStringLiteral("Alt+6")));
        featureCenterEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(featureCenterEdit->keySequence(), QKeySequence(QStringLiteral("Alt+6")));
        featureCenterEdit->setKeySequence(QKeySequence(QStringLiteral("A")));
        QCOMPARE(featureCenterEdit->keySequence(), QKeySequence(QStringLiteral("Alt+6")));
        recallEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+6")));
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(recallSpy.count(), 0);
        newEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+6")));
        QCOMPARE(newEdit->keySequence(), QKeySequence(QStringLiteral("Alt+1")));
        featureCenterEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        QCOMPARE(featureCenterSpy.count(), 1);
        QCOMPARE(featureCenterSpy.takeFirst().at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        recallEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(recallSpy.count(), 0);

        recallEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+J")));
        QCOMPARE(recallSpy.count(), 1);
        QCOMPARE(recallSpy.takeFirst().at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+J")));

        // AI shortcuts cannot reuse the accepted global recall shortcut or
        // editor-local shortcuts.
        translateEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+J")));
        QCOMPARE(translateEdit->keySequence(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(aiSpy.count(), 0);
        translateEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+B")));
        QCOMPARE(translateEdit->keySequence(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(aiSpy.count(), 0);
        translateEdit->setKeySequence(QKeySequence(QStringLiteral("A")));
        QCOMPARE(translateEdit->keySequence(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(aiSpy.count(), 0);

        // Clearing is allowed, and the restore button returns defaults.
        recallEdit->setKeySequence(QKeySequence());
        QCOMPARE(recallSpy.count(), 1);
        QVERIFY(recallSpy.takeFirst().at(0).value<QKeySequence>().isEmpty());
        QPushButton *restore = nullptr;
        for (QPushButton *button : preferences.findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("恢复默认")) {
                restore = button;
                break;
            }
        }
        QVERIFY(restore);
        restore->click();
        QCOMPARE(recallEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+I")));
        QCOMPARE(featureCenterEdit->keySequence(), QKeySequence(QStringLiteral("Alt+6")));
    }

    void recallWindowAnswersAndRestoresLibraryNote()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.responder = [](const QByteArray &body) {
            Q_UNUSED(body);
            const QString answer = QStringLiteral("你记得 12 月 21 日的 SQLite 存储迁移讨论 [1]。");
            return MockResponse{200, apiSuccessBody(answer).toUtf8(), QByteArray(), 0};
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QJsonObject options;
        options.insert(QStringLiteral("baseURL"),
                       QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
        options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
        QJsonObject provider;
        provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
        provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
        provider.insert(QStringLiteral("options"), options);
        provider.insert(QStringLiteral("models"),
                        QJsonObject{{QStringLiteral("model-a"), QJsonObject()}});
        QFile configFile(configPath);
        QVERIFY(configFile.open(QIODevice::WriteOnly));
        configFile.write(QJsonDocument(QJsonObject{
            {QStringLiteral("provider"),
             QJsonObject{{QStringLiteral("good"), provider}}}}).toJson(QJsonDocument::Compact));
        configFile.close();

        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::fromString(QStringLiteral("2026-12-21T10:00:00"),
                                               Qt::ISODate);
        note.updatedAt = note.createdAt;
        note.inLibrary = true;
        note.hidden = true;
        note.contentHtml = QStringLiteral("<p>SQLite 存储迁移讨论</p>");
        note.plainText = QStringLiteral("SQLite 存储迁移讨论");
        QVERIFY(store.save(note));
        MemoryStore memoryStore(store.databasePath());
        MemoryItem memory;
        memory.kind = MemoryKind::Episode;
        memory.title = QStringLiteral("摘要");
        memory.content = QStringLiteral("讨论 SQLite 存储迁移方案");
        memory.eventTime = QStringLiteral("2026-12-21");
        QString memoryError;
        QVERIFY2(memoryStore.replaceNoteMemories(note.id,
                                                 MemoryStore::contentHash(note.plainText),
                                                 {memory}, QDateTime::currentDateTime(),
                                                 kMemoryExtractorVersion, &memoryError),
                 qPrintable(memoryError));

        NoteManager manager(&store, &settings);
        manager.aiController()->setOpenCodeConfigPath(configPath);
        manager.aiController()->setSelectionStorePath(selectionPath);
        QVERIFY(manager.aiController()->saveSelection(QStringLiteral("good"),
                                                      QStringLiteral("model-a")));
        manager.memoryRecall()->setOpenCodeConfigPath(configPath);
        manager.memoryRecall()->setSelectionStorePath(selectionPath);
        manager.load();
        QVERIFY(!visibleWindowFor(note.id));

        manager.handleCommand(QStringLiteral("recall"));
        RecallWindow *recallWindow = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<RecallWindow *>(widget);
                candidate && candidate->isVisible()) {
                recallWindow = candidate;
                break;
            }
        }
        QVERIFY(recallWindow);
        recallWindow->setQuestionText(QStringLiteral("2026年12月21日 SQLite 存储迁移"));
        auto *askButton = recallWindow->findChild<QPushButton *>(
            QStringLiteral("recallAskButton"));
        QVERIFY(askButton);
        askButton->click();
        auto *answerView = recallWindow->findChild<QTextBrowser *>(
            QStringLiteral("recallAnswerView"));
        QVERIFY(answerView);
        QTRY_VERIFY_WITH_TIMEOUT(answerView->isVisible()
                                     && answerView->toPlainText().contains(QStringLiteral("SQLite")),
                                 3000);
        QCOMPARE(server.requests.size(), 1);
        auto *openButton = recallWindow->findChild<QPushButton *>(
            QStringLiteral("recallOpenNoteButton"));
        QVERIFY(openButton);
        QCOMPARE(openButton->property("noteId").toString(), note.id);
        openButton->click();
        QApplication::processEvents();
        QVERIFY(visibleWindowFor(note.id));
        bool inLibrary = true;
        for (const Note &candidate : manager.notes()) {
            if (candidate.id == note.id)
                inLibrary = candidate.inLibrary;
        }
        QVERIFY(!inLibrary);
        QVERIFY(recallWindow->isVisible());
    }

    void libraryWindowShowsFolderTreeAndFiltersNotes()
    {
        NoteTopBar bar;
        bool hasStoreButton = false;
        for (QToolButton *button : bar.findChildren<QToolButton *>()) {
            if (button->toolTip() == QStringLiteral("入库")) {
                hasStoreButton = true;
                break;
            }
        }
        QVERIFY(hasStoreButton);

        auto makeLibraryNote = [](const QString &title, const QString &location) {
            Note note;
            note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            note.inLibrary = true;
            note.location = location;
            note.plainText = title;
            note.createdAt = QDateTime::currentDateTime();
            note.updatedAt = note.createdAt;
            return note;
        };
        const Note diary = makeLibraryNote(QStringLiteral("学习日记"), QStringLiteral("学习日记"));
        const Note grammar = makeLibraryNote(QStringLiteral("语法"), QStringLiteral("英语/语法"));
        const Note tense =
            makeLibraryNote(QStringLiteral("时态"), QStringLiteral("英语/语法/时态"));
        const Note project = makeLibraryNote(QStringLiteral("项目"), QStringLiteral("实习/Project"));
        const Note loose = makeLibraryNote(QStringLiteral("未分类笔记"), QString());

        LibraryWindow window;
        window.setNotes({diary, grammar, tense, project, loose});
        window.show();
        QApplication::processEvents();
        QCOMPARE(window.windowTitle(), QStringLiteral("便签库"));
        auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("libraryFolderTree"));
        auto *countLabel = window.findChild<QLabel *>(QStringLiteral("libraryCountLabel"));
        QVERIFY(tree);
        QVERIFY(countLabel);
        QCOMPARE(countLabel->text(), QStringLiteral("5 张"));

        auto findItem = [tree](const QString &prefix) {
            std::function<QTreeWidgetItem *(QTreeWidgetItem *)> walk =
                [&walk, &prefix](QTreeWidgetItem *item) -> QTreeWidgetItem * {
                if (item->text(0).startsWith(prefix))
                    return item;
                for (int i = 0; i < item->childCount(); ++i) {
                    if (QTreeWidgetItem *found = walk(item->child(i)))
                        return found;
                }
                return nullptr;
            };
            for (int i = 0; i < tree->topLevelItemCount(); ++i) {
                if (QTreeWidgetItem *found = walk(tree->topLevelItem(i)))
                    return found;
            }
            return static_cast<QTreeWidgetItem *>(nullptr);
        };
        auto visibleIds = [&window] {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QApplication::processEvents();
            QSet<QString> ids;
            for (QWidget *row : window.findChildren<QWidget *>(QStringLiteral("libraryNoteRow"))) {
                if (row->isVisible())
                    ids.insert(row->property("noteId").toString());
            }
            return ids;
        };

        QTreeWidgetItem *allItem = findItem(QStringLiteral("全部便签 (5)"));
        QTreeWidgetItem *diaryItem = findItem(QStringLiteral("学习日记 (1)"));
        QTreeWidgetItem *englishItem = findItem(QStringLiteral("英语 (2)"));
        QTreeWidgetItem *grammarItem = findItem(QStringLiteral("语法 (2)"));
        QTreeWidgetItem *tenseItem = findItem(QStringLiteral("时态 (1)"));
        QTreeWidgetItem *internItem = findItem(QStringLiteral("实习 (1)"));
        QTreeWidgetItem *looseItem = findItem(QStringLiteral("未分类 (1)"));
        QVERIFY(allItem);
        QVERIFY(diaryItem);
        QVERIFY(englishItem);
        QVERIFY(grammarItem);
        QVERIFY(tenseItem);
        QVERIFY(internItem);
        QVERIFY(looseItem);
        QCOMPARE(grammarItem->parent(), englishItem);
        QCOMPARE(tenseItem->parent(), grammarItem);
        QCOMPARE(visibleIds(),
                 QSet<QString>({diary.id, grammar.id, tense.id, project.id, loose.id}));

        tree->setCurrentItem(grammarItem);
        QApplication::processEvents();
        QCOMPARE(countLabel->text(), QStringLiteral("2 张"));
        QCOMPARE(visibleIds(), QSet<QString>({grammar.id, tense.id}));
        tree->setCurrentItem(internItem);
        QApplication::processEvents();
        QCOMPARE(visibleIds(), QSet<QString>({project.id}));
        tree->setCurrentItem(looseItem);
        QApplication::processEvents();
        QCOMPARE(visibleIds(), QSet<QString>({loose.id}));
        tree->setCurrentItem(diaryItem);
        QApplication::processEvents();
        QCOMPARE(visibleIds(), QSet<QString>({diary.id}));

        // Rebuilding with new notes keeps a nested folder selected and expands
        // the ancestor chain needed to show it.
        tree->setCurrentItem(grammarItem);
        QApplication::processEvents();
        const Note voice = makeLibraryNote(QStringLiteral("语态"), QStringLiteral("英语/语法/语态"));
        window.setNotes({diary, grammar, tense, project, loose, voice});
        QApplication::processEvents();
        QTreeWidgetItem *current = tree->currentItem();
        QVERIFY(current);
        QCOMPARE(current->text(0), QStringLiteral("语法 (3)"));
        QCOMPARE(countLabel->text(), QStringLiteral("3 张"));
        QCOMPARE(visibleIds(), QSet<QString>({grammar.id, tense.id, voice.id}));
        QVERIFY(current->parent() && current->parent()->isExpanded());
        window.close();
    }

    void libraryFolderTreeHoverStyleIsReadableInDarkTheme()
    {
        ScopedApplicationPalette darkScope(darkTestPalette());
        QVERIFY(QApplication::palette().color(QPalette::Text).lightness() > 200);
        QVERIFY(QApplication::palette().color(QPalette::Base).lightness() < 100);

        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.inLibrary = true;
        note.location = QStringLiteral("英语/语法");
        note.plainText = QStringLiteral("语法");
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;

        LibraryWindow window;
        window.setNotes({note});
        window.show();
        QApplication::processEvents();
        auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("libraryFolderTree"));
        QVERIFY(tree);
        QVERIFY(tree->palette().color(QPalette::Text).lightness() < 120);
        QVERIFY(tree->palette().color(QPalette::Base).lightness() > 200);
        QVERIFY(tree->viewport()->palette().color(QPalette::Text).lightness() < 120);
        QVERIFY(tree->viewport()->palette().color(QPalette::Base).lightness() > 200);
        const QString style = tree->styleSheet();
        QVERIFY(style.contains(QStringLiteral("QTreeWidget::item:hover")));
        QVERIFY(style.contains(QStringLiteral("QTreeWidget::item:selected:hover")));
        QVERIFY(style.contains(QStringLiteral("rgba(47,111,235,0.06)")));
        QVERIFY(style.contains(QStringLiteral("color: #2B2B2B")));
        window.close();
    }

    void libraryFolderImportPreservesLocationsAndSkipsBrokenImages()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note seed;
        seed.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        seed.createdAt = QDateTime::currentDateTime();
        seed.updatedAt = seed.createdAt;
        seed.contentHtml = QStringLiteral("<p>seed</p>");
        seed.plainText = QStringLiteral("seed");
        QVERIFY(store.save(seed));

        NoteManager manager(&store, &settings);
        manager.load();
        const QString rootPath = directory.path() + QStringLiteral("/yuque");
        QVERIFY(QDir().mkpath(rootPath + QStringLiteral("/英语/阅读_files")));
        QVERIFY(QDir().mkpath(rootPath + QStringLiteral("/英语/语法")));
        QVERIFY(QDir().mkpath(rootPath + QStringLiteral("/学习日记/2026")));
        QImage image(12, 10, QImage::Format_ARGB32);
        image.fill(Qt::magenta);
        QVERIFY(image.save(rootPath + QStringLiteral("/英语/阅读_files/pic.png")));
        auto writeText = [](const QString &path, const QString &text) {
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly))
                return false;
            file.write(text.toUtf8());
            file.close();
            return true;
        };
        QVERIFY(writeText(rootPath + QStringLiteral("/英语/阅读.md"),
                          QStringLiteral("# 阅读\n\n保留正文\n\n![pic](阅读_files/pic.png)\n")));
        QVERIFY(writeText(rootPath + QStringLiteral("/英语/语法/基础.md"),
                          QStringLiteral("# 基础\n\n语法正文\n\n![坏图](missing.png)\n\n"
                                         "[附件](deck.pptx)\n")));
        QVERIFY(writeText(rootPath + QStringLiteral("/英语/语法/deck.pptx"),
                          QStringLiteral("not copied")));
        QVERIFY(writeText(rootPath + QStringLiteral("/学习日记/2026/计划.md"),
                          QStringLiteral("# 计划\n\n学习计划正文\n")));

        manager.importMarkdownFolderToLibrary(rootPath);
        QPointer<TransferProgressDialog> dialog;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<TransferProgressDialog *>(widget);
                candidate && candidate->isVisible()) {
                dialog = candidate;
                break;
            }
        }
        QVERIFY(dialog);
        QTRY_VERIFY_WITH_TIMEOUT(dialog->isFinished(), 8000);
        QCOMPARE(dialog->count(), 3);
        for (int i = 0; i < dialog->count(); ++i)
            QCOMPARE(dialog->statusAt(i), TransferProgressDialog::Status::Success);
        QCOMPARE(dialog->footerText(), QStringLiteral("导入完成"));
        QCOMPARE(manager.libraryCount(), 3);
        QCOMPARE(manager.activeCount(), 1);

        QString readingId;
        QString grammarId;
        QString planId;
        auto anyWindowForId = [](const QString &id) {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                if (auto *window = qobject_cast<NoteWindow *>(widget);
                    window && window->note().id == id) {
                    return true;
                }
            }
            return false;
        };
        for (const Note &note : manager.notes()) {
            if (note.plainText.contains(QStringLiteral("保留正文"))) {
                readingId = note.id;
                QCOMPARE(note.inLibrary, true);
                QCOMPARE(note.location, QStringLiteral("英语"));
                QCOMPARE(note.attachments.size(), 1);
                QVERIFY(QFileInfo::exists(note.attachments.first()));
                QVERIFY(!anyWindowForId(note.id));
            } else if (note.plainText.contains(QStringLiteral("语法正文"))) {
                grammarId = note.id;
                QCOMPARE(note.inLibrary, true);
                QCOMPARE(note.location, QStringLiteral("英语/语法"));
                QVERIFY(note.attachments.isEmpty());
                QVERIFY(note.contentHtml.contains(QStringLiteral("语法正文")));
                QVERIFY(!anyWindowForId(note.id));
            } else if (note.plainText.contains(QStringLiteral("学习计划正文"))) {
                planId = note.id;
                QCOMPARE(note.inLibrary, true);
                QCOMPARE(note.location, QStringLiteral("学习日记/2026"));
                QVERIFY(!anyWindowForId(note.id));
            }
        }
        QVERIFY(!readingId.isEmpty());
        QVERIFY(!grammarId.isEmpty());
        QVERIFY(!planId.isEmpty());

        QStringList copiedFiles;
        QDirIterator files(store.attachmentsRoot(), QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext())
            copiedFiles.append(files.next());
        QCOMPARE(copiedFiles.size(), 1);
        QVERIFY(!copiedFiles.first().endsWith(QStringLiteral(".pptx")));

        auto *viewButton =
            dialog->findChild<QPushButton *>(QStringLiteral("transferViewButton"));
        QVERIFY(viewButton);
        QVERIFY(viewButton->isVisible());
        viewButton->click();
        QApplication::processEvents();
        LibraryWindow *libraryWindow = visibleEmbeddedLibrary();
        QVERIFY(libraryWindow);
        auto *tree = libraryWindow->findChild<QTreeWidget *>(QStringLiteral("libraryFolderTree"));
        QVERIFY(tree);
        bool hasEnglish = false;
        bool hasDiary = false;
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            const QString text = tree->topLevelItem(i)->text(0);
            if (text == QStringLiteral("英语 (2)"))
                hasEnglish = true;
            if (text == QStringLiteral("学习日记 (1)"))
                hasDiary = true;
        }
        QVERIFY(hasEnglish);
        QVERIFY(hasDiary);
        libraryWindow->window()->close();
    }

    void newNoteLocationDialogCompletesAndValidatesPaths()
    {
        // Prove the dialog overrides an inherited dark theme instead of only
        // looking dark under the default light test palette.
        ScopedApplicationPalette darkScope(darkTestPalette());
        QVERIFY(QApplication::palette().color(QPalette::Text).lightness() > 200);
        QVERIFY(QApplication::palette().color(QPalette::Base).lightness() < 100);

        QList<Note> notes;
        Note english;
        english.location = QStringLiteral("英语/语法");
        notes.append(english);
        Note cpp;
        cpp.location = QStringLiteral("C++/C++11新特性");
        notes.append(cpp);

        const QStringList existing = NewNoteLocationDialog::existingLocations(notes);
        QVERIFY(existing.contains(QStringLiteral("英语")));
        QVERIFY(existing.contains(QStringLiteral("英语/语法")));
        QVERIFY(existing.contains(QStringLiteral("C++")));
        QVERIFY(existing.contains(QStringLiteral("C++/C++11新特性")));

        NewNoteLocationDialog dialog(notes);
        dialog.show();
        QApplication::processEvents();
        auto *input = dialog.findChild<QLineEdit *>(QStringLiteral("locationPathInput"));
        auto *list = dialog.findChild<QListWidget *>(QStringLiteral("locationSuggestionsList"));
        auto *confirm = dialog.findChild<QPushButton *>(QStringLiteral("locationConfirmButton"));
        auto *cancel = dialog.findChild<QPushButton *>(QStringLiteral("locationCancelButton"));
        QVERIFY(input);
        QVERIFY(list);
        QVERIFY(confirm);
        QVERIFY(cancel);
        auto textIsDark = [](const QPalette &palette, QPalette::ColorRole role) {
            return palette.color(role).lightness() < 120;
        };
        QVERIFY(textIsDark(input->palette(), QPalette::Text));
        QVERIFY(input->palette().color(QPalette::Base).lightness() > 200);
        QVERIFY(textIsDark(list->palette(), QPalette::Text));
        QVERIFY(list->palette().color(QPalette::Base).lightness() > 200);
        QVERIFY(textIsDark(list->viewport()->palette(), QPalette::Text));
        QVERIFY(list->viewport()->palette().color(QPalette::Base).lightness() > 200);
        QCOMPARE(list->count(), 5);
        QCOMPARE(list->item(0)->text(), QStringLiteral("未分类"));

        input->setText(QStringLiteral("英语"));
        QApplication::processEvents();
        QCOMPARE(list->count(), 2);
        QCOMPARE(list->item(0)->text(), QStringLiteral("/英语"));
        QCOMPARE(list->item(1)->text(), QStringLiteral("/英语/语法"));

        input->setText(QStringLiteral("/C++/C"));
        input->setFocus();
        QTest::keyClick(input, Qt::Key_Tab);
        QCOMPARE(input->text(), QStringLiteral("/C++/C++11新特性"));

        input->setText(QStringLiteral("/英"));
        QTest::keyClick(input, Qt::Key_Tab);
        QCOMPARE(input->text(), QStringLiteral("/英语"));

        input->setText(QStringLiteral("/不存在"));
        QTest::keyClick(input, Qt::Key_Tab);
        QCOMPARE(input->text(), QStringLiteral("/不存在"));

        input->clear();
        QApplication::processEvents();
        QListWidgetItem *grammar = nullptr;
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->text() == QStringLiteral("/英语/语法")) {
                grammar = list->item(i);
                break;
            }
        }
        QVERIFY(grammar);
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                          list->visualItemRect(grammar).center());
        QApplication::processEvents();
        QCOMPARE(input->text(), QStringLiteral("/英语/语法"));
        confirm->click();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QCOMPARE(dialog.selectedLocation(), QStringLiteral("英语/语法"));

        NewNoteLocationDialog emptyDialog(notes);
        emptyDialog.show();
        QApplication::processEvents();
        auto *emptyConfirm =
            emptyDialog.findChild<QPushButton *>(QStringLiteral("locationConfirmButton"));
        QVERIFY(emptyConfirm);
        emptyConfirm->click();
        QCOMPARE(emptyDialog.result(), int(QDialog::Accepted));
        QCOMPARE(emptyDialog.selectedLocation(), QString());
    }

    void newNoteLocationDialogConfirmsMissingPathCreation()
    {
        ScopedApplicationPalette darkScope(darkTestPalette());
        QList<Note> notes;
        Note english;
        english.location = QStringLiteral("英语");
        notes.append(english);

        NewNoteLocationDialog dialog(notes);
        dialog.show();
        QApplication::processEvents();
        auto *input = dialog.findChild<QLineEdit *>(QStringLiteral("locationPathInput"));
        auto *confirm = dialog.findChild<QPushButton *>(QStringLiteral("locationConfirmButton"));
        QVERIFY(input);
        QVERIFY(confirm);
        input->setText(QStringLiteral("/新目录/子项"));

        QString prompt;
        bool promptPaletteOk = false;
        QTimer::singleShot(0, [&prompt, &promptPaletteOk] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *box = qobject_cast<QMessageBox *>(widget);
                if (!box || !box->isVisible())
                    continue;
                prompt = box->text();
                promptPaletteOk = box->palette().color(QPalette::Text).lightness() < 120
                    && box->palette().color(QPalette::Base).lightness() > 200;
                if (QAbstractButton *yes = box->button(QMessageBox::Yes))
                    yes->click();
                return;
            }
        });
        confirm->click();
        QApplication::processEvents();
        QCOMPARE(prompt, QStringLiteral("该路径不存在，是否创建？"));
        QVERIFY(promptPaletteOk);
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QCOMPARE(dialog.selectedLocation(), QStringLiteral("新目录/子项"));

        NewNoteLocationDialog noDialog(notes);
        noDialog.show();
        QApplication::processEvents();
        auto *noInput = noDialog.findChild<QLineEdit *>(QStringLiteral("locationPathInput"));
        auto *noConfirm =
            noDialog.findChild<QPushButton *>(QStringLiteral("locationConfirmButton"));
        QVERIFY(noInput);
        QVERIFY(noConfirm);
        noInput->setText(QStringLiteral("/新建目录"));
        QTimer::singleShot(0, [&prompt, &promptPaletteOk] {
            promptPaletteOk = false;
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *box = qobject_cast<QMessageBox *>(widget);
                if (!box || !box->isVisible())
                    continue;
                prompt = box->text();
                promptPaletteOk = box->palette().color(QPalette::Text).lightness() < 120
                    && box->palette().color(QPalette::Base).lightness() > 200;
                if (QAbstractButton *no = box->button(QMessageBox::No))
                    no->click();
                return;
            }
        });
        noConfirm->click();
        QApplication::processEvents();
        QCOMPARE(prompt, QStringLiteral("该路径不存在，是否创建？"));
        QVERIFY(promptPaletteOk);
        QVERIFY(noDialog.isVisible());
        QVERIFY(noDialog.result() != int(QDialog::Accepted));

        bool warningPaletteOk = false;
        QTimer::singleShot(0, [&warningPaletteOk] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *box = qobject_cast<QMessageBox *>(widget);
                if (!box || !box->isVisible())
                    continue;
                warningPaletteOk =
                    box->palette().color(QPalette::Text).lightness() < 120
                    && box->palette().color(QPalette::Base).lightness() > 200;
                if (QAbstractButton *ok = box->button(QMessageBox::Ok))
                    ok->click();
                return;
            }
        });
        noInput->setText(QStringLiteral("../非法"));
        noConfirm->click();
        QApplication::processEvents();
        QVERIFY(warningPaletteOk);
        QVERIFY(noDialog.isVisible());
        QVERIFY(noDialog.selectedLocation().isEmpty());

        noInput->setText(QStringLiteral("/英语"));
        noConfirm->click();
        QCOMPARE(noDialog.result(), int(QDialog::Accepted));
        QCOMPARE(noDialog.selectedLocation(), QStringLiteral("英语"));
        noDialog.close();
        dialog.close();
    }

    void newNoteDialogCreatesNoteWithSelectedLocation()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note seed;
        seed.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        seed.inLibrary = true;
        seed.location = QStringLiteral("英语/语法");
        seed.createdAt = QDateTime::currentDateTime();
        seed.updatedAt = seed.createdAt;
        seed.contentHtml = QStringLiteral("<p>existing</p>");
        seed.plainText = QStringLiteral("existing");
        QVERIFY(store.save(seed));

        NoteManager manager(&store, &settings);
        manager.load();
        QCOMPARE(manager.notes().size(), 1);

        bool sawDialog = false;
        QString pathPrompt;
        QTimer::singleShot(0, [&sawDialog, &pathPrompt] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *dialog = qobject_cast<NewNoteLocationDialog *>(widget);
                if (!dialog || !dialog->isVisible())
                    continue;
                sawDialog = true;
                auto *input =
                    dialog->findChild<QLineEdit *>(QStringLiteral("locationPathInput"));
                auto *confirm =
                    dialog->findChild<QPushButton *>(QStringLiteral("locationConfirmButton"));
                if (!input || !confirm)
                    return;
                input->setText(QStringLiteral("/新目录/子项"));
                QTimer::singleShot(0, [&pathPrompt] {
                    for (QWidget *promptWidget : QApplication::topLevelWidgets()) {
                        auto *box = qobject_cast<QMessageBox *>(promptWidget);
                        if (!box || !box->isVisible())
                            continue;
                        pathPrompt = box->text();
                        if (QAbstractButton *yes = box->button(QMessageBox::Yes))
                            yes->click();
                        return;
                    }
                });
                confirm->click();
                return;
            }
        });
        manager.handleCommand(QStringLiteral("new"));
        QVERIFY(sawDialog);
        QCOMPARE(pathPrompt, QStringLiteral("该路径不存在，是否创建？"));
        QCOMPARE(manager.notes().size(), 2);
        const Note created = manager.notes().last();
        QVERIFY(!created.inLibrary);
        QCOMPARE(created.location, QStringLiteral("新目录/子项"));
        NoteWindow *window = visibleWindowFor(created.id);
        QVERIFY(window);
        QVERIFY(window->isEditing());
        QVERIFY(NewNoteLocationDialog::existingLocations(manager.notes())
                    .contains(QStringLiteral("新目录/子项")));
        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        editor->insertPlainText(QStringLiteral("按位置新建"));
        manager.storeNote(created.id);
        QApplication::processEvents();
        bool foundLibrary = false;
        for (const Note &note : store.loadAll()) {
            if (note.id != created.id)
                continue;
            foundLibrary = note.inLibrary;
            QCOMPARE(note.location, QStringLiteral("新目录/子项"));
            QVERIFY(note.plainText.contains(QStringLiteral("按位置新建")));
        }
        QVERIFY(foundLibrary);
    }

    void newNoteDialogCancelAndUnclassifiedEntry()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        NoteManager manager(&store, &settings);
        manager.load();

        bool sawDialog = false;
        QTimer::singleShot(0, [&sawDialog] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *dialog = qobject_cast<NewNoteLocationDialog *>(widget);
                if (!dialog || !dialog->isVisible())
                    continue;
                sawDialog = true;
                if (auto *cancel =
                        dialog->findChild<QPushButton *>(QStringLiteral("locationCancelButton")))
                    cancel->click();
                return;
            }
        });
        manager.handleCommand(QStringLiteral("new"));
        QVERIFY(sawDialog);
        // load() creates the initial empty note when the store is empty.
        QCOMPARE(manager.notes().size(), 1);

        bool createdDialog = false;
        QTimer::singleShot(0, [&createdDialog] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *dialog = qobject_cast<NewNoteLocationDialog *>(widget);
                if (!dialog || !dialog->isVisible())
                    continue;
                createdDialog = true;
                if (auto *confirm =
                        dialog->findChild<QPushButton *>(QStringLiteral("locationConfirmButton")))
                    confirm->click();
                return;
            }
        });
        manager.handleCommand(QStringLiteral("new"));
        QVERIFY(createdDialog);
        QCOMPARE(manager.notes().size(), 2);
        const Note created = manager.notes().last();
        QCOMPARE(created.location, QString());
        NoteWindow *window = visibleWindowFor(created.id);
        QVERIFY(window);

        QToolButton *plus = nullptr;
        for (QToolButton *button : window->findChildren<QToolButton *>()) {
            if (button->toolTip() == QStringLiteral("新建便签")) {
                plus = button;
                break;
            }
        }
        QVERIFY(plus);
        bool plusSawDialog = false;
        QTimer::singleShot(0, [&plusSawDialog] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *dialog = qobject_cast<NewNoteLocationDialog *>(widget);
                if (!dialog || !dialog->isVisible())
                    continue;
                plusSawDialog = true;
                if (auto *cancel =
                        dialog->findChild<QPushButton *>(QStringLiteral("locationCancelButton")))
                    cancel->click();
                return;
            }
        });
        plus->click();
        QVERIFY(plusSawDialog);
        QCOMPARE(manager.notes().size(), 2);

        NoteEditor *editor = window->findChild<NoteEditor *>();
        QVERIFY(editor);
        editor->insertPlainText(QStringLiteral("未分类新建"));
        manager.storeNote(created.id);
        QApplication::processEvents();
        bool foundLibrary = false;
        for (const Note &note : store.loadAll()) {
            if (note.id != created.id)
                continue;
            foundLibrary = note.inLibrary;
            QCOMPARE(note.location, QString());
        }
        QVERIFY(foundLibrary);
    }

    void preferencesCloudControlsAndSignals()
    {
        PreferencesWindow preferences;
        auto *serverEdit = preferences.findChild<QLineEdit *>(QStringLiteral("cloudServerEdit"));
        auto *userEdit = preferences.findChild<QLineEdit *>(QStringLiteral("cloudUserEdit"));
        auto *passwordEdit =
            preferences.findChild<QLineEdit *>(QStringLiteral("cloudPasswordEdit"));
        auto *statusLabel =
            preferences.findChild<QLabel *>(QStringLiteral("cloudStatusLabel"));
        auto *login = preferences.findChild<QPushButton *>(QStringLiteral("cloudLoginButton"));
        auto *registerButton =
            preferences.findChild<QPushButton *>(QStringLiteral("cloudRegisterButton"));
        auto *logout = preferences.findChild<QPushButton *>(QStringLiteral("cloudLogoutButton"));
        auto *upload = preferences.findChild<QPushButton *>(QStringLiteral("cloudUploadButton"));
        auto *restore = preferences.findChild<QPushButton *>(QStringLiteral("cloudRestoreButton"));
        auto *cancel = preferences.findChild<QPushButton *>(QStringLiteral("cloudCancelButton"));
        QVERIFY(serverEdit && userEdit && passwordEdit && statusLabel);
        QVERIFY(login && registerButton && logout && upload && restore && cancel);
        QCOMPARE(passwordEdit->echoMode(), QLineEdit::Password);
        QCOMPARE(serverEdit->text(), QStringLiteral("https://8.141.113.19"));

        preferences.setCloudSessionState(QStringLiteral("https://8.141.113.19"),
                                         QStringLiteral("alice"), false,
                                         QStringLiteral("未登录"));
        QCOMPARE(serverEdit->text(), QStringLiteral("https://8.141.113.19"));
        QCOMPARE(userEdit->text(), QStringLiteral("alice"));
        QCOMPARE(statusLabel->text(), QStringLiteral("未登录"));
        QVERIFY(login->isEnabled());
        QVERIFY(registerButton->isEnabled());
        QVERIFY(!logout->isEnabled());
        QVERIFY(!upload->isEnabled());
        QVERIFY(!restore->isEnabled());
        QVERIFY(!cancel->isEnabled());

        preferences.setCloudBusy(true);
        QVERIFY(!serverEdit->isEnabled());
        QVERIFY(!userEdit->isEnabled());
        QVERIFY(!passwordEdit->isEnabled());
        QVERIFY(!login->isEnabled());
        QVERIFY(!registerButton->isEnabled());
        QVERIFY(cancel->isEnabled());
        preferences.setCloudCancelEnabled(false);
        QVERIFY(!cancel->isEnabled());
        preferences.setCloudCancelEnabled(true);
        QVERIFY(cancel->isEnabled());
        preferences.setCloudBusy(false);

        preferences.setCloudSessionState(QStringLiteral("https://8.141.113.19"),
                                         QStringLiteral("alice"), true,
                                         QStringLiteral("已登录"));
        QVERIFY(login->isEnabled());
        QVERIFY(logout->isEnabled());
        QVERIFY(upload->isEnabled());
        QVERIFY(restore->isEnabled());
        QVERIFY(!cancel->isEnabled());

        passwordEdit->setText(QStringLiteral("secret-pass-1"));
        QSignalSpy loginSpy(&preferences, &PreferencesWindow::cloudLoginRequested);
        login->click();
        QCOMPARE(loginSpy.count(), 1);
        QCOMPARE(loginSpy.takeFirst().at(0).toString(), QStringLiteral("https://8.141.113.19"));
        preferences.clearCloudPassword();
        QVERIFY(passwordEdit->text().isEmpty());

        passwordEdit->setText(QStringLiteral("secret-pass-1"));
        QSignalSpy registerSpy(&preferences, &PreferencesWindow::cloudRegisterRequested);
        registerButton->click();
        QCOMPARE(registerSpy.count(), 1);
        QCOMPARE(registerSpy.takeFirst().at(2).toString(), QStringLiteral("secret-pass-1"));

        QSignalSpy logoutSpy(&preferences, &PreferencesWindow::cloudLogoutRequested);
        QSignalSpy uploadSpy(&preferences, &PreferencesWindow::cloudUploadRequested);
        QSignalSpy restoreSpy(&preferences, &PreferencesWindow::cloudRestoreRequested);
        logout->click();
        upload->click();
        restore->click();
        QCOMPARE(logoutSpy.count(), 1);
        QCOMPARE(uploadSpy.count(), 1);
        QCOMPARE(restoreSpy.count(), 1);
    }

    void featureCenterActionsAndNavigation()
    {
        PreferencesWindow preferences;
        QCOMPARE(preferences.windowTitle(), QStringLiteral("功能中心"));
        auto *stack = preferences.findChild<QStackedWidget *>(QStringLiteral("featurePages"));
        QVERIFY(stack);
        QCOMPARE(stack->count(), 9);
        for (int i = 0; i < stack->count(); ++i) {
            auto *nav = preferences.findChild<QPushButton *>(
                QStringLiteral("featureNavButton%1").arg(i));
            QVERIFY(nav);
            QVERIFY(nav->isCheckable());
            nav->click();
            QCOMPARE(stack->currentIndex(), i);
        }

        auto checkAction = [&preferences](const QString &objectName, auto signal) {
            auto *button = preferences.findChild<QPushButton *>(objectName);
            QVERIFY2(button, qPrintable(objectName));
            QSignalSpy spy(&preferences, signal);
            button->click();
            QCOMPARE(spy.count(), 1);
        };
        checkAction(QStringLiteral("actionNewNoteButton"), &PreferencesWindow::newNoteRequested);
        checkAction(QStringLiteral("actionShowAllButton"), &PreferencesWindow::showAllRequested);
        checkAction(QStringLiteral("actionHideAllButton"), &PreferencesWindow::hideAllRequested);
        checkAction(QStringLiteral("actionLibraryButton"), &PreferencesWindow::libraryRequested);
        checkAction(QStringLiteral("actionRecallButton"), &PreferencesWindow::recallRequested);
        checkAction(QStringLiteral("actionImportMarkdownButton"),
                    &PreferencesWindow::importMarkdownRequested);
        checkAction(QStringLiteral("actionImportFolderButton"),
                    &PreferencesWindow::importLibraryFolderRequested);
        checkAction(QStringLiteral("actionExportMarkdownButton"),
                    &PreferencesWindow::exportMarkdownRequested);
        checkAction(QStringLiteral("quitButton"), &PreferencesWindow::quitRequested);
    }

    void escapeClosesFeatureCenter()
    {
        PreferencesWindow preferences;
        QSignalSpy visibilitySpy(&preferences, &PreferencesWindow::visibilityChanged);
        preferences.show();
        QApplication::processEvents();
        QVERIFY(preferences.isVisible());
        QTest::keyClick(&preferences, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!preferences.isVisible());
        QCOMPARE(visibilitySpy.count(), 2);

        // Escape from a child input must also close the feature center.
        preferences.show();
        QApplication::processEvents();
        auto *edit = preferences.findChild<QLineEdit *>(QStringLiteral("cloudServerEdit"));
        QVERIFY(edit);
        edit->setFocus();
        QTest::keyClick(edit, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!preferences.isVisible());
    }

    void managerFeatureCenterShortcutAndCommand()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        NoteManager manager(&store, &settings);
        manager.load();
        QSignalSpy shortcutSpy(&manager, &NoteManager::featureCenterShortcutChanged);
        manager.handleCommand(QStringLiteral("preferences"));
        QApplication::processEvents();

        PreferencesWindow *preferences = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<PreferencesWindow *>(widget);
                candidate && candidate->isVisible()) {
                preferences = candidate;
                break;
            }
        }
        QVERIFY(preferences);
        auto *edit = preferences->findChild<QKeySequenceEdit *>(
            QStringLiteral("featureCenterShortcutEdit"));
        QVERIFY(edit);
        QCOMPARE(edit->keySequence(), QKeySequence(QStringLiteral("Alt+6")));
        edit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        QCOMPARE(shortcutSpy.count(), 1);
        QCOMPARE(shortcutSpy.takeFirst().at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        QCOMPARE(settings.featureCenterShortcut(),
                 QKeySequence(QStringLiteral("Ctrl+Shift+F")));

        preferences->hide();
        QApplication::processEvents();
        manager.handleCommand(QStringLiteral("preferences"));
        QApplication::processEvents();
        QVERIFY(preferences->isVisible());
    }

    void managerCloudSyncUiFlow()
    {
        FakeCloud cloud;
        MockHttpServer server;
        server.responder = [&](const QByteArray &body) { return cloud.handle(server, body); };
        QVERIFY(server.listen());
        const QString url = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.contentHtml = QStringLiteral("<p>云端集成便签</p>");
        note.plainText = QStringLiteral("云端集成便签");
        QVERIFY(store.save(note));
        const QString cloudStatePath = directory.path() + QStringLiteral("/config/cloud.json");
        NoteManager manager(&store, &settings, nullptr, cloudStatePath);
        manager.load();
        manager.showPreferences();
        QApplication::processEvents();

        PreferencesWindow *preferences = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (!widget->isVisible())
                continue;
            if (auto *candidate = qobject_cast<PreferencesWindow *>(widget)) {
                preferences = candidate;
                break;
            }
        }
        QVERIFY(preferences);
        auto *serverEdit =
            preferences->findChild<QLineEdit *>(QStringLiteral("cloudServerEdit"));
        auto *userEdit = preferences->findChild<QLineEdit *>(QStringLiteral("cloudUserEdit"));
        auto *passwordEdit =
            preferences->findChild<QLineEdit *>(QStringLiteral("cloudPasswordEdit"));
        auto *statusLabel =
            preferences->findChild<QLabel *>(QStringLiteral("cloudStatusLabel"));
        auto *registerButton =
            preferences->findChild<QPushButton *>(QStringLiteral("cloudRegisterButton"));
        auto *upload = preferences->findChild<QPushButton *>(QStringLiteral("cloudUploadButton"));
        auto *restore =
            preferences->findChild<QPushButton *>(QStringLiteral("cloudRestoreButton"));
        auto *logout = preferences->findChild<QPushButton *>(QStringLiteral("cloudLogoutButton"));
        QVERIFY(serverEdit && userEdit && passwordEdit && statusLabel);
        QVERIFY(registerButton && upload && restore && logout);

        serverEdit->setText(url);
        userEdit->setText(QStringLiteral("alice"));
        passwordEdit->setText(QStringLiteral("secret-pass-1"));
        registerButton->click();
        QTRY_VERIFY_WITH_TIMEOUT(statusLabel->text().contains(QStringLiteral("已登录")), 5000);
        QVERIFY(passwordEdit->text().isEmpty());
        QVERIFY(upload->isEnabled());
        QVERIFY(restore->isEnabled());
        QVERIFY(logout->isEnabled());
        QVERIFY(QFileInfo::exists(cloudStatePath));
        {
            QFile stateFile(cloudStatePath);
            QVERIFY(stateFile.open(QIODevice::ReadOnly));
            const QByteArray stateBytes = stateFile.readAll();
            QVERIFY(!stateBytes.contains("secret-pass-1"));
            QVERIFY(!stateBytes.contains("password"));
#ifndef Q_OS_WIN
            const QFile::Permissions permissions = QFile::permissions(cloudStatePath);
            QVERIFY(permissions.testFlag(QFileDevice::ReadOwner));
            QVERIFY(!permissions.testFlag(QFileDevice::ReadGroup));
            QVERIFY(!permissions.testFlag(QFileDevice::ReadOther));
#endif
        }

        upload->click();
        QTRY_VERIFY_WITH_TIMEOUT(
            statusLabel->text().contains(QStringLiteral("上传完成：云端版本 1")), 10000);
        QVERIFY(cloud.snapshots.contains(QStringLiteral("alice")));
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 1);

        // Simulate another device uploading revision 2, then confirm overwrite.
        cloud.revisions.insert(QStringLiteral("alice"), 2);
        bool conflictAnswered = false;
        QTimer conflictTimer;
        conflictTimer.setInterval(10);
        QObject::connect(&conflictTimer, &QTimer::timeout, [&] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            if (QAbstractButton *yes = box->button(QMessageBox::Yes)) {
                conflictAnswered = true;
                yes->click();
            }
        });
        conflictTimer.start();
        upload->click();
        QTRY_VERIFY_WITH_TIMEOUT(
            statusLabel->text().contains(QStringLiteral("上传完成：云端版本 3")), 10000);
        conflictTimer.stop();
        QVERIFY(conflictAnswered);
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 3);

        manager.createNote(NoteColor::Blue);
        QCOMPARE(manager.notes().size(), 2);
        bool restoreAnswered = false;
        QTimer restoreTimer;
        restoreTimer.setInterval(10);
        QObject::connect(&restoreTimer, &QTimer::timeout, [&] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            if (QAbstractButton *yes = box->button(QMessageBox::Yes)) {
                restoreAnswered = true;
                yes->click();
            }
        });
        cloud.delayedStatusMs = 400;
        restoreTimer.start();
        restore->click();
        QTRY_VERIFY_WITH_TIMEOUT(
            statusLabel->text().contains(QStringLiteral("正在从云端恢复")), 2000);
        QVERIFY(!visibleWindowFor(note.id));
        manager.showAll();
        manager.showLibrary();
        manager.showRecall();
        QVERIFY(!visibleWindowFor(note.id));
        manager.createNote(NoteColor::Mint);
        QCOMPARE(manager.notes().size(), 2);
        QTRY_VERIFY_WITH_TIMEOUT(
            statusLabel->text().contains(QStringLiteral("恢复完成：云端版本 3")), 10000);
        restoreTimer.stop();
        cloud.delayedStatusMs = 0;
        QVERIFY(restoreAnswered);
        QCOMPARE(manager.notes().size(), 1);
        QCOMPARE(manager.notes().first().id, note.id);
        QVERIFY(visibleWindowFor(note.id));
        const QStringList backups =
            QDir(directory.path() + QStringLiteral("/data/backup"))
                .entryList(QStringList{QStringLiteral("cloud-restore-*")}, QDir::Dirs);
        QVERIFY(!backups.isEmpty());

        logout->click();
        QTRY_VERIFY_WITH_TIMEOUT(
            statusLabel->text().contains(QStringLiteral("已退出登录")), 5000);
        QVERIFY(!upload->isEnabled());
        QVERIFY(cloud.tokens.isEmpty());
        preferences->hide();
    }

    void managerUpdateUiFlow()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
        const QByteArray packageBytes("DNote update package bytes");
        const QString packageUrl =
            serverUrl + QStringLiteral("/downloads/DNote-9.9.9-update.bin");
        const QString sha256 = QString::fromLatin1(
            QCryptographicHash::hash(packageBytes, QCryptographicHash::Sha256).toHex());
        QJsonObject package;
        package.insert(QStringLiteral("url"), packageUrl);
        package.insert(QStringLiteral("size"), static_cast<double>(packageBytes.size()));
        package.insert(QStringLiteral("sha256"), sha256);
        QJsonObject manifest;
        manifest.insert(QStringLiteral("version"), QStringLiteral("9.9.9"));
        manifest.insert(QStringLiteral("channel"), QStringLiteral("stable"));
        manifest.insert(QStringLiteral("platform"), UpdateService::currentPlatform());
        manifest.insert(QStringLiteral("arch"), UpdateService::currentArch());
        manifest.insert(QStringLiteral("releaseNotes"), QStringLiteral("修复若干问题"));
        const QString deltaFileName = QStringLiteral("DNote-9.9.9-from-delta.bin");
        QJsonObject delta;
        delta.insert(QStringLiteral("fromVersion"), QStringLiteral(DNOTE_VERSION));
        delta.insert(QStringLiteral("url"), serverUrl + QStringLiteral("/downloads/")
                                                + deltaFileName);
        delta.insert(QStringLiteral("size"), static_cast<double>(packageBytes.size()));
        delta.insert(QStringLiteral("sha256"), sha256);
        manifest.insert(QStringLiteral("delta"), delta);
        manifest.insert(QStringLiteral("package"), package);
        const QByteArray manifestBytes =
            QJsonDocument(manifest).toJson(QJsonDocument::Compact);
        server.responder = [&](const QByteArray &) {
            MockResponse response;
            if (server.lastRequestLine.contains("/api/v1/update/latest"))
                response.body = manifestBytes;
            else if (server.lastRequestLine.contains("/downloads/"))
                response.body = packageBytes;
            else
                response.status = 404;
            return response;
        };

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        settings.setUpdateServerUrl(serverUrl);
        NoteManager manager(&store, &settings);
        manager.load();
        manager.showPreferences();
        QApplication::processEvents();

        PreferencesWindow *preferences = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (!widget->isVisible())
                continue;
            if (auto *candidate = qobject_cast<PreferencesWindow *>(widget)) {
                preferences = candidate;
                break;
            }
        }
        QVERIFY(preferences);
        auto *statusLabel = preferences->findChild<QLabel *>(
            QStringLiteral("updateStatusLabel"));
        auto *notesLabel = preferences->findChild<QLabel *>(
            QStringLiteral("updateNotesLabel"));
        auto *currentLabel = preferences->findChild<QLabel *>(
            QStringLiteral("updateCurrentVersionLabel"));
        auto *checkButton = preferences->findChild<QPushButton *>(
            QStringLiteral("updateCheckButton"));
        auto *downloadButton = preferences->findChild<QPushButton *>(
            QStringLiteral("updateDownloadButton"));
        auto *installButton = preferences->findChild<QPushButton *>(
            QStringLiteral("updateInstallButton"));
        auto *skipButton = preferences->findChild<QPushButton *>(
            QStringLiteral("updateSkipButton"));
        auto *autoCheck = preferences->findChild<QCheckBox *>(
            QStringLiteral("updateAutoCheckCheckbox"));
        QVERIFY(statusLabel && notesLabel && currentLabel);
        QVERIFY(checkButton && downloadButton && installButton && skipButton && autoCheck);
        auto *updateNav = preferences->findChild<QPushButton *>(
            QStringLiteral("featureNavButton8"));
        QVERIFY(updateNav);
        updateNav->click();
        QVERIFY(currentLabel->text().contains(QStringLiteral("当前版本")));
        QVERIFY(autoCheck->isChecked());
        QVERIFY(!downloadButton->isVisible());
        QVERIFY(!installButton->isVisible());

        auto waitForStatus = [&](const QString &needle, int timeout) {
            QElapsedTimer timer;
            timer.start();
            while (!statusLabel->text().contains(needle) && timer.elapsed() < timeout)
                QTest::qWait(20);
            if (!statusLabel->text().contains(needle)) {
                qWarning().noquote()
                    << "update status(hex):" << statusLabel->text().toUtf8().toHex()
                    << "requests:" << server.requests.size()
                    << "last:" << server.lastRequestLine;
            }
            return statusLabel->text().contains(needle);
        };

        checkButton->click();
        QVERIFY2(waitForStatus(QStringLiteral("发现新版本 9.9.9"), 5000),
                 "update check did not report the new version");
        QVERIFY(notesLabel->isVisible());
        QVERIFY(notesLabel->text().contains(QStringLiteral("修复若干问题")));
        QVERIFY(downloadButton->isVisible());

        downloadButton->click();
        QVERIFY2(waitForStatus(QStringLiteral("已下载并校验"), 5000),
                 "update download did not finish");
        QVERIFY(installButton->isVisible());
        QVERIFY(!downloadButton->isVisible());
        // Do not click install in tests: it would spawn the platform installer.
        QVERIFY(server.lastRequestLine.contains(deltaFileName.toUtf8()));
        QVERIFY(QFileInfo::exists(QDir(QDir::tempPath())
                                      .filePath(QStringLiteral("DNote-updates/")
                                                + deltaFileName)));

        // Skip is available while an update is offered; re-check and skip it.
        checkButton->click();
        QVERIFY2(waitForStatus(QStringLiteral("发现新版本 9.9.9"), 5000),
                 "second update check did not report the new version");
        QVERIFY(skipButton->isEnabled());
        skipButton->click();
        QVERIFY2(waitForStatus(QStringLiteral("已跳过版本 9.9.9"), 2000),
                 "skip action did not update the status");
        QCOMPARE(settings.skippedUpdateVersion(), QStringLiteral("9.9.9"));
        QVERIFY(!installButton->isVisible());

        autoCheck->setChecked(false);
        QCOMPARE(settings.autoCheckUpdates(), false);

        // Startup checks are throttled for 24 hours after a successful check.
        const int requestsBefore = server.requests.size();
        manager.checkForUpdatesOnStartup();
        QTest::qWait(100);
        QCOMPARE(server.requests.size(), requestsBefore);

        QFile::remove(QDir(QDir::tempPath())
                          .filePath(QStringLiteral("DNote-updates/") + deltaFileName));
        preferences->hide();
    }
};

QTEST_MAIN(TestNoteManager)
#include "tst_notemanager.moc"
