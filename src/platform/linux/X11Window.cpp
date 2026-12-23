#include "X11Window.h"

#include <QDebug>
#include <QGuiApplication>

#include <X11/Xatom.h>
#include <X11/Xlib.h>

namespace {

Display *x11Display()
{
    auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 ? x11->display() : nullptr;
}

void sendNetWmState(WId window, const char *stateName, bool on)
{
    Display *display = x11Display();
    if (!display)
        return;
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = static_cast<Window>(window);
    event.xclient.message_type = XInternAtom(display, "_NET_WM_STATE", False);
    event.xclient.format = 32;
    event.xclient.data.l[0] = on ? 1 : 0;
    event.xclient.data.l[1] = XInternAtom(display, stateName, False);
    event.xclient.data.l[2] = 0;
    event.xclient.data.l[3] = 1;
    XSendEvent(display, DefaultRootWindow(display), False,
               SubstructureRedirectMask | SubstructureNotifyMask, &event);
    XFlush(display);
}

} // namespace

namespace X11Window {

bool isAvailable()
{
    return QGuiApplication::platformName() == QLatin1String("xcb") && x11Display() != nullptr;
}

void setWindowTypeNormal(WId window)
{
    Display *display = x11Display();
    if (!display)
        return;
    const Atom typeAtom = XInternAtom(display, "_NET_WM_WINDOW_TYPE", False);
    Atom normal = XInternAtom(display, "_NET_WM_WINDOW_TYPE_NORMAL", False);
    XChangeProperty(display, static_cast<Window>(window), typeAtom, XA_ATOM, 32,
                    PropModeReplace, reinterpret_cast<unsigned char *>(&normal), 1);
    XFlush(display);
}

void setAllDesktops(WId window, bool on)
{
    Display *display = x11Display();
    if (!display)
        return;
    const Atom atom = XInternAtom(display, "_NET_WM_DESKTOP", False);
    unsigned long value = on ? 0xFFFFFFFFUL : 0UL;
    XChangeProperty(display, static_cast<Window>(window), atom, XA_CARDINAL, 32,
                    PropModeReplace, reinterpret_cast<unsigned char *>(&value), 1);
    XFlush(display);
}

void setAbove(WId window, bool on)
{
    sendNetWmState(window, "_NET_WM_STATE_ABOVE", on);
    sendNetWmState(window, "_NET_WM_STATE_STAYS_ON_TOP", on);
}

void setSkipTaskbar(WId window, bool on)
{
    sendNetWmState(window, "_NET_WM_STATE_SKIP_TASKBAR", on);
    sendNetWmState(window, "_NET_WM_STATE_SKIP_PAGER", on);
}

} // namespace X11Window
