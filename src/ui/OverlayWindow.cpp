#include "OverlayWindow.h"

#include "platform/X11Window.h"

#include <QTimer>
#include <QWidget>

namespace OverlayWindow {

void apply(QWidget *window)
{
    if (!window || !X11Window::isAvailable())
        return;
    const WId id = window->winId();
    X11Window::setWindowTypeNormal(id);
    X11Window::setAllDesktops(id, true);
    X11Window::setSkipTaskbar(id, true);
    X11Window::setAbove(id, true);
}

void schedule(QWidget *window)
{
    if (!window)
        return;
    apply(window);
    // KWin drops EWMH messages sent before the window is mapped; re-apply them
    // once the event loop has mapped the overlay window.
    QTimer::singleShot(0, window, [window] {
        if (window->isVisible())
            apply(window);
    });
    QTimer::singleShot(200, window, [window] {
        if (window->isVisible())
            apply(window);
    });
}

} // namespace OverlayWindow
