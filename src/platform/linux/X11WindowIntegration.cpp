#include "platform/WindowIntegration.h"

#include "platform/linux/X11Window.h"

#include <QTimer>
#include <QWidget>

namespace {

void applyNoteWindow(QWidget *window, bool pinned)
{
    if (!window || !X11Window::isAvailable())
        return;
    const WId id = window->winId();
    X11Window::setWindowTypeNormal(id);
    X11Window::setAllDesktops(id, true);
    X11Window::setSkipTaskbar(id, true);
    X11Window::setAbove(id, pinned);
}

void applyOverlayWindow(QWidget *window)
{
    if (!window || !X11Window::isAvailable())
        return;
    const WId id = window->winId();
    X11Window::setWindowTypeNormal(id);
    X11Window::setAllDesktops(id, true);
    X11Window::setSkipTaskbar(id, true);
    X11Window::setAbove(id, true);
}

} // namespace

namespace Platform::Window {

void prepare(QWidget *window, Role role)
{
    if (!window || !X11Window::isAvailable())
        return;
    if (role == Role::Overlay) {
        applyOverlayWindow(window);
        return;
    }
    const WId id = window->winId();
    X11Window::setWindowTypeNormal(id);
    X11Window::setAllDesktops(id, true);
}

void scheduleRefresh(QWidget *window, Role role, bool pinned)
{
    if (!window)
        return;

    if (role == Role::Overlay) {
        applyOverlayWindow(window);
        // KWin drops EWMH messages sent before the window is mapped; re-apply
        // them once the event loop has mapped the overlay window.
        QTimer::singleShot(0, window, [window] {
            if (window->isVisible())
                applyOverlayWindow(window);
        });
        QTimer::singleShot(200, window, [window] {
            if (window->isVisible())
                applyOverlayWindow(window);
        });
        return;
    }

    applyNoteWindow(window, pinned);
    QTimer::singleShot(0, window, [window, pinned] {
        if (window->isVisible())
            applyNoteWindow(window, pinned);
    });
    QTimer::singleShot(200, window, [window] {
        if (!window->isVisible() || !X11Window::isAvailable())
            return;
        X11Window::setWindowTypeNormal(window->winId());
    });
}

void setPinned(QWidget *window, bool pinned)
{
    if (!window || !X11Window::isAvailable())
        return;
    X11Window::setAbove(window->winId(), pinned);
}

bool supports(Capability capability)
{
    Q_UNUSED(capability)
    return X11Window::isAvailable();
}

} // namespace Platform::Window
