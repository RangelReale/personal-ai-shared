#pragma once

#include <QMargins>
#include <QPoint>
#include <QRect>
#include <QSize>

#include <functional>

class QWidget;

// What a tray app's window needs from the desktop it runs on, beyond what Qt does. Each
// platform has its own file (Desktop_win.cpp, Desktop_mac.mm, Desktop_none.cpp); the lessons
// behind them come from favdir and are written up in app-guides/qt6.md.
namespace Desktop {

// Once, after the QApplication exists. Windows: a dialog opens on the virtual desktop and the
// monitor of its window, not on stale ones (a window made at sign-in before a monitor woke keeps
// the wrong screen on record). macOS: a modal dialog is attached to its window at the normal
// level instead of floating above every other app.
void install();

// After showing `window`: moves it to the virtual desktop (Windows) or Space (macOS) the user is
// looking at, so a window hidden on another one comes to them, with its dialogs.
void bringToCurrentDesktop(QWidget *window);

// Whether the user can see `window`: visible, not minimised and, on Windows, on the current
// virtual desktop. A tray click uses it, since clicking the tray takes the foreground.
bool isShown(QWidget *window);

// Calls `callback` when the app is opened again while it runs: on macOS a click on its Dock
// icon or opening it in Finder (launching does not count, so a hidden start stays hidden).
// Nothing elsewhere.
void whenReopened(std::function<void()> callback);

// Whether the window follows macOS conventions: the search field in a unified toolbar, a menu
// bar, lists grouped into rounded cards, borderless row buttons.
bool macLook();

// The top-left corner of a dialog's frame, centred on its window's frame and kept inside
// `available`, the free area of the screen that holds the window. `size` is the dialog without
// its frame, `frame` the frame's width on each side. A dialog larger than `available` keeps its
// top-left corner inside.
QPoint centredOnWindow(const QRect &window, const QSize &size, const QMargins &frame,
                       const QRect &available);

} // namespace Desktop
