#include "NoteManager.h"

#include "DNoteVersion.h"
#include "AiController.h"
#include "LibraryWindow.h"
#include "DockRail.h"
#include "ExportSelectionDialog.h"
#include "MarkdownTransfer.h"
#include "RecallWindow.h"
#include "memory/MemoryExtractor.h"
#include "memory/MemoryRecall.h"
#include "memory/MemoryStore.h"
#include "platform/Notification.h"
#include "platform/update/UpdateInstaller.h"
#include "NewNoteLocationDialog.h"
#include "NoteStore.h"
#include "NoteWindow.h"
#include "PreferencesWindow.h"
#include "ReminderScheduler.h"
#include "Settings.h"
#include "Theme.h"
#include "Toast.h"
#include "TransferProgressDialog.h"
#include "sync/CloudSyncService.h"
#include "update/UpdatePackageVerifier.h"
#include "update/UpdateService.h"
#include "update/VersionComparator.h"
#include "util/Paths.h"

#include <QApplication>
#include <QCursor>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMessageBox>
#include <QDialog>
#include <QPointer>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QUrl>

#include <algorithm>

namespace {

// Copies editor/window-owned fields into the stored note. Dock, hidden and
// library state stay owned by NoteManager so a stale window snapshot can never
// bring back a previous lifecycle state.
void applyNoteSnapshot(Note &stored, const Note &snapshot)
{
    stored.color = snapshot.color;
    stored.customColor = snapshot.customColor;
    stored.fontFamily = snapshot.fontFamily;
    stored.pinned = snapshot.pinned;
    stored.geometry = snapshot.geometry;
    stored.reminderAt = snapshot.reminderAt;
    stored.reminderFired = snapshot.reminderFired;
    stored.contentHtml = snapshot.contentHtml;
    stored.plainText = snapshot.plainText;
    stored.collapsedTodos = snapshot.collapsedTodos;
    stored.opacity = snapshot.opacity;
    stored.fontPointSize = snapshot.fontPointSize;
    stored.layoutVersion = snapshot.layoutVersion;
    stored.updatedAt = snapshot.updatedAt;
}

// Attachments are cleaned only after a window closes, so an empty document can
// still list an attachment that the user just removed. Ignore that stale list
// when deciding whether storing the note in the library should delete it.
bool hasEmptyStoreContent(const Note &note)
{
    if (!note.plainText.trimmed().isEmpty())
        return false;
    const QString html = note.contentHtml.toLower();
    return !html.contains(QStringLiteral("<img")) && !html.contains(QStringLiteral("<table"))
        && !html.contains(QStringLiteral("<hr"));
}

} // namespace

NoteManager::NoteManager(NoteStore *store, Settings *settings, QObject *parent,
                         const QString &cloudStatePath)
    : QObject(parent)
    , m_store(store)
    , m_settings(settings)
    , m_aiController(new AiController(this))
    , m_memoryStore(new MemoryStore(m_store->databasePath()))
    , m_memoryExtractor(new MemoryExtractor(m_memoryStore, this))
    , m_memoryRecall(new MemoryRecall(m_memoryStore, this))
    , m_cloudSync(new CloudSyncService(this))
    , m_cloudState(new CloudSyncState(cloudStatePath))
    , m_updateService(new UpdateService(this))
    , m_updateInstaller(createUpdateInstaller(this))
{
    QString cloudLoadError;
    if (!m_cloudState->load(&m_cloudSettings, &cloudLoadError))
        qWarning() << "DNote: cloud sync state load failed:" << cloudLoadError;
    connect(m_cloudSync, &CloudSyncService::authFinished, this,
            &NoteManager::onCloudAuthFinished);
    connect(m_cloudSync, &CloudSyncService::logoutFinished, this,
            &NoteManager::onCloudLogoutFinished);
    connect(m_cloudSync, &CloudSyncService::uploadFinished, this,
            &NoteManager::onCloudUploadFinished);
    connect(m_cloudSync, &CloudSyncService::restoreFinished, this,
            &NoteManager::onCloudRestoreFinished);
    connect(m_cloudSync, &CloudSyncService::progressChanged, this,
            [this](const QString &message) { setCloudStatus(message); });
    connect(m_cloudSync, &CloudSyncService::cancelEnabledChanged, this,
            [this](bool enabled) {
                if (m_preferencesWindow)
                    m_preferencesWindow->setCloudCancelEnabled(enabled);
            });
    connect(m_memoryExtractor, &MemoryExtractor::changed, this,
            [this] { updateMemoryStatus(); });
    connect(m_memoryExtractor, &MemoryExtractor::finished, this,
            [this] { updateMemoryStatus(); });
    connect(m_memoryRecall, &MemoryRecall::finished, this,
            [this](quint64, const QString &answer) {
                if (m_recallWindow && m_memoryRecall)
                    m_recallWindow->showAnswer(answer, m_memoryRecall->sources());
            });
    connect(m_memoryRecall, &MemoryRecall::failed, this,
            [this](quint64, AiError, const QString &message) {
                if (m_recallWindow)
                    m_recallWindow->showError(message);
            });
    connect(m_updateService, &UpdateService::checkFinished, this,
            &NoteManager::onUpdateCheckFinished);
    connect(m_updateService, &UpdateService::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                if (m_preferencesWindow)
                    m_preferencesWindow->setUpdateDownloadProgress(received, total);
            });
    connect(m_updateService, &UpdateService::downloadFinished, this,
            &NoteManager::onUpdateDownloadFinished);
}

NoteManager::~NoteManager()
{
    if (m_aiController)
        m_aiController->cancelAll();
    if (m_memoryExtractor) {
        // Stop and join the extraction worker before releasing its store.
        disconnect(m_memoryExtractor, nullptr, this, nullptr);
        delete m_memoryExtractor;
        m_memoryExtractor = nullptr;
    }
    if (m_memoryRecall) {
        disconnect(m_memoryRecall, nullptr, this, nullptr);
        m_memoryRecall->cancel();
    }
    if (m_cloudSync) {
        disconnect(m_cloudSync, nullptr, this, nullptr);
        delete m_cloudSync;
        m_cloudSync = nullptr;
    }
    if (m_updateService) {
        disconnect(m_updateService, nullptr, this, nullptr);
        delete m_updateService;
        m_updateService = nullptr;
    }
    if (m_updateInstaller) {
        delete m_updateInstaller;
        m_updateInstaller = nullptr;
    }
    delete m_cloudState;
    m_cloudState = nullptr;
    if (m_preferencesWindow) {
        delete m_preferencesWindow;
        m_preferencesWindow = nullptr;
    }
    delete m_recallWindow;
    m_recallWindow = nullptr;
    delete m_memoryStore;
    m_memoryStore = nullptr;
    if (m_transferTimer)
        m_transferTimer->stop();
    if (m_transferDialog) {
        delete m_transferDialog;
        m_transferDialog = nullptr;
    }
    for (DockRail *rail : m_dockRails) {
        rail->hide();
        delete rail;
    }
    m_dockRails.clear();
}

void NoteManager::load()
{
    QString loadError;
    m_notes = m_store->loadAll(&loadError);
    if (!loadError.isEmpty())
        qWarning() << "DNote: some notes could not be loaded:" << loadError;
    if (m_notes.isEmpty()) {
        Note note;
        if (m_settings->firstRun()) {
            note.contentHtml = QStringLiteral(
                "<h1>欢迎使用 DNote 👋</h1>"
                "<p>让重要的事，始终留在眼前。</p>"
                "<h2>常用操作</h2>"
                "<ul>"
                "<li>顶栏：拖动、换色、新建、置顶、提醒、隐藏、入库</li>"
                "<li>托盘菜单：功能中心、关于 DNote；常用操作集中在功能中心</li>"
                "<li>全局快捷键：Alt+1 新建，Alt+2 显示全部，Alt+3 隐藏全部，Ctrl+I 回忆便签，Alt+6 功能中心</li>"
                "</ul>"
                "<h2>编辑</h2>"
                "<ul>"
                "<li>直接输入，内容会自动保存</li>"
                "<li>Ctrl+B / Ctrl+U 加粗、下划线</li>"
                "<li>底部工具栏可切换标题、列表、待办、链接和图片</li>"
                "</ul>"
                "<p>完成后点顶栏 ✓ 入库，4 秒内可以撤销。</p>");
            note.plainText = QStringLiteral(
                "欢迎使用 DNote\n"
                "让重要的事，始终留在眼前。\n"
                "常用操作：顶栏拖动、换色、新建、置顶、提醒、隐藏、入库。\n"
                "托盘菜单：功能中心、关于 DNote；常用操作集中在功能中心。\n"
                "全局快捷键：Alt+1 新建，Alt+2 显示全部，Alt+3 隐藏全部，Ctrl+I 回忆便签，Alt+6 功能中心。\n"
                "编辑：直接输入自动保存；Ctrl+B/U 加粗、下划线；底部工具栏可切换标题、列表、待办、链接和图片。\n"
                "完成后点顶栏 ✓ 入库，4 秒内可以撤销。");
        }
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.color = NoteColor::Yellow;
        note.pinned = true;
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.geometry = nextGeometry();
        m_notes.append(note);
        saveNote(m_notes.last());
    }
    m_settings->setFirstRun(false);

    m_toast = new Toast;
    connect(m_toast, &Toast::undoClicked, this, [this] {
        if (!m_lastStoredId.isEmpty()) {
            const QString id = m_lastStoredId;
            m_lastStoredId.clear();
            restoreNote(id);
        }
    });

    m_reminderScheduler = new ReminderScheduler(this);
    connect(m_reminderScheduler, &ReminderScheduler::reminderDue, this, &NoteManager::onReminderDue);

    for (Note &note : m_notes) {
        if (!note.inLibrary && !note.hidden && note.dockEdge == DockEdge::None)
            createWindow(note);
    }
    rebuildDockRails();
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
        if (screen) {
            connect(screen, &QScreen::availableGeometryChanged, this,
                    [this] { rebuildDockRails(); });
        }
        rebuildDockRails();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this,
            [this] { rebuildDockRails(); });
    for (QScreen *screen : QGuiApplication::screens()) {
        connect(screen, &QScreen::availableGeometryChanged, this,
                [this] { rebuildDockRails(); });
    }
    // DSticky shows one note when everything was hidden, so that starting the
    // application never leaves the desktop without a visible entry point.
    const bool hasDockTabs = std::any_of(m_notes.cbegin(), m_notes.cend(), [](const Note &note) {
        return !note.hidden && note.dockEdge != DockEdge::None;
    });
    if (m_windows.isEmpty() && !hasDockTabs) {
        for (Note &note : m_notes) {
            if (note.inLibrary)
                continue;
            note.hidden = false;
            saveNote(note);
            if (note.dockEdge != DockEdge::None)
                rebuildDockRails();
            else
                createWindow(note);
            break;
        }
    }
    updateCounts();
    updateReminders();
}

Note *NoteManager::findNote(const QString &id)
{
    for (Note &note : m_notes) {
        if (note.id == id)
            return &note;
    }
    return nullptr;
}

const Note *NoteManager::findNote(const QString &id) const
{
    for (const Note &note : m_notes) {
        if (note.id == id)
            return &note;
    }
    return nullptr;
}

QList<Note> NoteManager::libraryNotes() const
{
    QList<Note> notes = m_notes;
    std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) {
        const int byLocation = QString::localeAwareCompare(a.location, b.location);
        if (byLocation != 0)
            return byLocation < 0;
        const int byTitle = QString::localeAwareCompare(a.displayTitle(), b.displayTitle());
        if (byTitle != 0)
            return byTitle < 0;
        return a.id < b.id;
    });
    return notes;
}

int NoteManager::activeCount() const
{
    int count = 0;
    for (const Note &note : m_notes) {
        if (!note.inLibrary)
            ++count;
    }
    return count;
}

int NoteManager::libraryCount() const
{
    int count = 0;
    for (const Note &note : m_notes) {
        if (note.inLibrary)
            ++count;
    }
    return count;
}

bool NoteManager::requiresDeleteConfirmation(const Note &note)
{
    if (!note.plainText.trimmed().isEmpty() || !note.attachments.isEmpty())
        return true;
    const QString html = note.contentHtml.toLower();
    return html.contains(QStringLiteral("<img")) || html.contains(QStringLiteral("<table"))
        || html.contains(QStringLiteral("<hr"));
}

QRect NoteManager::nextGeometry() const
{
    QRect available;
    if (QScreen *screen = QGuiApplication::screenAt(QCursor::pos()))
        available = screen->availableGeometry();
    else if (QScreen *screen = QGuiApplication::primaryScreen())
        available = screen->availableGeometry();
    const QSize size(Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
    const int offset = (m_windows.size() % 8) * 24;
    QRect geometry(QPoint(0, 0), size);
    geometry.moveCenter(available.center() + QPoint(offset, offset));
    const int margin = 20;
    const int x = std::clamp(geometry.left(), available.left() + margin,
                             std::max(available.left() + margin,
                                      available.right() - geometry.width() - margin));
    const int y = std::clamp(geometry.top(), available.top() + margin,
                             std::max(available.top() + margin,
                                      available.bottom() - geometry.height() - margin));
    geometry.moveTopLeft(QPoint(x, y));
    return geometry;
}

void NoteManager::createNote(NoteColor color, const QString &location)
{
    if (m_cloudRestoreInProgress)
        return;
    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.color = color;
    note.pinned = true;
    note.location = normalizeNoteLocation(location);
    note.createdAt = QDateTime::currentDateTime();
    note.updatedAt = note.createdAt;
    note.geometry = nextGeometry();
    m_notes.append(note);
    saveNote(m_notes.last());
    NoteWindow *window = createWindow(m_notes.last());
    window->show();
    window->raise();
    window->activateWindow();
    window->setEditing(true);
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

void NoteManager::showNewNoteDialog(NoteColor color)
{
    if (m_cloudRestoreInProgress)
        return;
    if (m_creatingNote)
        return;
    m_creatingNote = true;
    NewNoteLocationDialog dialog(m_notes, QApplication::activeWindow());
    const bool accepted = dialog.exec() == QDialog::Accepted;
    const QString location = dialog.selectedLocation();
    m_creatingNote = false;
    if (accepted)
        createNote(color, location);
}

NoteWindow *NoteManager::createWindow(Note &note)
{
    if (m_cloudRestoreInProgress)
        return nullptr;
    if (NoteWindow *existing = m_windows.value(note.id)) {
        existing->show();
        existing->raise();
        return existing;
    }
    auto *window = new NoteWindow(note);
    window->setDefaultFontFamily(m_settings->defaultFontFamily());
    window->setAiController(m_aiController);
    window->setAiShortcuts(m_settings->aiTranslateShortcut(),
                           m_settings->aiExplainShortcut());
    const QString noteId = note.id;
    window->setAttachmentFileSaver([this, noteId](const QString &path) {
        if (m_cloudRestoreInProgress)
            return QString();
        QString error;
        const QString saved = m_store->addAttachment(noteId, path, &error);
        if (!saved.isEmpty()) {
            if (Note *stored = findNote(noteId))
                stored->attachments.append(saved);
        } else {
            qWarning() << "DNote: attachment failed:" << error;
        }
        return saved;
    });
    window->setImageSaver([this, noteId](const QImage &image) {
        if (m_cloudRestoreInProgress)
            return QString();
        QString error;
        const QString saved = m_store->addImageAttachment(noteId, image, &error);
        if (!saved.isEmpty()) {
            if (Note *stored = findNote(noteId))
                stored->attachments.append(saved);
        } else {
            qWarning() << "DNote: image save failed:" << error;
        }
        return saved;
    });
    connect(window, &NoteWindow::saveRequested, this, &NoteManager::onSaveRequested);
    connect(window, &NoteWindow::manualSaveRequested, this,
            &NoteManager::onManualSaveRequested);
    connect(window, &NoteWindow::hideRequested, this, &NoteManager::onHideRequested);
    connect(window, &NoteWindow::storeRequested, this, &NoteManager::onStoreRequested);
    connect(window, &NoteWindow::collapseRequested, this, &NoteManager::collapseNote);
    connect(window, &NoteWindow::dragFinished, this, &NoteManager::onDragFinished);
    connect(window, &NoteWindow::markdownCopied, this, [this, window] {
        if (!m_toast)
            return;
        const QRect anchor = window->geometry().adjusted(
            Theme::ShadowMargin, Theme::ShadowMargin,
            -Theme::ShadowMargin, -Theme::ShadowMargin);
        m_toast->showMessage(QStringLiteral("已复制markdown格式到粘贴板"), QString(), anchor);
    });
    connect(window, &NoteWindow::newNoteRequested, this, [this] { showNewNoteDialog(); });
    connect(window, &NoteWindow::reminderChanged, this, [this](const QString &id, const QDateTime &dateTime) {
        if (Note *stored = findNote(id)) {
            stored->reminderAt = dateTime;
            stored->reminderFired = false;
            saveNote(*stored);
            updateReminders();
        }
    });
    m_windows.insert(note.id, window);
    window->show();
    return window;
}

void NoteManager::onSaveRequested(const Note &note)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *stored = findNote(note.id);
    if (!stored)
        return;
    applyNoteSnapshot(*stored, note);
    QString error;
    const bool saved = m_store->save(*stored, &error);
    if (!saved)
        qWarning() << "DNote: save failed:" << error;
    if (NoteWindow *window = m_windows.value(note.id))
        window->setSaveState(saved ? QStringLiteral("已保存") : QStringLiteral("保存失败"));
    if (m_preferencesWindow)
        m_preferencesWindow->updateLibraryNote(*stored);
    updateCounts();
    updateReminders();
}

void NoteManager::onManualSaveRequested(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    NoteWindow *window = m_windows.value(id);
    if (!window)
        return;
    window->flushSave();
    if (!m_settings->memoryEnabled() || !m_memoryExtractor)
        return;
    const Note *note = findNote(id);
    if (!note)
        return;
    m_memoryExtractor->extractNotes({*note});
}

void NoteManager::onHideRequested(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    // A library note opened for viewing has no desktop hidden state; its
    // window has already hidden itself and the note stays in the library.
    if (note->inLibrary)
        return;
    note->hidden = true;
    saveNote(*note);
    updateCounts();
}

void NoteManager::onStoreRequested(const QString &id)
{
    storeNote(id);
}

void NoteManager::storeNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    // A library note opened for viewing is already stored: closing the window
    // must not create an undo entry that would take it out of the library.
    if (note->inLibrary) {
        closeWindow(id);
        return;
    }
    if (NoteWindow *window = m_windows.value(id))
        window->flushSave();
    // Re-find: the window flush above may have rewritten the stored note.
    note = findNote(id);
    if (!note)
        return;
    // An empty note has no content worth storing: remove it directly instead
    // of letting blank entries accumulate in the library list.
    if (hasEmptyStoreContent(*note)) {
        if (!deleteNotePermanently(id)) {
            QMessageBox::warning(m_windows.value(id), QStringLiteral("删除失败"),
                                 QStringLiteral("便签文件无法删除，请检查磁盘权限或空间。"));
        }
        return;
    }
    closeWindow(id);
    // Re-find again after closing the window, which may reconcile attachments.
    note = findNote(id);
    if (!note)
        return;
    note->inLibrary = true;
    note->hidden = false;
    note->dockEdge = DockEdge::None;
    note->dockScreen.clear();
    // Storing the note in the library completes its desktop lifecycle, so a
    // pending reminder must not fire later after the note is taken out again.
    note->reminderAt = QDateTime();
    note->reminderFired = false;
    saveNote(*note);
    m_lastStoredId = id;
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
    if (m_toast)
        m_toast->showMessage(QStringLiteral("便签已入库"));
}

void NoteManager::viewLibraryNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    if (note->dockEdge != DockEdge::None) {
        expandDockedNote(id);
        return;
    }
    if (note->hidden) {
        note->hidden = false;
        saveNote(*note);
    }
    NoteWindow *window = m_windows.value(id);
    if (!window)
        window = createWindow(*note);
    if (!window)
        return;
    window->show();
    window->raise();
    window->activateWindow();
}

void NoteManager::restoreNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    note->inLibrary = false;
    note->hidden = false;
    note->dockEdge = DockEdge::None;
    note->dockScreen.clear();
    saveNote(*note);
    createWindow(*note)->show();
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

bool NoteManager::openNoteById(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return false;
    Note *note = findNote(id);
    if (!note)
        return false;
    if (note->inLibrary) {
        restoreNote(id);
    } else if (note->dockEdge != DockEdge::None) {
        expandDockedNote(id);
    } else {
        if (note->hidden) {
            note->hidden = false;
            saveNote(*note);
        }
        NoteWindow *window = m_windows.value(id);
        if (!window)
            window = createWindow(*note);
        if (window) {
            window->show();
            window->raise();
            window->activateWindow();
        }
        rebuildDockRails();
        updateCounts();
        updateReminders();
    }
    if (NoteWindow *window = m_windows.value(id)) {
        window->show();
        window->raise();
        window->activateWindow();
    }
    return m_windows.contains(id);
}

void NoteManager::showRecall()
{
    if (m_cloudRestoreInProgress)
        return;
    if (!m_recallWindow) {
        m_recallWindow = new RecallWindow;
        connect(m_recallWindow, &RecallWindow::questionSubmitted, this,
                &NoteManager::onRecallQuestion);
        connect(m_recallWindow, &RecallWindow::cancelRequested, this, [this] {
            if (m_memoryRecall)
                m_memoryRecall->cancel();
        });
        connect(m_recallWindow, &RecallWindow::openNoteRequested, this,
                [this](const QString &id) { openNoteById(id); });
    }
    m_recallWindow->showWithFocus();
}

void NoteManager::onRecallQuestion(const QString &question)
{
    if (!m_memoryRecall)
        return;
    if (m_recallWindow)
        m_recallWindow->showLoading();
    m_memoryRecall->ask(question);
}

void NoteManager::collapseNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note || note->dockEdge != DockEdge::None)
        return;
    NoteWindow *window = m_windows.value(id);

    QRect visual;
    QScreen *screen = nullptr;
    if (window) {
        visual = window->geometry().adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                             -Theme::ShadowMargin, -Theme::ShadowMargin);
        screen = QGuiApplication::screenAt(window->geometry().center());
    } else {
        visual = note->geometry.adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                         -Theme::ShadowMargin, -Theme::ShadowMargin);
        screen = QGuiApplication::screenAt(note->geometry.center());
    }
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    const QRect available = screen->availableGeometry();
    const DockEdge edge = DockRail::edgeAt(
        visual, visual.center(), available, std::max(available.width(), available.height()));
    if (edge == DockEdge::None)
        return;
    dockNote(id, edge, screen->name());
}

bool NoteManager::deleteNotePermanently(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return false;
    Note *note = findNote(id);
    if (!note)
        return false;
    const Note snapshot = *note;
    QString error;
    if (!m_store->remove(snapshot, &error)) {
        qWarning() << "DNote: delete failed:" << error;
        return false;
    }
    if (m_memoryExtractor)
        m_memoryExtractor->forgetNote(id);
    closeWindow(id, false);
    for (int i = 0; i < m_notes.size(); ++i) {
        if (m_notes.at(i).id == id) {
            m_notes.removeAt(i);
            break;
        }
    }
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
    return true;
}

void NoteManager::confirmDelete(const QString &id, QWidget *parent)
{
    NoteWindow *window = m_windows.value(id);
    Note liveNote;
    if (window) {
        // The debounced save may not have reached disk yet; the delete
        // confirmation must see the text the user just typed.
        window->flushSave();
        liveNote = window->note();
    }
    const Note *stored = findNote(id);
    if (!stored)
        return;
    const Note &note = window ? liveNote : *stored;
    QPointer<QWidget> parentGuard(parent);
    // An empty note has nothing to lose; only ask when text, images, tables or
    // separators exist.
    if (requiresDeleteConfirmation(note)) {
        const auto result = QMessageBox::question(parentGuard ? parentGuard.data() : nullptr,
                                                  QStringLiteral("删除便签"),
                                                  QStringLiteral("删除后无法恢复，确定删除这张便签吗？"),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (result != QMessageBox::Yes)
            return;
    }

    if (!deleteNotePermanently(id)) {
        QMessageBox::warning(parentGuard ? parentGuard.data() : nullptr,
                             QStringLiteral("删除失败"),
                             QStringLiteral("便签文件无法删除，请检查磁盘权限或空间。"));
    }
}

void NoteManager::closeWindow(const QString &id, bool allowClose)
{
    NoteWindow *window = m_windows.take(id);
    if (!window)
        return;
    window->setAllowClose(allowClose);
    if (allowClose) {
        window->flushSave();
        // The window is gone, so its undo stack can no longer bring a deleted
        // image back: this is the first moment an unreferenced file is safe to
        // remove from disk.
        if (Note *note = findNote(id))
            reconcileAttachments(*note);
    }
    // Hiding an active window deactivates it, which can ask the editor to
    // flush; suspend saves first so closing without allowClose never writes.
    window->suspendSaving();
    window->hide();
    window->deleteLater();
}

void NoteManager::showAll()
{
    if (m_cloudRestoreInProgress)
        return;
    for (Note &note : m_notes) {
        // Docked notes (including library notes collapsed into the capsule)
        // use the same persisted hidden flag as active desktop notes.
        const bool usesHiddenState = !note.inLibrary || note.dockEdge != DockEdge::None;
        if (usesHiddenState) {
            const bool wasHidden = note.hidden;
            note.hidden = false;
            if (wasHidden)
                saveNote(note);
        }
        if (note.dockEdge != DockEdge::None)
            continue; // docked notes reappear through their rail tab
        if (note.inLibrary) {
            if (NoteWindow *window = m_windows.value(note.id))
                window->show();
            continue;
        }
        createWindow(note)->show();
    }
    rebuildDockRails();
    updateCounts();
}

void NoteManager::hideAll()
{
    if (m_cloudRestoreInProgress)
        return;
    for (Note &note : m_notes) {
        if (!note.inLibrary || note.dockEdge != DockEdge::None) {
            if (!note.hidden) {
                note.hidden = true;
                saveNote(note);
            }
        }
        if (NoteWindow *window = m_windows.value(note.id))
            window->hide();
    }
    rebuildDockRails();
    updateCounts();
}

void NoteManager::toggleNotes()
{
    if (m_cloudRestoreInProgress)
        return;
    bool anyVisible = false;
    for (NoteWindow *window : m_windows) {
        if (window->isVisible()) {
            anyVisible = true;
            break;
        }
    }
    if (!anyVisible) {
        anyVisible = std::any_of(m_notes.cbegin(), m_notes.cend(), [](const Note &note) {
            return !note.hidden && note.dockEdge != DockEdge::None;
        });
    }
    if (anyVisible)
        hideAll();
    else
        showAll();
}

void NoteManager::showLibrary()
{
    if (m_cloudRestoreInProgress)
        return;
    showPreferences();
    if (!m_preferencesWindow)
        return;
    m_preferencesWindow->setLibraryNotes(libraryNotes());
    m_preferencesWindow->showLibraryPage();
    m_preferencesWindow->raise();
    m_preferencesWindow->activateWindow();
}

void NoteManager::showPreferences()
{
    if (!m_preferencesWindow) {
        m_preferencesWindow = new PreferencesWindow;
        m_preferencesWindow->setShortcuts(m_settings->newShortcut(),
                                          m_settings->showAllShortcut(),
                                          m_settings->hideAllShortcut());
        connect(m_preferencesWindow, &PreferencesWindow::shortcutsChanged, this,
                [this](const QKeySequence &newShortcut, const QKeySequence &showAll, const QKeySequence &hideAll) {
                    m_settings->setNewShortcut(newShortcut);
                    m_settings->setShowAllShortcut(showAll);
                    m_settings->setHideAllShortcut(hideAll);
                    emit shortcutsChanged(newShortcut, showAll, hideAll);
                });
        connect(m_preferencesWindow, &PreferencesWindow::restoreDefaultsRequested, this, [this] {
            m_settings->restoreShortcutDefaults();
            const QKeySequence newShortcut(QStringLiteral("Alt+1"));
            const QKeySequence showAll(QStringLiteral("Alt+2"));
            const QKeySequence hideAll(QStringLiteral("Alt+3"));
            const QKeySequence recall(QStringLiteral("Ctrl+I"));
            const QKeySequence featureCenter(QStringLiteral("Alt+6"));
            const QKeySequence aiTranslate(QStringLiteral("Alt+4"));
            const QKeySequence aiExplain(QStringLiteral("Alt+5"));
            m_preferencesWindow->setAiShortcuts(aiTranslate, aiExplain);
            m_preferencesWindow->setRecallShortcut(recall);
            m_preferencesWindow->setFeatureCenterShortcut(featureCenter);
            for (NoteWindow *window : m_windows)
                window->setAiShortcuts(aiTranslate, aiExplain);
            emit shortcutsChanged(newShortcut, showAll, hideAll);
            emit recallShortcutChanged(recall);
            emit featureCenterShortcutChanged(featureCenter);
        });
        connect(m_preferencesWindow, &PreferencesWindow::recallShortcutChanged, this,
                [this](const QKeySequence &shortcut) {
                    m_settings->setRecallShortcut(shortcut);
                    emit recallShortcutChanged(shortcut);
                });
        connect(m_preferencesWindow, &PreferencesWindow::featureCenterShortcutChanged, this,
                [this](const QKeySequence &shortcut) {
                    m_settings->setFeatureCenterShortcut(shortcut);
                    emit featureCenterShortcutChanged(shortcut);
                });
        connect(m_preferencesWindow, &PreferencesWindow::aiSelectionChanged, this,
                [this](const QString &provider, const QString &model) {
                    QString error;
                    if (!m_aiController->saveSelection(provider, model, &error)) {
                        qWarning() << "DNote: AI selection save failed:" << error;
                        m_preferencesWindow->setAiStatusMessage(error);
                        return;
                    }
                    m_preferencesWindow->setAiStatusMessage(
                        QStringLiteral("只读读取 OpenCode 配置；切换后立即保存所选 "
                                       "provider/model，Key 不由 DNote 保存。"));
                });
        connect(m_preferencesWindow, &PreferencesWindow::aiShortcutsChanged, this,
                [this](const QKeySequence &translate, const QKeySequence &explain) {
                    m_settings->setAiTranslateShortcut(translate);
                    m_settings->setAiExplainShortcut(explain);
                    for (NoteWindow *window : m_windows)
                        window->setAiShortcuts(translate, explain);
                });
        connect(m_preferencesWindow, &PreferencesWindow::openDataDirRequested, this, [] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(Paths::dataRoot()));
        });
        connect(m_preferencesWindow, &PreferencesWindow::dockAtEdgesChanged, this, [this](bool enabled) {
            m_settings->setDockAtEdges(enabled);
        });
        connect(m_preferencesWindow, &PreferencesWindow::defaultFontFamilyChanged, this,
                [this](const QString &family) {
                    m_settings->setDefaultFontFamily(family);
                    for (NoteWindow *window : m_windows)
                        window->setDefaultFontFamily(family);
                });
        connect(m_preferencesWindow, &PreferencesWindow::visibilityChanged, this,
                &NoteManager::preferencesVisibilityChanged);
        connect(m_preferencesWindow, &PreferencesWindow::memoryEnabledChanged, this,
                [this](bool enabled) {
                    m_settings->setMemoryEnabled(enabled);
                    if (!enabled && m_memoryExtractor)
                        m_memoryExtractor->cancelAll();
                    updateMemoryStatus();
                });
        connect(m_preferencesWindow, &PreferencesWindow::organizeMemoryRequested, this,
                &NoteManager::organizeMemories);
        connect(m_preferencesWindow, &PreferencesWindow::cloudLoginRequested, this,
                [this](const QString &serverUrl, const QString &username,
                       const QString &password) {
                    cloudLogin(serverUrl, username, password, false);
                });
        connect(m_preferencesWindow, &PreferencesWindow::cloudRegisterRequested, this,
                [this](const QString &serverUrl, const QString &username,
                       const QString &password) {
                    cloudLogin(serverUrl, username, password, true);
                });
        connect(m_preferencesWindow, &PreferencesWindow::cloudLogoutRequested, this,
                &NoteManager::cloudLogout);
        connect(m_preferencesWindow, &PreferencesWindow::cloudUploadRequested, this,
                [this] { cloudUpload(false); });
        connect(m_preferencesWindow, &PreferencesWindow::cloudRestoreRequested, this,
                &NoteManager::cloudRestore);
        connect(m_preferencesWindow, &PreferencesWindow::cloudCancelRequested, this, [this] {
            if (m_cloudSync)
                m_cloudSync->cancel();
            setCloudStatus(QStringLiteral("正在取消云端操作…"));
        });
        connect(m_preferencesWindow, &PreferencesWindow::newNoteRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showNewNoteDialog();
        });
        connect(m_preferencesWindow, &PreferencesWindow::showAllRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showAll();
        });
        connect(m_preferencesWindow, &PreferencesWindow::hideAllRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            hideAll();
        });
        connect(m_preferencesWindow, &PreferencesWindow::libraryRequested, this, [this] {
            if (!m_preferencesWindow)
                return;
            m_preferencesWindow->setLibraryNotes(libraryNotes());
            m_preferencesWindow->showLibraryPage();
            m_preferencesWindow->raise();
            m_preferencesWindow->activateWindow();
        });
        connect(m_preferencesWindow, &PreferencesWindow::libraryViewRequested, this,
                [this](const QString &id) { viewLibraryNote(id); });
        connect(m_preferencesWindow, &PreferencesWindow::libraryDeleteRequested, this,
                [this](const QString &id) { confirmDelete(id, m_preferencesWindow); });
        connect(m_preferencesWindow, &PreferencesWindow::recallRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showRecall();
        });
        connect(m_preferencesWindow, &PreferencesWindow::importMarkdownRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showImportMarkdownDialog();
        });
        connect(m_preferencesWindow, &PreferencesWindow::importLibraryFolderRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showImportLibraryFolderDialog();
        });
        connect(m_preferencesWindow, &PreferencesWindow::exportMarkdownRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showExportMarkdownDialog();
        });
        connect(m_preferencesWindow, &PreferencesWindow::quitRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            quit();
        });
        connect(m_preferencesWindow, &PreferencesWindow::checkUpdateRequested, this,
                [this] { checkForUpdates(true); });
        connect(m_preferencesWindow, &PreferencesWindow::downloadUpdateRequested, this,
                &NoteManager::downloadUpdate);
        connect(m_preferencesWindow, &PreferencesWindow::cancelUpdateDownloadRequested, this,
                [this] {
                    if (m_updateService)
                        m_updateService->cancel();
                    setUpdateStatus(QStringLiteral("正在取消下载更新…"));
                });
        connect(m_preferencesWindow, &PreferencesWindow::installUpdateRequested, this,
                &NoteManager::installUpdate);
        connect(m_preferencesWindow, &PreferencesWindow::skipUpdateVersionRequested, this,
                [this] {
                    if (m_availableUpdate.version.isEmpty())
                        return;
                    const QString skipped = m_availableUpdate.version;
                    m_settings->setSkippedUpdateVersion(skipped);
                    m_updateAvailable = false;
                    m_availableUpdate = UpdateInfo();
                    m_updatePackagePath.clear();
                    m_updatePackageSha256.clear();
                    setUpdateStatus(QStringLiteral("已跳过版本 %1；有新版本时会再次提示。")
                                        .arg(skipped));
                    updateUpdateUi();
                });
        connect(m_preferencesWindow, &PreferencesWindow::updateAutoCheckChanged, this,
                [this](bool enabled) {
                    m_settings->setAutoCheckUpdates(enabled);
                });
    }
    m_preferencesWindow->setShortcuts(m_settings->newShortcut(),
                                      m_settings->showAllShortcut(),
                                      m_settings->hideAllShortcut());
    m_preferencesWindow->setDockAtEdges(m_settings->dockAtEdges());
    m_preferencesWindow->setDefaultFontFamily(m_settings->defaultFontFamily());
    m_preferencesWindow->setDataCounts(activeCount(), libraryCount());
    m_preferencesWindow->setLibraryNotes(libraryNotes());
    m_preferencesWindow->setAiShortcuts(m_settings->aiTranslateShortcut(),
                                        m_settings->aiExplainShortcut());
    m_preferencesWindow->setRecallShortcut(m_settings->recallShortcut());
    m_preferencesWindow->setFeatureCenterShortcut(m_settings->featureCenterShortcut());
    m_preferencesWindow->setMemoryEnabled(m_settings->memoryEnabled());
    updateMemoryStatus();

    QString aiError;
    const QList<OpenCodeProvider> providers = m_aiController->availableProviders(&aiError);
    AiSelection aiSelection;
    QString selectionError;
    if (!m_aiController->selection(&aiSelection, &selectionError) && aiError.isEmpty())
        aiError = selectionError;
    if (!providers.isEmpty()) {
        bool selectionChanged = false;
        const OpenCodeProvider *matchingProvider = nullptr;
        for (const OpenCodeProvider &provider : providers) {
            if (provider.id == aiSelection.provider) {
                matchingProvider = &provider;
                break;
            }
        }
        if (!matchingProvider) {
            aiSelection.provider = providers.first().id;
            aiSelection.model = providers.first().models.value(0);
            selectionChanged = true;
        } else if (!matchingProvider->models.contains(aiSelection.model)) {
            aiSelection.provider = matchingProvider->id;
            aiSelection.model = matchingProvider->models.value(0);
            selectionChanged = true;
        }
        if (selectionChanged) {
            QString saveError;
            if (!m_aiController->saveSelection(aiSelection.provider, aiSelection.model,
                                               &saveError)) {
                aiError = saveError;
            }
        }
    }
    QList<OpenCodeProvider> uiProviders = providers;
    for (OpenCodeProvider &provider : uiProviders)
        provider.apiKey.clear();
    m_preferencesWindow->setAiProviders(uiProviders, aiSelection.provider,
                                        aiSelection.model, aiError);
    QString cloudStatus = m_cloudStatusMessage;
    if (cloudStatus.isEmpty()) {
        if (m_cloudSettings.hasToken())
            cloudStatus = QStringLiteral("已登录 %1 @ %2 · 本地记录的云端版本 %3")
                              .arg(m_cloudSettings.username, m_cloudSettings.serverUrl)
                              .arg(m_cloudSettings.lastRevision);
        else if (!m_cloudSettings.serverUrl.isEmpty() || !m_cloudSettings.username.isEmpty())
            cloudStatus = QStringLiteral("未登录，请填写密码登录或注册。");
        else
            cloudStatus = QStringLiteral("登录后可将便签、记忆和图片保存到云端；密码不会保存。");
    }
    m_preferencesWindow->setCloudSessionState(m_cloudSettings.serverUrl,
                                              m_cloudSettings.username,
                                              m_cloudSettings.hasToken(), cloudStatus);
    m_preferencesWindow->setCloudBusy(m_cloudBusy);
    m_preferencesWindow->setUpdateAutoCheck(m_settings->autoCheckUpdates());
    m_preferencesWindow->setUpdateCurrentVersion(QStringLiteral(DNOTE_VERSION));
    if (m_updateStatusMessage.isEmpty())
        m_updateStatusMessage = QStringLiteral("尚未检查更新。");
    updateUpdateUi();
    m_preferencesWindow->show();
    m_preferencesWindow->raise();
    m_preferencesWindow->activateWindow();
    updateMemoryStatus();
}

void NoteManager::setUpdateStatus(const QString &message)
{
    m_updateStatusMessage = message;
    if (m_preferencesWindow)
        m_preferencesWindow->setUpdateStatusMessage(message);
}

void NoteManager::updateUpdateUi()
{
    if (!m_preferencesWindow)
        return;
    bool canInstall = false;
    QString installReason;
    if (m_updateInstaller)
        canInstall = m_updateInstaller->canSelfInstall(&installReason);
    else
        installReason = QStringLiteral("当前平台不支持自动安装更新。");
    m_preferencesWindow->setUpdateStatusMessage(m_updateStatusMessage);
    m_preferencesWindow->setUpdateAvailable(m_updateAvailable, canInstall, installReason);
    m_preferencesWindow->setUpdateInstallReady(
        m_updateAvailable && !m_updatePackagePath.isEmpty()
        && !m_updateDownloading);
    m_preferencesWindow->setUpdateBusy(m_updateChecking, m_updateDownloading,
                                       m_updateInstalling);
    if (!m_updateAvailable) {
        m_preferencesWindow->setUpdateReleaseNotes(QString());
    } else {
        m_preferencesWindow->setUpdateReleaseNotes(m_availableUpdate.releaseNotes);
    }
}

void NoteManager::checkForUpdates(bool manual)
{
    if (!m_updateService || !m_settings)
        return;
    if (m_updateChecking || m_updateDownloading || m_updateInstalling) {
        if (manual)
            setUpdateStatus(QStringLiteral("更新操作正在进行，请稍候。"));
        return;
    }
    m_updateFromAutoCheck = !manual;
    m_updateChecking = true;
    m_updateAvailable = false;
    m_availableUpdate = UpdateInfo();
    m_updatePackagePath.clear();
    m_updatePackageSha256.clear();
    setUpdateStatus(manual ? QStringLiteral("正在检查更新…")
                           : QStringLiteral("正在后台检查更新…"));
    updateUpdateUi();
    m_updateService->checkForUpdates(m_settings->updateServerUrl(),
                                     QStringLiteral(DNOTE_VERSION),
                                     UpdateService::currentPlatform(),
                                     UpdateService::currentArch(),
                                     m_settings->updateChannel());
}

void NoteManager::checkForUpdatesOnStartup()
{
    if (!m_settings || !m_settings->autoCheckUpdates())
        return;
    const QDateTime last = m_settings->lastUpdateCheck();
    if (last.isValid()
        && last.secsTo(QDateTime::currentDateTimeUtc()) < 24 * 60 * 60)
        return;
    checkForUpdates(false);
}

void NoteManager::onUpdateCheckFinished(UpdateCheckResult result, const UpdateInfo &info,
                                        const UpdateError &error)
{
    m_updateChecking = false;
    if (result == UpdateCheckResult::Error) {
        if (m_updateFromAutoCheck) {
            qWarning() << "DNote: automatic update check failed:" << error.code
                       << error.message;
            setUpdateStatus(QStringLiteral("尚未检查更新。"));
        } else {
            setUpdateStatus(QStringLiteral("检查更新失败：%1").arg(error.message));
        }
        updateUpdateUi();
        return;
    }
    m_settings->setLastUpdateCheck(QDateTime::currentDateTimeUtc());
    if (result == UpdateCheckResult::UpdateAvailable) {
        const bool skipped = m_updateFromAutoCheck
            && m_settings->skippedUpdateVersion() == info.version;
        if (skipped) {
            setUpdateStatus(QStringLiteral("已跳过版本 %1；有新版本时会再次提示。")
                                .arg(info.version));
            updateUpdateUi();
            return;
        }
        m_availableUpdate = info;
        m_updateAvailable = true;
        m_updatePackagePath.clear();
        m_updatePackageSha256.clear();
        setUpdateStatus(QStringLiteral("发现新版本 %1").arg(info.version));
        updateUpdateUi();
        return;
    }
    m_availableUpdate = UpdateInfo();
    m_updateAvailable = false;
    m_updatePackagePath.clear();
    m_updatePackageSha256.clear();
    setUpdateStatus(QStringLiteral("当前已是最新版本 %1").arg(QStringLiteral(DNOTE_VERSION)));
    updateUpdateUi();
}

void NoteManager::downloadUpdate()
{
    if (!m_updateService || !m_updateAvailable || m_updateChecking
        || m_updateDownloading || m_updateInstalling) {
        return;
    }
    m_updateDownloading = true;
    m_updatePackagePath.clear();
    m_updatePackageSha256.clear();
    UpdateInfo package = m_availableUpdate;
    bool usesDelta = false;
    if (m_availableUpdate.hasDelta()
        && m_availableUpdate.platform == QLatin1String("windows")
        && VersionComparator::compare(QStringLiteral(DNOTE_VERSION),
                                      m_availableUpdate.deltaFromVersion) == 0) {
        package.downloadUrl = m_availableUpdate.deltaUrl;
        package.packageSize = m_availableUpdate.deltaSize;
        package.sha256 = m_availableUpdate.deltaSha256;
        usesDelta = true;
    }
    m_updatePackageSha256 = package.sha256;
    setUpdateStatus(usesDelta
                        ? QStringLiteral("正在下载增量更新 %1…").arg(m_availableUpdate.version)
                        : QStringLiteral("正在下载更新 %1…").arg(m_availableUpdate.version));
    if (m_preferencesWindow) {
        m_preferencesWindow->setUpdateDownloadProgress(0, package.packageSize);
    }
    updateUpdateUi();
    m_updateService->downloadPackage(package);
}

void NoteManager::onUpdateDownloadFinished(const QString &filePath, const UpdateError &error)
{
    m_updateDownloading = false;
    if (error.isError()) {
        m_updatePackagePath.clear();
        m_updatePackageSha256.clear();
        if (error.code == QLatin1String("cancelled")) {
            setUpdateStatus(QStringLiteral("已取消下载更新。"));
        } else {
            setUpdateStatus(QStringLiteral("下载更新失败：%1").arg(error.message));
        }
        updateUpdateUi();
        return;
    }
    m_updatePackagePath = filePath;
    setUpdateStatus(QStringLiteral("更新包 %1 已下载并校验，可以安装。")
                        .arg(m_availableUpdate.version));
    updateUpdateUi();
}

void NoteManager::installUpdate()
{
    if (!m_updateInstaller || !m_updateAvailable || m_updatePackagePath.isEmpty()
        || m_updateChecking || m_updateDownloading || m_updateInstalling) {
        return;
    }
    QString reason;
    if (!m_updateInstaller->canSelfInstall(&reason)) {
        setUpdateStatus(reason.isEmpty() ? QStringLiteral("当前无法自动安装更新，请手动安装。")
                                         : reason);
        updateUpdateUi();
        return;
    }
    const QString expectedSha = m_updatePackageSha256.isEmpty() ? m_availableUpdate.sha256
                                                                 : m_updatePackageSha256;
    const QString actualSha = UpdatePackageVerifier::sha256OfFile(m_updatePackagePath);
    if (actualSha.compare(expectedSha, Qt::CaseInsensitive) != 0) {
        m_updatePackagePath.clear();
        m_updatePackageSha256.clear();
        setUpdateStatus(QStringLiteral("更新包校验失败，请重新下载。"));
        updateUpdateUi();
        return;
    }
    QString error;
    if (!m_updateInstaller->installOnExit(m_updatePackagePath, m_availableUpdate, &error)) {
        setUpdateStatus(QStringLiteral("启动更新失败：%1").arg(error));
        updateUpdateUi();
        return;
    }
    m_updateInstalling = true;
    setUpdateStatus(QStringLiteral("正在退出并安装更新 %1…").arg(m_availableUpdate.version));
    updateUpdateUi();
    QTimer::singleShot(300, this, [this] { quit(); });
}

void NoteManager::showImportMarkdownDialog()
{
    if (m_cloudRestoreInProgress)
        return;
    if (m_transferDialog) {
        m_transferDialog->raise();
        m_transferDialog->activateWindow();
        return;
    }
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    const QStringList files = QFileDialog::getOpenFileNames(
        nullptr, QStringLiteral("导入 Markdown"), directory,
        QStringLiteral("Markdown 文件 (*.md *.markdown);;所有文件 (*)"));
    if (!files.isEmpty())
        importMarkdownFiles(files);
}

void NoteManager::showImportLibraryFolderDialog()
{
    if (m_cloudRestoreInProgress)
        return;
    if (m_transferDialog) {
        m_transferDialog->raise();
        m_transferDialog->activateWindow();
        return;
    }
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    const QString folder = QFileDialog::getExistingDirectory(
        nullptr, QStringLiteral("导入文件夹到便签库"), directory);
    if (!folder.isEmpty())
        importMarkdownFolderToLibrary(folder);
}

void NoteManager::importMarkdownFolderToLibrary(const QString &directory)
{
    if (m_cloudRestoreInProgress)
        return;
    if (directory.isEmpty())
        return;
    if (m_transferDialog) {
        m_transferDialog->raise();
        m_transferDialog->activateWindow();
        return;
    }
    const QDir root(directory);
    if (!root.exists()) {
        QMessageBox::warning(nullptr, QStringLiteral("导入失败"),
                             QStringLiteral("文件夹不存在：%1").arg(directory));
        return;
    }
    QList<TransferJob> jobs;
    QDirIterator iterator(directory, QDir::Files | QDir::Readable,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QFileInfo info(path);
        const QString suffix = info.suffix().toLower();
        if (suffix != QLatin1String("md") && suffix != QLatin1String("markdown"))
            continue;
        const QString relative = QDir::fromNativeSeparators(root.relativeFilePath(path));
        TransferJob job;
        job.sourcePath = info.absoluteFilePath();
        job.displayName = relative;
        job.location = normalizeNoteLocation(QFileInfo(relative).path());
        jobs.append(job);
    }
    if (jobs.isEmpty()) {
        QMessageBox::information(nullptr, QStringLiteral("便签库"),
                                 QStringLiteral("文件夹中没有找到 Markdown 文件。"));
        return;
    }
    std::sort(jobs.begin(), jobs.end(), [](const TransferJob &left, const TransferJob &right) {
        return left.displayName < right.displayName;
    });
    beginTransfer(TransferDirection::ImportLibrary, jobs);
}

void NoteManager::showExportMarkdownDialog()
{
    if (m_transferDialog) {
        m_transferDialog->raise();
        m_transferDialog->activateWindow();
        return;
    }
    if (m_notes.isEmpty()) {
        QMessageBox::information(nullptr, QStringLiteral("导出便签"),
                                 QStringLiteral("当前没有可导出的便签。"));
        return;
    }
    QList<Note> selectable = m_notes;
    std::sort(selectable.begin(), selectable.end(), [](const Note &left, const Note &right) {
        if (left.updatedAt != right.updatedAt)
            return left.updatedAt > right.updatedAt;
        return left.id < right.id;
    });
    ExportSelectionDialog selection(selectable);
    if (selection.exec() != QDialog::Accepted)
        return;
    const QStringList noteIds = selection.selectedNoteIds();
    if (noteIds.isEmpty())
        return;
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    const QString outputDir = QFileDialog::getExistingDirectory(
        nullptr, QStringLiteral("选择 Markdown 导出目录"), directory);
    if (outputDir.isEmpty())
        return;
    exportNotesToDirectory(noteIds, outputDir);
}

void NoteManager::importMarkdownFiles(const QStringList &filePaths)
{
    if (m_cloudRestoreInProgress)
        return;
    if (filePaths.isEmpty())
        return;
    if (m_transferDialog) {
        m_transferDialog->raise();
        m_transferDialog->activateWindow();
        return;
    }
    QList<TransferJob> jobs;
    for (const QString &path : filePaths) {
        TransferJob job;
        job.sourcePath = path;
        job.displayName = QFileInfo(path).fileName();
        if (job.displayName.isEmpty())
            job.displayName = path;
        jobs.append(job);
    }
    beginTransfer(TransferDirection::Import, jobs);
}

void NoteManager::exportNotesToDirectory(const QStringList &noteIds, const QString &directory)
{
    if (noteIds.isEmpty() || directory.isEmpty())
        return;
    if (m_transferDialog) {
        m_transferDialog->raise();
        m_transferDialog->activateWindow();
        return;
    }
    if (!QDir().mkpath(directory)) {
        QMessageBox::warning(nullptr, QStringLiteral("导出失败"),
                             QStringLiteral("无法创建导出目录：%1").arg(directory));
        return;
    }
    QSet<QString> usedNames;
    QList<TransferJob> jobs;
    for (const QString &id : noteIds) {
        const Note *note = findNote(id);
        if (!note)
            continue;
        TransferJob job;
        job.note = *note;
        job.targetPath = MarkdownTransfer::exportTargetPath(*note, directory, &usedNames);
        job.displayName = QFileInfo(job.targetPath).fileName();
        jobs.append(job);
    }
    if (jobs.isEmpty())
        return;
    m_transferOutputDir = directory;
    beginTransfer(TransferDirection::Export, jobs);
}

void NoteManager::beginTransfer(TransferDirection direction, const QList<TransferJob> &jobs)
{
    if (m_cloudRestoreInProgress)
        return;
    if (jobs.isEmpty())
        return;
    if (m_transferDialog) {
        if (m_transferTimer)
            m_transferTimer->stop();
        closeTransferDialog();
    }
    if (!m_transferTimer) {
        m_transferTimer = new QTimer(this);
        m_transferTimer->setSingleShot(true);
        connect(m_transferTimer, &QTimer::timeout, this, &NoteManager::onTransferTimer);
    }
    m_transferDirection = direction;
    m_transferJobs = jobs;
    m_transferNext = 0;
    m_transferPendingRow = -1;
    m_transferRunning = true;
    m_transferCancelled = false;
    m_lastImportIds.clear();

    QStringList names;
    for (const TransferJob &job : jobs)
        names.append(job.displayName);
    auto *dialog = new TransferProgressDialog(
        direction == TransferDirection::Export
            ? TransferProgressDialog::Kind::Export
            : TransferProgressDialog::Kind::Import,
        names);
    m_transferDialog = dialog;
    connect(dialog, &TransferProgressDialog::closeRequested, this, [this, dialog] {
        if (m_transferDialog != dialog)
            return;
        cancelTransfer();
    });
    connect(dialog, &TransferProgressDialog::viewRequested, this, [this, dialog] {
        if (m_transferDialog != dialog)
            return;
        openTransferResult();
        if (m_transferTimer)
            m_transferTimer->stop();
        m_transferRunning = false;
        m_transferPendingRow = -1;
        closeTransferDialog();
    });
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    m_transferTimer->start(0);
}

void NoteManager::onTransferTimer()
{
    if (m_transferCancelled || !m_transferDialog || !m_transferRunning)
        return;
    if (m_transferPendingRow >= 0) {
        runTransferJob(m_transferPendingRow);
        return;
    }
    if (m_transferNext >= m_transferJobs.size()) {
        finishTransfer();
        return;
    }
    const int row = m_transferNext;
    m_transferPendingRow = row;
    m_transferDialog->setStatus(row, TransferProgressDialog::Status::Processing);
    m_transferTimer->start(0);
}

void NoteManager::runTransferJob(int index)
{
    m_transferPendingRow = -1;
    if (m_cloudRestoreInProgress) {
        m_transferCancelled = true;
        return;
    }
    if (index < 0 || index >= m_transferJobs.size())
        return;
    const TransferJob &job = m_transferJobs.at(index);
    bool succeeded = false;
    QString error;
    if (m_transferDirection == TransferDirection::Import
        || m_transferDirection == TransferDirection::ImportLibrary) {
        const bool toLibrary = m_transferDirection == TransferDirection::ImportLibrary;
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        Note note;
        if (MarkdownTransfer::importFile(job.sourcePath, noteId, m_store, &note, &error,
                                         toLibrary)) {
            note.id = noteId;
            note.color = NoteColor::Yellow;
            note.pinned = true;
            note.hidden = false;
            note.inLibrary = toLibrary;
            note.location = toLibrary ? normalizeNoteLocation(job.location) : QString();
            note.dockEdge = DockEdge::None;
            note.dockScreen.clear();
            note.createdAt = QDateTime::currentDateTime();
            note.updatedAt = note.createdAt;
            note.geometry = nextGeometry();
            QString saveError;
            if (m_store->save(note, &saveError)) {
                succeeded = true;
                m_notes.append(note);
                if (!toLibrary) {
                    m_lastImportIds.append(note.id);
                    createWindow(m_notes.last());
                }
            } else {
                error = saveError.isEmpty() ? QStringLiteral("保存便签失败") : saveError;
                QString cleanupError;
                m_store->remove(note, &cleanupError);
            }
        }
    } else {
        succeeded = MarkdownTransfer::exportNote(job.note, job.targetPath, &error);
    }
    if (m_transferDialog) {
        m_transferDialog->setStatus(index,
                                   succeeded ? TransferProgressDialog::Status::Success
                                             : TransferProgressDialog::Status::Failed,
                                   error);
    }
    m_transferNext = index + 1;
    if (m_transferTimer)
        m_transferTimer->start(0);
}

void NoteManager::finishTransfer()
{
    m_transferRunning = false;
    m_transferPendingRow = -1;
    if (m_transferDialog)
        m_transferDialog->finish();
    if (m_transferDirection != TransferDirection::Export) {
        updateCounts();
        updateReminders();
    }
    if (m_transferDirection != TransferDirection::Export && m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

void NoteManager::closeTransferDialog()
{
    if (!m_transferDialog)
        return;
    TransferProgressDialog *dialog = m_transferDialog;
    m_transferDialog = nullptr;
    dialog->hide();
    dialog->deleteLater();
}

void NoteManager::openTransferResult()
{
    if (m_transferDirection == TransferDirection::ImportLibrary) {
        showLibrary();
    } else if (m_transferDirection == TransferDirection::Import) {
        for (const QString &id : m_lastImportIds) {
            Note *note = findNote(id);
            if (!note)
                continue;
            NoteWindow *window = m_windows.value(id);
            if (!window)
                window = createWindow(*note);
            if (!window)
                continue;
            window->show();
            window->raise();
            window->activateWindow();
        }
    } else if (!m_transferOutputDir.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_transferOutputDir));
    }
}

void NoteManager::cancelTransfer()
{
    m_transferCancelled = true;
    m_transferRunning = false;
    m_transferPendingRow = -1;
    if (m_transferTimer)
        m_transferTimer->stop();
    m_transferJobs.clear();
    closeTransferDialog();
    if (m_transferDirection != TransferDirection::Export) {
        updateCounts();
        updateReminders();
    }
    if (m_transferDirection != TransferDirection::Export && m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

bool NoteManager::saveNote(Note &note)
{
    if (m_cloudRestoreInProgress)
        return false;
    QString error;
    if (!m_store->save(note, &error)) {
        qWarning() << "DNote: save failed:" << error;
        return false;
    }
    return true;
}

void NoteManager::reconcileAttachments(Note &note)
{
    const QString directory = m_store->attachmentDir(note.id);
    if (directory.isEmpty())
        return;

    // Never delete files while the document that references them is not safely
    // on disk: a failed save must keep every attachment intact.
    if (!saveNote(note))
        return;

    // The document is the source of truth: an attachment survives only while
    // the saved HTML still points at it. Deleting earlier would break undo and
    // a second reference to the same file.
    const QStringList referenced = NoteStore::referencedImages(note.contentHtml);
    const QDir dir(directory);
    const QStringList files = dir.entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &file : files) {
        const QString path = dir.filePath(file);
        if (referenced.contains(path))
            continue;
        QString error;
        // The store refuses paths outside this note's attachment directory.
        if (!m_store->removeAttachment(note.id, path, &error))
            qWarning() << "DNote: attachment cleanup failed:" << error;
    }

    QStringList kept;
    for (const QString &path : note.attachments) {
        if (referenced.contains(path) && QFile::exists(path))
            kept.append(path);
    }
    if (kept == note.attachments)
        return;
    note.attachments = kept;
    saveNote(note);
}

QString NoteManager::screenNameFor(const Note &note) const
{
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->name() == note.dockScreen)
            return screen->name();
    }
    QScreen *screen = QGuiApplication::screenAt(note.geometry.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    return screen ? screen->name() : QString();
}

void NoteManager::rebuildDockRails()
{
    struct Build {
        DockEdge edge = DockEdge::None;
        QScreen *screen = nullptr;
        QList<DockTab> tabs;
    };
    QHash<QString, Build> builds;
    for (const Note &note : m_notes) {
        if (note.hidden || note.dockEdge == DockEdge::None)
            continue;
        QScreen *screen = nullptr;
        for (QScreen *candidate : QGuiApplication::screens()) {
            if (candidate->name() == screenNameFor(note)) {
                screen = candidate;
                break;
            }
        }
        if (!screen)
            continue;
        const QString key = screen->name() + QLatin1Char('|') + dockEdgeToKey(note.dockEdge);
        Build &build = builds[key];
        if (!build.screen) {
            build.screen = screen;
            build.edge = note.dockEdge;
        }
        DockTab tab;
        tab.id = note.id;
        tab.title = note.displayTitle();
        QString preview = note.plainText.simplified();
        if (preview.size() > 500)
            preview = preview.left(500);
        tab.preview = preview;
        const Theme::NotePalette palette = Theme::notePalette(note.color, note.customColor);
        tab.paper = palette.paper;
        tab.ink = palette.ink;
        build.tabs.append(tab);
    }

    for (auto it = m_dockRails.begin(); it != m_dockRails.end();) {
        if (!builds.contains(it.key())) {
            it.value()->hide();
            it.value()->deleteLater();
            it = m_dockRails.erase(it);
        } else {
            ++it;
        }
    }

    for (auto it = builds.cbegin(); it != builds.cend(); ++it) {
        DockRail *rail = m_dockRails.value(it.key());
        if (!rail) {
            rail = new DockRail(it.value().edge, it.value().screen->name());
            m_dockRails.insert(it.key(), rail);
            connect(rail, &DockRail::expandRequested, this, &NoteManager::expandDockedNote);
            connect(rail, &DockRail::storeRequested, this, &NoteManager::storeNote);
            connect(rail, &DockRail::deleteRequested, this, [this, rail](const QString &id) {
                confirmDelete(id, rail);
            });
            const DockEdge fromEdge = it.value().edge;
            const QString fromScreen = it.value().screen->name();
            connect(rail, &DockRail::moveRequested, this,
                    [this, fromEdge, fromScreen](DockEdge toEdge, const QString &toScreen) {
                        moveDockRail(fromEdge, fromScreen, toEdge, toScreen);
                    });
        }
        rail->setTabs(it.value().tabs);
        rail->setGeometry(DockRail::railGeometry(it.value().screen->availableGeometry(),
                                                 it.value().edge, it.value().tabs.size()));
        rail->show();
        rail->raise();
    }
}

bool NoteManager::dockNote(const QString &id, DockEdge edge, const QString &screenName)
{
    if (m_cloudRestoreInProgress)
        return false;
    if (edge == DockEdge::None)
        return false;
    Note *note = findNote(id);
    if (!note || note->hidden || note->dockEdge != DockEdge::None)
        return false;
    // Keep a single capsule rail: when one already exists, collapse into it
    // regardless of the edge computed from the note position.
    DockEdge targetEdge = edge;
    QString targetScreen = screenName;
    DockRail *anyRail = nullptr;
    DockRail *sameScreenRail = nullptr;
    for (DockRail *rail : m_dockRails) {
        if (!rail)
            continue;
        if (!anyRail)
            anyRail = rail;
        if (rail->screenName() != screenName)
            continue;
        if (!sameScreenRail || rail->edge() == edge)
            sameScreenRail = rail;
        if (rail->edge() == edge)
            break;
    }
    DockRail *existingRail = sameScreenRail ? sameScreenRail : anyRail;
    if (existingRail) {
        targetEdge = existingRail->edge();
        targetScreen = existingRail->screenName();
    }
    NoteWindow *window = m_windows.value(id);
    if (window)
        applyNoteSnapshot(*note, window->snapshot());
    note->dockEdge = targetEdge;
    note->dockScreen = targetScreen;
    note->hidden = false;
    if (window)
        closeWindow(id, false);
    if (m_preferencesWindow)
        m_preferencesWindow->updateLibraryNote(*note);
    rebuildDockRails();
    return true;
}

void NoteManager::expandDockedNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    note->dockEdge = DockEdge::None;
    note->dockScreen.clear();
    note->hidden = false;
    saveNote(*note);
    rebuildDockRails();
    NoteWindow *window = createWindow(*note);
    window->show();
    window->raise();
    window->activateWindow();
}

void NoteManager::onDragFinished(const QString &id, const QPoint &globalPosition)
{
    if (!m_settings->dockAtEdges())
        return;
    QScreen *screen = QGuiApplication::screenAt(globalPosition);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    QRect visual;
    if (NoteWindow *window = m_windows.value(id)) {
        visual = window->geometry().adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                             -Theme::ShadowMargin, -Theme::ShadowMargin);
    }
    const DockEdge edge = DockRail::edgeAt(visual, globalPosition, screen->availableGeometry());
    if (edge != DockEdge::None)
        dockNote(id, edge, screen->name());
}

void NoteManager::moveDockRail(DockEdge fromEdge, const QString &fromScreen,
                               DockEdge toEdge, const QString &toScreen)
{
    if (toEdge == DockEdge::None)
        return;
    bool changed = false;
    for (Note &note : m_notes) {
        if (note.hidden || note.dockEdge != fromEdge)
            continue;
        if (screenNameFor(note) != fromScreen)
            continue;
        note.dockEdge = toEdge;
        note.dockScreen = toScreen;
        saveNote(note);
        changed = true;
    }
    if (changed)
        rebuildDockRails();
}

void NoteManager::updateCounts()
{
    const int active = activeCount();
    const int library = libraryCount();
    if (m_preferencesWindow) {
        m_preferencesWindow->setDataCounts(active, library);
        if (m_preferencesWindow->isVisible())
            updateMemoryStatus();
    }
    emit dataCountsChanged(active, library);
}

void NoteManager::updateReminders()
{
    if (m_reminderScheduler)
        m_reminderScheduler->setNotes(m_notes);
}

void NoteManager::onReminderDue(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note || note->inLibrary || note->reminderFired)
        return;
    note->hidden = false;
    note->reminderFired = true;
    if (note->dockEdge != DockEdge::None) {
        note->dockEdge = DockEdge::None;
        note->dockScreen.clear();
        rebuildDockRails();
    }
    NoteWindow *window = createWindow(*note);
    window->setReminder(note->reminderAt, true);
    window->show();
    window->raise();
    window->activateWindow();
    saveNote(*note);
    updateCounts();
    updateReminders();
    Platform::Notification::send(QStringLiteral("DNote 提醒"), note->displayTitle());
}

void NoteManager::quit()
{
    if (m_quitting)
        return;
    m_quitting = true;
    for (NoteWindow *window : m_windows) {
        window->setAllowClose(true);
        window->flushSave();
        window->close();
    }
    m_windows.clear();
    for (DockRail *rail : m_dockRails) {
        rail->hide();
        rail->deleteLater();
    }
    m_dockRails.clear();
    // Every window is closed, so no undo stack can restore a deleted image.
    for (Note &note : m_notes)
        reconcileAttachments(note);
    if (m_memoryExtractor)
        m_memoryExtractor->cancelAll();
    qApp->quit();
}

void NoteManager::startMemoryExtractionOnStartup()
{
    if (!m_settings->memoryEnabled() || !m_memoryExtractor || !m_memoryStore)
        return;
    if (m_memoryStore->pendingNotes(m_notes).isEmpty())
        return;
    m_memoryExtractor->extractNotes(m_notes);
    updateMemoryStatus();
}

void NoteManager::organizeMemories()
{
    if (!m_settings->memoryEnabled() || !m_memoryExtractor)
        return;
    for (NoteWindow *window : m_windows)
        window->flushSave();
    m_memoryExtractor->extractNotes(m_notes);
    updateMemoryStatus();
}

void NoteManager::updateMemoryStatus()
{
    if (!m_preferencesWindow || !m_memoryStore)
        return;
    if (!m_preferencesWindow->isVisible())
        return;
    const MemoryStats stats = m_memoryStore->stats(m_notes);
    const bool organizing = m_memoryExtractor && m_memoryExtractor->isActive();
    m_preferencesWindow->setMemoryStatus(stats.extractedNotes, stats.pendingNotes,
                                         stats.lastError, organizing);
}

void NoteManager::setCloudStatus(const QString &message)
{
    m_cloudStatusMessage = message;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudStatusMessage(message);
}

void NoteManager::updateCloudUi(const QString &message)
{
    if (message.isEmpty())
        return;
    m_cloudStatusMessage = message;
    if (!m_preferencesWindow)
        return;
    m_preferencesWindow->setCloudBusy(m_cloudBusy);
    m_preferencesWindow->setCloudSessionState(m_cloudSettings.serverUrl,
                                              m_cloudSettings.username,
                                              m_cloudSettings.hasToken(), message);
}

void NoteManager::saveCloudSettings()
{
    if (!m_cloudState)
        return;
    QString error;
    if (!m_cloudState->save(m_cloudSettings, &error))
        qWarning() << "DNote: cloud settings save failed:" << error;
}

void NoteManager::cloudLogin(const QString &serverUrl, const QString &username,
                             const QString &password, bool registerAccount)
{
    if (m_cloudBusy || !m_cloudSync)
        return;
    if (serverUrl.trimmed().isEmpty() || username.trimmed().isEmpty() || password.isEmpty()) {
        setCloudStatus(QStringLiteral("请填写服务器地址、账号和密码。"));
        return;
    }
    m_cloudBusy = true;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    setCloudStatus(registerAccount ? QStringLiteral("正在注册并登录…")
                                   : QStringLiteral("正在登录…"));
    if (registerAccount)
        m_cloudSync->registerAccount(serverUrl, username, password);
    else
        m_cloudSync->login(serverUrl, username, password);
}

void NoteManager::onCloudAuthFinished(const QString &action, bool ok,
                                      const CloudAuthSession &session,
                                      const CloudError &error)
{
    Q_UNUSED(action);
    m_cloudBusy = false;
    if (m_preferencesWindow) {
        m_preferencesWindow->setCloudBusy(false);
        m_preferencesWindow->clearCloudPassword();
    }
    if (!ok) {
        setCloudStatus(QStringLiteral("登录失败：%1").arg(error.message));
        return;
    }
    const bool sameAccount = m_cloudSettings.serverUrl == session.serverUrl
        && m_cloudSettings.username == session.username;
    const qint64 previousRevision = sameAccount ? m_cloudSettings.lastRevision : 0;
    m_cloudSettings.serverUrl = session.serverUrl;
    m_cloudSettings.username = session.username;
    m_cloudSettings.token = session.token;
    m_cloudSettings.expiresAt = session.expiresAt;
    m_cloudSettings.userId = session.userId;
    m_cloudSettings.lastRevision = previousRevision;
    saveCloudSettings();
    updateCloudUi(QStringLiteral("已登录 %1 @ %2 · 本地记录的云端版本 %3")
                      .arg(m_cloudSettings.username, m_cloudSettings.serverUrl)
                      .arg(m_cloudSettings.lastRevision));
}

void NoteManager::cloudLogout()
{
    if (m_cloudBusy || !m_cloudSync)
        return;
    if (!m_cloudSettings.hasToken()) {
        setCloudStatus(QStringLiteral("当前未登录云端账号。"));
        return;
    }
    m_cloudBusy = true;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    setCloudStatus(QStringLiteral("正在退出登录…"));
    m_cloudSync->logout(m_cloudSettings.serverUrl, m_cloudSettings.token);
}

void NoteManager::onCloudLogoutFinished(bool ok, const CloudError &error)
{
    m_cloudBusy = false;
    if (m_preferencesWindow) {
        m_preferencesWindow->setCloudBusy(false);
        m_preferencesWindow->clearCloudPassword();
    }
    if (!ok && error.code != QLatin1String("unauthorized")) {
        setCloudStatus(QStringLiteral("退出登录失败：%1").arg(error.message));
        return;
    }
    m_cloudSettings.clearSession();
    saveCloudSettings();
    updateCloudUi(QStringLiteral("已退出登录。"));
}

void NoteManager::cloudUpload(bool overwrite)
{
    if (m_cloudBusy || !m_cloudSync)
        return;
    if (!m_cloudSettings.hasToken()) {
        setCloudStatus(QStringLiteral("请先登录云端账号。"));
        return;
    }
    for (NoteWindow *window : m_windows) {
        if (window)
            window->flushSave();
    }
    m_cloudBusy = true;
    m_cloudLastUploadOverwrite = overwrite;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    setCloudStatus(overwrite ? QStringLiteral("正在覆盖上传云端快照…")
                             : QStringLiteral("正在上传云端快照…"));
    m_cloudSync->uploadSnapshot(m_cloudSettings.serverUrl, m_cloudSettings.token,
                                m_store->rootPath(), m_cloudSettings.lastRevision, overwrite);
}

void NoteManager::onCloudUploadFinished(bool ok, const CloudUploadResult &result,
                                        const CloudError &error)
{
    m_cloudBusy = false;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(false);
    if (ok) {
        m_cloudSettings.lastRevision = result.revision;
        saveCloudSettings();
        updateCloudUi(QStringLiteral("上传完成：云端版本 %1（便签 %2，记忆 %3，附件 %4）")
                          .arg(result.revision)
                          .arg(result.notes)
                          .arg(result.memories)
                          .arg(result.attachments));
        return;
    }
    if (error.code == QLatin1String("revision_conflict") && !m_cloudLastUploadOverwrite) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            m_preferencesWindow, QStringLiteral("云端版本冲突"),
            QStringLiteral("云端已有更新版本（版本 %1）。继续上传会用本地快照覆盖云端，确定继续吗？")
                .arg(error.currentRevision),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes) {
            cloudUpload(true);
            return;
        }
        setCloudStatus(QStringLiteral("已取消覆盖，云端版本保持为 %1。")
                           .arg(error.currentRevision));
        return;
    }
    setCloudStatus(QStringLiteral("上传失败：%1").arg(error.message));
}

void NoteManager::cloudRestore()
{
    if (m_cloudBusy || !m_cloudSync)
        return;
    if (!m_cloudSettings.hasToken()) {
        setCloudStatus(QStringLiteral("请先登录云端账号。"));
        return;
    }
    const QMessageBox::StandardButton answer = QMessageBox::question(
        m_preferencesWindow, QStringLiteral("从云端恢复"),
        QStringLiteral("从云端恢复会用云端快照替换本地便签、整理好的记忆和图片附件；"
                       "当前本机数据会先备份到 backup/cloud-restore-*。确定继续吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    for (NoteWindow *window : m_windows) {
        if (window)
            window->flushSave();
    }
    if (m_transferRunning || m_transferDialog)
        cancelTransfer();
    m_cloudRestoreInProgress = true;
    if (m_memoryExtractor)
        m_memoryExtractor->cancelAll();
    if (m_memoryRecall)
        m_memoryRecall->cancel();
    const QStringList openIds = m_windows.keys();
    for (const QString &id : openIds)
        closeWindow(id, false);
    for (DockRail *rail : m_dockRails) {
        if (!rail)
            continue;
        rail->hide();
        rail->deleteLater();
    }
    m_dockRails.clear();
    m_cloudBusy = true;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    setCloudStatus(QStringLiteral("正在从云端恢复…"));
    m_cloudSync->restoreSnapshot(m_cloudSettings.serverUrl, m_cloudSettings.token,
                                 m_store->rootPath());
}

void NoteManager::onCloudRestoreFinished(bool ok, const CloudRestoreResult &result,
                                         const CloudError &error)
{
    m_cloudBusy = false;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(false);
    m_cloudRestoreInProgress = false;
    if (!ok) {
        reloadAfterCloudRestore();
        setCloudStatus(QStringLiteral("恢复失败：%1").arg(error.message));
        return;
    }
    m_cloudSettings.lastRevision = result.revision;
    saveCloudSettings();
    reloadAfterCloudRestore();
    updateCloudUi(QStringLiteral("恢复完成：云端版本 %1（便签 %2，记忆 %3，附件 %4）；本地备份：%5")
                      .arg(result.revision)
                      .arg(result.notes)
                      .arg(result.memories)
                      .arg(result.attachments)
                      .arg(result.backupPath));
    if (m_toast)
        m_toast->showMessage(QStringLiteral("已从云端恢复"));
}

void NoteManager::reloadAfterCloudRestore()
{
    m_lastStoredId.clear();
    const QStringList openIds = m_windows.keys();
    for (const QString &id : openIds)
        closeWindow(id, false);
    for (DockRail *rail : m_dockRails) {
        if (!rail)
            continue;
        rail->hide();
        rail->deleteLater();
    }
    m_dockRails.clear();

    QString loadError;
    m_notes = m_store->loadAll(&loadError);
    if (!loadError.isEmpty())
        qWarning() << "DNote: restored notes load warning:" << loadError;
    for (Note &note : m_notes) {
        if (!note.inLibrary && !note.hidden && note.dockEdge == DockEdge::None)
            createWindow(note);
    }
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
    updateMemoryStatus();
}

void NoteManager::handleCommand(const QString &command)
{
    if (command == QLatin1String("new"))
        showNewNoteDialog();
    else if (command == QLatin1String("show-all"))
        showAll();
    else if (command == QLatin1String("hide-all"))
        hideAll();
    else if (command == QLatin1String("toggle"))
        toggleNotes();
    else if (command == QLatin1String("library") || command == QLatin1String("archive"))
        showLibrary();
    else if (command.startsWith(QLatin1String("import-library:")))
        importMarkdownFolderToLibrary(command.mid(QStringLiteral("import-library:").size()));
    else if (command == QLatin1String("preferences"))
        showPreferences();
    else if (command == QLatin1String("recall"))
        showRecall();
    else if (command == QLatin1String("quit"))
        quit();
}
