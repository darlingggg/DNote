#include "platform/WindowIntegration.h"

#include <QGuiApplication>
#include <QTimer>
#include <QWidget>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

bool hasNativeHandle(QWidget *window)
{
    if (!window)
        return false;
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        return false;
    return IsWindow(reinterpret_cast<HWND>(window->winId()));
}

void applySkipTaskbar(HWND hwnd, bool on)
{
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const LONG_PTR updated = on ? (style | WS_EX_TOOLWINDOW)
                                : (style & ~WS_EX_TOOLWINDOW);
    if (updated == style)
        return;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, updated);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
                     | SWP_FRAMECHANGED);
}

void applyNoActivate(HWND hwnd, bool on)
{
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const LONG_PTR updated = on ? (style | WS_EX_NOACTIVATE)
                                : (style & ~WS_EX_NOACTIVATE);
    if (updated == style)
        return;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, updated);
}

void applyPinned(HWND hwnd, bool pinned)
{
    SetWindowPos(hwnd, pinned ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void applyNote(QWidget *window, bool pinned)
{
    if (!hasNativeHandle(window))
        return;
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    applySkipTaskbar(hwnd, true);
    applyNoActivate(hwnd, false);
    applyPinned(hwnd, pinned);
}

void applyOverlay(QWidget *window)
{
    if (!hasNativeHandle(window))
        return;
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    applySkipTaskbar(hwnd, true);
    applyNoActivate(hwnd, true);
    applyPinned(hwnd, true);
}

} // namespace

namespace Platform::Window {

void prepare(QWidget *window, Role role)
{
    if (!hasNativeHandle(window))
        return;
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    applySkipTaskbar(hwnd, true);
    if (role == Role::Overlay)
        applyOverlay(window);
}

void scheduleRefresh(QWidget *window, Role role, bool pinned)
{
    if (!window)
        return;
    if (role == Role::Overlay) {
        applyOverlay(window);
        QTimer::singleShot(0, window, [window] {
            if (window->isVisible())
                applyOverlay(window);
        });
        return;
    }
    applyNote(window, pinned);
    QTimer::singleShot(0, window, [window, pinned] {
        if (window->isVisible())
            applyNote(window, pinned);
    });
}

void setPinned(QWidget *window, bool pinned)
{
    if (!hasNativeHandle(window))
        return;
    applyPinned(reinterpret_cast<HWND>(window->winId()), pinned);
}

bool supports(Capability capability)
{
    switch (capability) {
    case Capability::KeepOnAllDesktops:
        return false;
    case Capability::SkipTaskbar:
    case Capability::AlwaysOnTop:
    case Capability::NonActivatingOverlay:
        return true;
    }
    return false;
}

} // namespace Platform::Window
