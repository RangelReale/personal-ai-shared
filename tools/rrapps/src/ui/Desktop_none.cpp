#include "Desktop.h"

#include <QWidget>

namespace Desktop {

void install() {}

void bringToCurrentDesktop(QWidget *) {}

bool isShown(QWidget *window)
{
    return window->isVisible() && !window->isMinimized();
}

void whenReopened(std::function<void()>) {}

bool macLook()
{
    return false;
}

} // namespace Desktop
