#include "OverlayWindow.h"

#include "platform/WindowIntegration.h"

namespace OverlayWindow {

void apply(QWidget *window)
{
    Platform::Window::prepare(window, Platform::Window::Role::Overlay);
}

void schedule(QWidget *window)
{
    Platform::Window::scheduleRefresh(window, Platform::Window::Role::Overlay);
}

} // namespace OverlayWindow
