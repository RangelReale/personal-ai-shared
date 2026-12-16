# Qt 6 desktop apps (Windows and macOS)

Lessons from favdir and rrapps, on top of the `personal-rules:cpp` skill. Working code for each is
in `tools/rrapps/src/ui/` (`Desktop*`, `TrayIcon*`, `Icons.cpp`, `MainWindow.cpp`, `AppRow.cpp`),
and in favdir (`ItemCheckStyle`). Recheck the workarounds marked *(Qt x.y)* after a Qt upgrade.

## Tray apps

- **Retry the tray at sign-in.** `QSystemTrayIcon::isSystemTrayAvailable()` is false while the
  taskbar is still starting; retry every 2 s for a minute before falling back to a plain window.
- **macOS: use a native `NSStatusItem`**, not `QSystemTrayIcon`, which aborts when clicked on
  macOS 27 *(Qt 6.8 to 6.10; fixed in 6.12)*. Build its menu from the same `QMenu`.
- **Toggle on a tray click by what the user sees:** visible, not minimised, and on the current
  virtual desktop. Not `isActiveWindow()`: clicking the tray deactivates the window first, so it
  would never hide.
- **Showing the window:** restore the saved geometry on the first show (not at construction while
  hidden at sign-in, when monitors may be missing), `showNormal()` if minimised, bring it to the
  current virtual desktop / Space, then `raise()` and `activateWindow()`.
- **Save the geometry when hiding to the tray**, not only in `closeEvent`: a tray app is quit from
  the tray menu while hidden.
- **macOS Dock click:** handle the reopen Apple event (`kAEReopenApplication`), not
  `ApplicationActive`, which launching also sends.

## Windows desktop handling

- **Virtual desktops:** a hidden window keeps its desktop, so it and its dialogs reappear out of
  sight. Move the window to the current desktop on show, and each dialog to its owner's
  (`IVirtualDesktopManager`; link `Ole32`, plus `Dwmapi` for cloaking checks).
- **Dialog screen:** Qt keeps a dialog inside the screen it has on record for the owner, which goes
  stale when a monitor came on after sign-in. Centre each dialog on the screen that holds its
  window, kept inside that screen's available area (`Desktop::centredOnWindow`, unit-tested).

## macOS look

The default Qt window looks like Windows on a Mac. To make it look native:

- **Unified toolbar** (`setUnifiedTitleAndToolBarOnMac(true)`) holding the actions and the filter
  field, icon-only, not movable. Keep the button bar on Windows.
- **Menu bar** from `QAction`s with roles: `PreferencesRole` and `QuitRole` move to the app menu.
  Use standard keys (`QKeySequence::Preferences`, `Find`, `Quit`, `Refresh`).
- **Grouped lists as rounded cards:** paint one card per section across its rows (fill = text
  colour at alpha 0.04, border at 0.12, radius 8), hairline separators inset past the icon, no
  per-row frame. Compute each row's place (only/first/middle/last) after filtering.
- **No square bezels:** a `QToolButton` outside a toolbar gets one; give it `border: none`.
- **Draw tool icons in code** with a `QIconEngine` in the palette's text colour, so they follow
  dark mode. `QIcon::fromTheme` draws SF Symbols, which aborts on macOS 27 *(Qt 6.8; unchecked on
  6.10)*.
- **Check boxes in item views** are missing or misplaced on macOS 27 *(Qt 6.8 to 6.10)*: paint them
  with a proxy style (favdir `ItemCheckStyle`).
- **Modal dialogs** run with `exec()` sit at the modal panel level, above every other app
  *(Qt 6.8 to 6.10)*. Keep them at the normal level, attached to their owner as a child window.
  Never call `winId()` on a widget without a handle: it breaks native file dialogs.
- **Space:** give the window `NSWindowCollectionBehaviorMoveToActiveSpace`, so showing it from the
  tray brings it to the current Space.

## Layout and widgets

- **`QFormLayout`:** set `AllNonFixedFieldsGrow`; macOS keeps fields at their size hint otherwise.
- **Dialogs with wrapped text:** size the height with `layout->totalHeightForWidth(width)`;
  `sizeHint()` ignores wrapping, and Qt 6.10's larger macOS controls then cut off the buttons.
- **Aligned columns in rows:** fixed widths, and `QSizePolicy::setRetainSizeWhenHidden(true)` on a
  button some rows hide, so the columns still line up.
- **Long text in a row:** a `QLabel` subclass that paints `fontMetrics().elidedText(...)`; a plain
  label widens the window instead.
- **Plain-English status lines** beat terse columns: one line for the version, one coloured line
  for the state ("Update available", "✓ Up to date").

- **Slow work off the UI thread** (walking folders): `QThread::create` with a lambda and a
  shared `std::atomic_bool` to cancel, reporting back on `QThread::finished` (rrapps
  `LocalClones::Scanner`). It needs only Qt Core, not Qt Concurrent; the owner's destructor sets
  the flag and waits.

## Strings and shortcuts

- **Non-ASCII in `tr()`:** keep symbols out of the translated string
  (`QStringLiteral("✓ ") + tr("Up to date")`), so the source charset cannot garble them.
- **Shortcuts:** when adding your own key to a `QKeySequence::keyBindings()` list, drop
  duplicates (F5 is already in `Refresh` on Windows), and never put one key on two actions or on an
  action and a `keyPressEvent`: Qt reports an ambiguous shortcut and runs neither.

## Tests and screenshots

- **moc skips a file with a multi-line raw string literal** (no `.moc`, then link errors). Test
  data spanning lines uses ordinary string literals.
- **Screenshots for the README:** render with the real platform and `Qt::WA_DontShowOnScreen`, then
  `grab()`. The offscreen platform has no real fonts, and the deploy folder has no offscreen plugin.
  Keep the screenshot tool out of `all` and rebuild it explicitly, or it shows stale code.
- **Platform code you cannot build locally** (macOS `.mm` on a Windows machine) is first compiled
  by the release; read it once more before tagging, for MSVC-only habits such as `append({...})`
  that another compiler finds ambiguous.

## Installers the app runs

- **Downloads go to the app's cache** (`QStandardPaths::CacheLocation`), never the user's
  Downloads folder.
- **macOS disk images:** attach with `hdiutil attach -plist` to learn the mount point and open it
  in Finder; once the new version shows as installed, `hdiutil detach` (not forced) and delete the
  file. On Windows, delete the setup once installed.
