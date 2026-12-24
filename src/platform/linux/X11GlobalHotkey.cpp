#include "platform/linux/X11GlobalHotkey.h"

#include <QDebug>
#include <QSet>
#include <QStringList>

#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

namespace {

bool g_grabFailed = false;

int xErrorHandler(Display *, XErrorEvent *event)
{
    if (event->error_code == BadAccess)
        g_grabFailed = true;
    return 0;
}

KeySym keyToKeysym(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return XK_a + (key - Qt::Key_A);
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return XK_0 + (key - Qt::Key_0);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
        return XK_F1 + (key - Qt::Key_F1);
    switch (key) {
    case Qt::Key_Space: return XK_space;
    case Qt::Key_Return:
    case Qt::Key_Enter: return XK_Return;
    case Qt::Key_Tab: return XK_Tab;
    case Qt::Key_Escape: return XK_Escape;
    case Qt::Key_Backspace: return XK_BackSpace;
    case Qt::Key_Delete: return XK_Delete;
    case Qt::Key_Insert: return XK_Insert;
    case Qt::Key_Home: return XK_Home;
    case Qt::Key_End: return XK_End;
    case Qt::Key_PageUp: return XK_Page_Up;
    case Qt::Key_PageDown: return XK_Page_Down;
    case Qt::Key_Left: return XK_Left;
    case Qt::Key_Right: return XK_Right;
    case Qt::Key_Up: return XK_Up;
    case Qt::Key_Down: return XK_Down;
    case Qt::Key_Slash: return XK_slash;
    case Qt::Key_Backslash: return XK_backslash;
    case Qt::Key_Plus: return XK_plus;
    case Qt::Key_Minus: return XK_minus;
    case Qt::Key_Equal: return XK_equal;
    case Qt::Key_Comma: return XK_comma;
    case Qt::Key_Period: return XK_period;
    case Qt::Key_Semicolon: return XK_semicolon;
    case Qt::Key_Apostrophe: return XK_apostrophe;
    case Qt::Key_BracketLeft: return XK_bracketleft;
    case Qt::Key_BracketRight: return XK_bracketright;
    case Qt::Key_QuoteLeft: return XK_grave;
    default: return NoSymbol;
    }
}

unsigned int modifiersToX11(Qt::KeyboardModifiers modifiers)
{
    unsigned int result = 0;
    if (modifiers.testFlag(Qt::ShiftModifier))
        result |= ShiftMask;
    if (modifiers.testFlag(Qt::ControlModifier))
        result |= ControlMask;
    if (modifiers.testFlag(Qt::AltModifier))
        result |= Mod1Mask;
    if (modifiers.testFlag(Qt::MetaModifier))
        result |= Mod4Mask;
    return result;
}

} // namespace

X11HotkeyWorker::X11HotkeyWorker(QObject *parent)
    : QThread(parent)
{
}

X11HotkeyWorker::~X11HotkeyWorker()
{
    stop();
    wait();
}

void X11HotkeyWorker::setBindings(const QMap<QString, QKeySequence> &bindings)
{
    m_bindings = bindings;
}

void X11HotkeyWorker::prepareStart()
{
    m_stop = false;
}

void X11HotkeyWorker::stop()
{
    m_stop = true;
}

void X11HotkeyWorker::run()
{
    Display *display = XOpenDisplay(nullptr);
    if (!display) {
        qWarning() << "DNote: XOpenDisplay failed; global shortcuts disabled";
        return;
    }
    const Window root = DefaultRootWindow(display);
    // Without detectable auto-repeat the server sends a KeyRelease before every
    // repeated KeyPress, which defeats the pressedKeys de-duplication and
    // creates one note per repeat while a shortcut is held down.
    XkbSetDetectableAutoRepeat(display, True, nullptr);
    QList<Grab> grabs;
    for (auto it = m_bindings.cbegin(); it != m_bindings.cend(); ++it) {
        if (it.value().isEmpty())
            continue;
        const QKeyCombination combination = it.value()[0];
        const KeySym keysym = keyToKeysym(combination.key());
        if (keysym == NoSymbol)
            continue;
        const KeyCode keycode = XKeysymToKeycode(display, keysym);
        if (keycode == 0)
            continue;
        Grab grab;
        grab.action = it.key();
        grab.keycode = keycode;
        grab.modifiers = modifiersToX11(combination.keyboardModifiers());
        grabs.append(grab);
    }

    g_grabFailed = false;
    XErrorHandler oldHandler = XSetErrorHandler(xErrorHandler);
    QStringList failed;
    for (const Grab &grab : grabs) {
        g_grabFailed = false;
        const unsigned int extra[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask,
                                      Mod5Mask, Mod5Mask | LockMask, Mod5Mask | Mod2Mask,
                                      Mod5Mask | LockMask | Mod2Mask};
        for (unsigned int mask : extra) {
            XGrabKey(display, grab.keycode, grab.modifiers | mask, root, False,
                     GrabModeAsync, GrabModeAsync);
        }
        XSync(display, False);
        if (g_grabFailed)
            failed.append(grab.action);
    }
    XSetErrorHandler(oldHandler);
    for (const Grab &grab : grabs) {
        const QString sequence = m_bindings.value(grab.action).toString(QKeySequence::NativeText);
        if (failed.contains(grab.action)) {
            qWarning() << "DNote: shortcut already taken by another application"
                       << sequence << "for" << grab.action;
            continue;
        }
        qInfo() << "DNote: grabbed" << sequence << "for" << grab.action;
    }

    QSet<int> pressedKeys;
    while (!m_stop) {
        while (XPending(display)) {
            XEvent event;
            XNextEvent(display, &event);
            if (event.type == KeyRelease) {
                pressedKeys.remove(event.xkey.keycode);
                continue;
            }
            if (event.type != KeyPress)
                continue;
            if (pressedKeys.contains(event.xkey.keycode))
                continue;
            const unsigned int state = event.xkey.state & ~(LockMask | Mod2Mask | Mod5Mask);
            for (const Grab &grab : grabs) {
                if (event.xkey.keycode == grab.keycode && state == grab.modifiers) {
                    pressedKeys.insert(event.xkey.keycode);
                    emit triggered(grab.action);
                    break;
                }
            }
        }
        msleep(15);
    }

    for (const Grab &grab : grabs) {
        const unsigned int extra[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask,
                                      Mod5Mask, Mod5Mask | LockMask, Mod5Mask | Mod2Mask,
                                      Mod5Mask | LockMask | Mod2Mask};
        for (unsigned int mask : extra)
            XUngrabKey(display, grab.keycode, grab.modifiers | mask, root);
    }
    XCloseDisplay(display);
    qInfo() << "DNote: global shortcuts stopped";
}

X11GlobalHotkey::X11GlobalHotkey(QObject *parent)
    : GlobalHotkey(parent)
{
    m_worker = new X11HotkeyWorker(this);
    connect(m_worker, &X11HotkeyWorker::triggered, this, &GlobalHotkey::triggered);
}

X11GlobalHotkey::~X11GlobalHotkey()
{
    stop();
}

bool X11GlobalHotkey::start(const QMap<QString, QKeySequence> &bindings)
{
    stop();
    m_lastError.clear();
    m_worker->setBindings(bindings);
    m_worker->prepareStart();
    m_worker->start();
    return true;
}

void X11GlobalHotkey::stop()
{
    if (!m_worker)
        return;
    m_worker->stop();
    m_worker->wait();
}

QString X11GlobalHotkey::lastError() const
{
    return m_lastError;
}

GlobalHotkey *createGlobalHotkey(QObject *parent)
{
    return new X11GlobalHotkey(parent);
}
