#pragma once

#include <QIcon>
#include <QImage>

namespace Icons {

// A grid of four app tiles, the last one an upward arrow, drawn in code. The executable's .ico
// and .icns are generated from the same drawing by tools/make_icons.
QIcon appIcon();
// The tray or menu bar icon; `badge` adds a red dot for waiting updates. On macOS the plain
// icon is a monochrome template; the badged one cannot be (a template drops the red), so it is
// drawn in a grey that reads on light and dark menu bars.
QIcon trayIcon(bool badge = false);
// The icon at one size; tools/make_icons writes the .ico and .icns from it.
QImage render(int size, bool mono = false);
// A coloured tile with the name's first letter, for an app in the list.
QIcon letterIcon(const QString &name);

// Line drawings for buttons, in the palette's text colour so that they follow dark mode and the
// disabled state (favdir's macOS toolbar icons).
enum class Tool { Refresh, Settings, More };
QIcon toolIcon(Tool tool);

} // namespace Icons
