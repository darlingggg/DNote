#include "AppController.h"

#include "DNoteVersion.h"
#include "NoteManager.h"
#include "NoteStore.h"
#include "Settings.h"
#include "TrayController.h"
#include "platform/X11Hotkey.h"

#include <QApplication>
#include <QDebug>
#include <QMessageBox>

AppController::AppController(QObject *parent)
    : QObject(parent)
{
}

AppController::~AppController()
{
    if (m_hotkey) {
        m_hotkey->stop();
        m_hotkey->wait();
    }
}

void AppController::start()
{
    QApplication::setQuitOnLastWindowClosed(false);
    m_store = new NoteStore;
    m_settings = new Settings;
    m_manager = new NoteManager(m_store, m_settings, this);
    connect(m_manager, &NoteManager::shortcutsChanged, this,
            [this](const QKeySequence &, const QKeySequence &, const QKeySequence &) {
                if (!m_preferencesVisible)
                    restartHotkeys();
            });
    connect(m_manager, &NoteManager::recallShortcutChanged, this,
            [this](const QKeySequence &) {
                if (!m_preferencesVisible)
                    restartHotkeys();
            });
    connect(m_manager, &NoteManager::preferencesVisibilityChanged, this, [this](bool visible) {
        m_preferencesVisible = visible;
        if (!m_hotkey)
            return;
        if (visible) {
            m_hotkey->stop();
            m_hotkey->wait();
        } else {
            restartHotkeys();
        }
    });
    m_manager->load();

    m_tray = new TrayController(this);
    connect(m_tray, &TrayController::preferencesRequested, m_manager, &NoteManager::showPreferences);
    connect(m_tray, &TrayController::recallRequested, m_manager, &NoteManager::showRecall);
    connect(m_tray, &TrayController::newNoteRequested, m_manager, [this] { m_manager->showNewNoteDialog(); });
    connect(m_tray, &TrayController::showAllRequested, m_manager, &NoteManager::showAll);
    connect(m_tray, &TrayController::hideAllRequested, m_manager, &NoteManager::hideAll);
    connect(m_tray, &TrayController::libraryRequested, m_manager, &NoteManager::showLibrary);
    connect(m_tray, &TrayController::importMarkdownRequested, m_manager,
            &NoteManager::showImportMarkdownDialog);
    connect(m_tray, &TrayController::importLibraryFolderRequested, m_manager,
            &NoteManager::showImportLibraryFolderDialog);
    connect(m_tray, &TrayController::exportMarkdownRequested, m_manager,
            &NoteManager::showExportMarkdownDialog);
    connect(m_tray, &TrayController::aboutRequested, this, &AppController::showAbout);
    connect(m_tray, &TrayController::quitRequested, m_manager, &NoteManager::quit);
    if (!m_tray->start())
        qWarning() << "DNote: tray unavailable; app still running";

    m_hotkey = new X11Hotkey(this);
    connect(m_hotkey, &X11Hotkey::triggered, this, &AppController::handleCommand);
    restartHotkeys();
    m_manager->startMemoryExtractionOnStartup();
}

void AppController::restartHotkeys()
{
    if (!m_hotkey || !m_settings)
        return;
    m_hotkey->stop();
    m_hotkey->wait();
    QMap<QString, QKeySequence> bindings;
    bindings.insert(QStringLiteral("new"), m_settings->newShortcut());
    bindings.insert(QStringLiteral("show-all"), m_settings->showAllShortcut());
    bindings.insert(QStringLiteral("hide-all"), m_settings->hideAllShortcut());
    bindings.insert(QStringLiteral("recall"), m_settings->recallShortcut());
    m_hotkey->setBindings(bindings);
    m_hotkey->prepareStart();
    m_hotkey->start();
}

void AppController::handleCommand(const QString &command)
{
    if (!m_manager)
        return;
    if (command == QLatin1String("about"))
        showAbout();
    else
        m_manager->handleCommand(command);
}

void AppController::showAbout()
{
    QMessageBox::about(nullptr, QStringLiteral("关于 DNote"),
                       QStringLiteral("<h3>DNote %1</h3>"
                                      "<p>DSticky 的 Linux 复刻。</p>"
                                      "<p>Qt 6 Widgets · X11 · 数据全部保存在本机。</p>")
                           .arg(QStringLiteral(DNOTE_VERSION)));
}
