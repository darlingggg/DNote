#include "platform/windows/Win32GlobalHotkey.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMetaObject>
#include <QStringList>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

constexpr int BaseHotkeyId = 0x1000;

UINT modifiersToWin32(Qt::KeyboardModifiers modifiers)
{
    UINT result = 0;
    if (modifiers.testFlag(Qt::ShiftModifier))
        result |= MOD_SHIFT;
    if (modifiers.testFlag(Qt::ControlModifier))
        result |= MOD_CONTROL;
    if (modifiers.testFlag(Qt::AltModifier))
        result |= MOD_ALT;
    if (modifiers.testFlag(Qt::MetaModifier))
        result |= MOD_WIN;
    return result;
}

UINT keyToVirtualKey(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return static_cast<UINT>('A' + (key - Qt::Key_A));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return static_cast<UINT>('0' + (key - Qt::Key_0));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        return static_cast<UINT>(VK_F1 + (key - Qt::Key_F1));
    switch (key) {
    case Qt::Key_Space: return VK_SPACE;
    case Qt::Key_Return:
    case Qt::Key_Enter: return VK_RETURN;
    case Qt::Key_Tab: return VK_TAB;
    case Qt::Key_Escape: return VK_ESCAPE;
    case Qt::Key_Backspace: return VK_BACK;
    case Qt::Key_Delete: return VK_DELETE;
    case Qt::Key_Insert: return VK_INSERT;
    case Qt::Key_Home: return VK_HOME;
    case Qt::Key_End: return VK_END;
    case Qt::Key_PageUp: return VK_PRIOR;
    case Qt::Key_PageDown: return VK_NEXT;
    case Qt::Key_Left: return VK_LEFT;
    case Qt::Key_Right: return VK_RIGHT;
    case Qt::Key_Up: return VK_UP;
    case Qt::Key_Down: return VK_DOWN;
    case Qt::Key_Slash: return VK_OEM_2;
    case Qt::Key_Backslash: return VK_OEM_5;
    case Qt::Key_Plus: return VK_OEM_PLUS;
    case Qt::Key_Minus: return VK_OEM_MINUS;
    case Qt::Key_Equal: return VK_OEM_PLUS;
    case Qt::Key_Comma: return VK_OEM_COMMA;
    case Qt::Key_Period: return VK_OEM_PERIOD;
    case Qt::Key_Semicolon: return VK_OEM_1;
    case Qt::Key_Apostrophe: return VK_OEM_7;
    case Qt::Key_BracketLeft: return VK_OEM_4;
    case Qt::Key_BracketRight: return VK_OEM_6;
    case Qt::Key_QuoteLeft: return VK_OEM_3;
    default: return 0;
    }
}

} // namespace

Win32GlobalHotkey::Win32GlobalHotkey(QObject *parent)
    : GlobalHotkey(parent)
{
}

Win32GlobalHotkey::~Win32GlobalHotkey()
{
    stop();
}

bool Win32GlobalHotkey::start(const QMap<QString, QKeySequence> &bindings)
{
    stop();
    m_lastError.clear();
    QStringList failures;
    int slot = 0;
    for (auto it = bindings.cbegin(); it != bindings.cend(); ++it) {
        if (it.value().isEmpty())
            continue;
        const QKeyCombination combination = it.value()[0];
        const UINT vk = keyToVirtualKey(combination.key());
        if (vk == 0) {
            failures.append(QStringLiteral("%1: unsupported key %2")
                                .arg(it.key(), it.value().toString(QKeySequence::NativeText)));
            continue;
        }
        const UINT mods = modifiersToWin32(combination.keyboardModifiers());
        const int id = BaseHotkeyId + slot++;
        if (!RegisterHotKey(nullptr, id, mods | MOD_NOREPEAT, vk)) {
            failures.append(QStringLiteral("%1: shortcut already taken %2")
                                .arg(it.key(), it.value().toString(QKeySequence::NativeText)));
            continue;
        }
        m_active.insert(id, it.key());
    }

    if (!m_active.isEmpty() && !m_filterInstalled && QCoreApplication::instance()) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        m_filterInstalled = true;
    }
    if (!failures.isEmpty()) {
        m_lastError = failures.join(QStringLiteral("; "));
        qWarning().noquote() << "DNote:" << m_lastError;
    }
    return !m_active.isEmpty();
}

void Win32GlobalHotkey::stop()
{
    for (auto it = m_active.cbegin(); it != m_active.cend(); ++it)
        UnregisterHotKey(nullptr, it.key());
    m_active.clear();
    if (m_filterInstalled && QCoreApplication::instance()) {
        QCoreApplication::instance()->removeNativeEventFilter(this);
        m_filterInstalled = false;
    }
}

QString Win32GlobalHotkey::lastError() const
{
    return m_lastError;
}

bool Win32GlobalHotkey::nativeEventFilter(const QByteArray &eventType, void *message,
                                          qintptr *result)
{
    Q_UNUSED(result)
    if (eventType != "windows_generic_MSG" && eventType != "windows_dispatcher_MSG")
        return false;
    const MSG *msg = static_cast<const MSG *>(message);
    if (!msg || msg->message != WM_HOTKEY)
        return false;
    const auto it = m_active.constFind(static_cast<int>(msg->wParam));
    if (it == m_active.cend())
        return false;
    const QString action = it.value();
    // Dispatch through the event queue so shortcut handlers run outside the
    // native message callback, matching the Linux worker-thread behavior.
    QMetaObject::invokeMethod(this, [this, action] { emit triggered(action); },
                              Qt::QueuedConnection);
    return true;
}

GlobalHotkey *createGlobalHotkey(QObject *parent)
{
    return new Win32GlobalHotkey(parent);
}
