# Qt 6 desktop apps (Windows and macOS)

Lessons from favdir and rrapps, on top of the `personal-rules:cpp` skill. Working code for each is
in [rrapps](https://github.com/rrgmc/rrapps)' `src/ui/` (`Desktop*`, `TrayIcon*`, `Icons.cpp`,
`MainWindow.cpp`, `AppRow.cpp`), and in favdir (`ItemCheckStyle`, `ActionRunner`, `GlobalHotkey_*`, the NSIS parts of
`CMakeLists.txt`). Recheck the workarounds marked *(Qt x.y)* after a Qt upgrade.

## Qt version

- **Every app uses the same Qt version, and they move to a newer one together**, 6.10.3 today. One
  Qt folder then serves them all, and a workaround is checked once for every app.
- **Not 6.12 yet:** on 2026-12-18 aqtinstall 3.3.0 could not install 6.12.1 for Windows (Qt changed
  its folders there), and offered no Qt WebEngine for it on any system. Until then the workarounds
  that 6.12 makes unnecessary stay, above all the macOS tray icon.

## Tray apps

- **Retry the tray at sign-in.** `QSystemTrayIcon::isSystemTrayAvailable()` is false while the
  taskbar is still starting; retry every 2 s for a minute before falling back to a plain window.
- **macOS: use a native `NSStatusItem`**, not `QSystemTrayIcon`, which aborts when clicked on
  macOS 27 *(Qt 6.8 to 6.10; fixed in 6.12)*. Build its menu from the same `QMenu`.
- **One instance per user, plus a test mode.** Lock with a `QLocalServer` named from a hash of the
  home path; a second start asks the first to show its window and exits. Give the app a test
  mode from the start: `--data <folder>` (and environment variables for the settings file and
  cache folder) keeps settings, cache and downloads in the folder, and adds that folder to the
  lock's name, so a test copy (and an agent trying a change) runs beside the installed one.
  Without it, the installed copy swallows every trial run. Leave the lock's name unchanged when
  the mode is off, show the folder in the title and tray, and keep the test copy off machine-wide
  state such as the login item; secrets in the credential store stay shared, so say so. See
  rrapps' `TestMode` (`src/core/Settings.*`) and mirantepages' lock per web data folder.
- **Toggle on a tray click by what the user sees:** visible, not minimised, and on the current
  virtual desktop. Not `isActiveWindow()`: clicking the tray deactivates the window first, so it
  would never hide.
- **Showing the window:** restore the saved geometry on the first show (not at construction while
  hidden at sign-in, when monitors may be missing), `showNormal()` if minimised, bring it to the
  current virtual desktop / Space, then `raise()` and `activateWindow()`. Restore it again when
  shown from hidden after the monitor setup changed (see "Window geometry" below).
- **Save the geometry when hiding to the tray**, not only in `closeEvent`: a tray app is quit from
  the tray menu while hidden.
- **Minimise to the tray (Windows): hide instead of minimising, not after it.** Hiding on
  `WindowStateChange` cuts the system's minimise animation short, which most likely left a picture
  of the window above all others that outlived the app *(Windows 11 26H2; seen once, not
  reproduced)*. Take `WM_SYSCOMMAND` with `SC_MINIMIZE` in `QWidget::nativeEvent()`, hide, and
  return true. An application-wide `QAbstractNativeEventFilter` did not get it *(Qt 6.10.3)*, and
  offscreen tests cannot show that, so try it once on the real desktop. See High Raven's
  `MainWindow::nativeEvent()`.
- **macOS Dock click:** handle the reopen Apple event (`kAEReopenApplication`), not
  `ApplicationActive`, which launching also sends.
- **Processes the app starts (Windows)** inherit its environment from sign-in, which goes stale when
  the user changes `PATH` later. Build a fresh one for each launch with `CreateEnvironmentBlock`
  (the user's token, not inheriting), which reads the registry as a new sign-in would, and look a
  bare command up on that `PATH`.
- **Global hotkeys:** macOS 15 refuses a hotkey made only of Option and Shift; default to
  Control+Option there. Report a refused or taken hotkey to the user instead of failing silently.
- **Mouse:** Mac touchpads have no middle button, so pair any middle-click action with
  Cmd+click (Ctrl+click on Windows).

## Windows notifications

- **A click that opens the right item** needs no COM activator: give the toast
  `activationType="protocol"` and an address of the app's own (`myapp:item/42`), registered under
  `HKCU\Software\Classes`. Windows starts the program with the address, which hands it to the
  running instance over the single-instance socket. The new process must first call
  `AllowSetForegroundWindow` for the running one, or its window stays behind.
  `QSystemTrayIcon::messageClicked` never says which message it was.
- **Register the app ID before the first toast** (`HKCU\Software\Classes\AppUserModelId\<id>`,
  `DisplayName`): Windows keeps the name of the first one. Until that toast,
  `ToastNotifier.Setting` fails with "element not found", which does not mean "turned off".

## Windows desktop handling

- **Virtual desktops:** a hidden window keeps its desktop, so it and its dialogs reappear out of
  sight. Move the window to the current desktop on show, and each dialog to its owner's
  (`IVirtualDesktopManager`; link `Ole32`, plus `Dwmapi` for cloaking checks).
- **Dialog screen:** Qt keeps a dialog inside the screen it has on record for the owner, which goes
  stale when a monitor came on after sign-in. Centre each dialog on the screen that holds its
  window, kept inside that screen's available area (`Desktop::centredOnWindow`, unit-tested).
- **Window geometry (`saveGeometry()`) goes stale when a monitor goes away.** An HDMI or KVM
  switcher that moves a monitor to another computer looks like an unplugged monitor to Windows: it
  moves every window onto the screens left, and Qt keeps the screen number of the window's old
  screen. `saveGeometry()` stores that number, and `restoreGeometry()` then moves a window that
  does not fit onto it, so apps open on the wrong monitor, mostly the ones started or closed while
  the monitor was away. The same happens when a monitor wakes late at sign-in.
  - Keep one geometry per monitor setup: a key made from the sorted `QScreen::geometry()` of every
    screen (`2560x1080-2560+0,3440x1440+0+0`), holding `normalGeometry()` and the maximised flag,
    plus the key last used (favdir `WindowPlacement`, `window/placements/<setup>`). A setup never
    seen starts from the last one.
  - Place the saved rectangle on the screens that exist, in a pure function the tests can call: on
    the screen that holds its centre, else the one it overlaps most, else centred on the primary;
    shrink it to fit the frame, then move its frame inside the available area. Test it with a
    screen at negative coordinates.
  - When the window is hidden and the setup has changed, do not save: Windows may have moved it.
    Restore again on the next show instead of only the first.
  - Keep reading the old `saveGeometry()` bytes once, for settings written by older versions.
  - To try it: run a test copy (`--data <folder>`), move its window to the other monitor with
    `SetWindowPos`, hide it to the tray, start it again, and read where it opens.
- **A window hidden to the tray comes back on the wrong monitor after its monitor returns.** A
  monitor switched off (a real power-off, not standby) or taken by a KVM switch leaves Windows. The
  screens left are laid out again from (0,0), and a window that overlaps none of them, hidden or
  shown, is pushed onto them, against their edge. When the monitor returns, Windows 11 moves back
  the shown windows but not the hidden ones, so the tray app shows on the other monitor at the next
  hotkey (after a KVM switch) or at the edge where it was pushed (after `DisplaySwitch`)
  *(Windows 11 26H2)*. Only a window that no longer overlaps any screen moves: with a
  2560-wide second monitor, one at x > 2560 on a wider primary. Seen in rrapps and mirantepages.
  - Keep `normalGeometry()` and the maximised and full-screen state when hiding, with the other
    windows hidden along, and set them again before showing, when a screen holds the rectangle's
    centre (`QGuiApplication::screenAt()`). `setGeometry()` ends the maximised state, so set the
    state after it. Qt follows the system's moves of a hidden window, so the new geometry is a real
    move. See mirantepages' `MainWindow::bringToFront()`.
  - Not `restoreGeometry()`: it finds the screen by its index in `QGuiApplication::screens()`,
    which changes when a monitor leaves and returns, and then refuses a screen of another width or
    moves the window onto it *(Qt 6.10.3)*.
  - To try it: put the window right of the second monitor's width on the primary, hide it to the
    tray, run `DisplaySwitch.exe /external` (only the second screen) and then `/extend`, and show
    it again.

- **Programs started by the Claude Desktop app see a private `%LOCALAPPDATA%` and registry.** The app
  is an MSIX package, and what its sessions start (an agent trying a build, a hook) inherits that: a
  new folder in `%LOCALAPPDATA%` or a new key under `HKCU\Software` is invisible to everyone else,
  though a folder first made outside is shared. So a settings file or login item can look missing in
  one copy of an app and not in the other. Test registrations from an ordinary terminal, and keep
  files that both sides share in the home folder. `GetCurrentPackageFullName` does not reveal it.
- **A helper that runs often and shows nothing** is built for the GUI subsystem
  (`/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup`): a console program gets a console of its own, about
  10 ms per start. Redirected standard input still works.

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
  with a proxy style (favdir `ItemCheckStyle`) that replaces the style's check box drawing, not one
  that draws after it, or 6.10's misplaced box shows through.
- **Modal dialogs** run with `exec()` sit at the modal panel level, above every other app
  *(Qt 6.8 to 6.10)*. Keep them at the normal level, attached to their owner as a child window.
  Never call `winId()` on a widget without a handle: it breaks native file dialogs.
- **Space:** to bring the window to the current Space from the tray, the hotkey or a notification, set
  `NSWindowCollectionBehaviorMoveToActiveSpace` before showing it or activating the app, and take it
  away about 2 s later. Left on the window, the flag makes a Dock click and Cmd+Tab move the window
  too, instead of going to its Space as in other apps, and users lose track of where it is. Not
  right after the call: the app becomes active only later (High Raven `followToCurrentSpace()`).
- **A click on a notification** activates the app before the app hears of it. Set that flag first of
  all in the handler: it worked up to about 60 ms after the activation, and later macOS had already
  switched to the window's Space *(macOS 27.3)*.

## A window colour (only when the user asks)

An option, not a default: a setting that gives the main window's frame a colour, as Slack does, so
the window is easy to tell from others. Add it when the user asks for a window or background colour.
Working code: mirantepages' `FrameColour.*`, `ColourChooser.*`, `AppStyle.cpp`, `MainToolBar.cpp`,
`Sidebar.cpp` (`src/ui/`) and `TitleBarColour_*` (`src/platform/`), and its decisions 0109 and 0110.

- **What it covers:** the title bar, the menu bar inside the window, the toolbar and the sidebar.
  The content, the tabs and the dialogs keep the system's colours. Off ("None") by default, with
  "Other…" for any colour, and a check box, on by default, that includes the sidebar's list.
- **Offer soft colours.** Medium, saturated ones made for dots and labels are too bright over a whole
  sidebar. These worked: `#fae59a` yellow, `#fbdfc4` peach, `#f8d8da` rose, `#e4dbf5` lavender,
  `#d0e2f7` blue, `#cbe8e3` teal, `#d8eaca` green, `#e5e2d8` sand, and for the dark appearance
  `#2c3b57` navy, `#2e4a41` forest, `#4a3551` plum.
- **Outline the choices in Settings:** a pale dot without an edge looks disabled. Draw a circle that
  nearly fills the 20 px icon, its edge 45% of the way from its colour to the text colour.
- **Set a palette on the frame's widgets only,** never on the application: dialogs and content would
  take the colour too. Text is black or white, whichever has more contrast; recolour one-colour icons
  below a contrast of 3, and swap the selection's colours where the highlight does not stand out.
- **Search field and combo box:** the platform style draws them on a fill of its own. Draw both in a
  proxy style: the field 14% of the way from the window colour to its text colour. The macOS style
  also draws a tree's arrows for the system's light or dark mode, so draw those too.
- **Set the palette in one call.** Clearing it with `setPalette(QPalette())` just before setting the new
  one, in answer to a `PaletteChange`, left the children with the cleared palette *(Qt 6.10.3)*.
- **Title bar, macOS:** `titlebarAppearsTransparent` with the `NSWindow`'s `backgroundColor`, and a
  light or dark `appearance` on the title bar's view only; on the window it reaches Qt's controls.
- **Title bar, Windows 11:** `DwmSetWindowAttribute` with 35 (caption) and 36 (text), and `0xFFFFFFFF`
  for the system's colour. Not compiled or tried yet. Windows 10 and Linux keep the system's title bar.
- **Apply it again** on `showEvent` and `ApplicationPaletteChange`, as well as when Settings closes.

## How long the user is away

- **Windows:** `GetLastInputInfo` against `GetTickCount`, subtracted in 32 bits: the count starts
  again after 49.7 days.
- **macOS:** read `HIDIdleTime` of `IOHIDSystem` from IOKit, after `CGSessionCopyCurrentDictionary`
  says that the user has the screen. Not `CGEventSourceSecondsSinceLastEventType`: in a process that
  cannot reach the window server it never returns (macOS 27.3), and the app freezes with it.

## Layout and widgets

- **`QFormLayout`:** set `AllNonFixedFieldsGrow`; macOS keeps fields at their size hint otherwise.
  A row added with a layout instead of a widget gets no buddy, so its label shows the `&`: call
  `setBuddy` on the label yourself.
- **A widget deletes its children before its own connections end**, so a child that signals while it
  goes (a tab bar, a stack) still reaches the owner's slots, whose members are gone by then.
  Disconnect such children, or delete them, in the owner's destructor.
- **Dialogs with wrapped text:** size the height with `layout->totalHeightForWidth(width)`;
  `sizeHint()` ignores wrapping, and Qt 6.10's larger macOS controls then cut off the buttons.
- **Aligned columns in rows:** fixed widths, and `QSizePolicy::setRetainSizeWhenHidden(true)` on a
  button some rows hide, so the columns still line up.
- **Long text in a row:** a `QLabel` subclass that paints `fontMetrics().elidedText(...)`; a plain
  label widens the window instead.
- **A `QListView` whose row heights depend on the width:** `setResizeMode(Adjust)` is not enough. A
  top-to-bottom list lays its rows out again only when its *height* changes, so dragging a splitter
  leaves them lying over each other. Override `resizeEvent()` and call
  `scheduleDelayedItemsLayout()` when the width changed; test with a resize of the width alone.
- **The mouse wheel over a tab bar is different in each style.** Seen with Qt 6.10.3: Fusion goes to
  another *tab* by the wheel and scrolls by a sideways swipe; the macOS style ignores both, as it
  answers 0 to `SH_TabBar_AllowWheelScrolling`. To scroll the tabs in every style, and never change
  the current one, filter `QEvent::Wheel` on the `QTabBar`, take the larger of the two axes of
  `angleDelta()`, add up to 120 for one tab, and always accept the event. Qt has no call to scroll a
  tab bar: `click()` its arrows, the `QToolButton` children `ScrollLeftButton` and
  `ScrollRightButton`, which are disabled at the ends (High Raven `TabWheel`, mirantepages
  `TabStrip`, ecapplog `TabWidget`).
- **A button that lists all tabs,** for when they do not fit: show it while `ScrollRightButton` is not
  hidden. Look at that on the bar's `Paint` and act queued, as the button changes the bar's room.
  In a `QTabWidget` it is the corner widget, which gets room only while it is visible: show it first,
  then call `setCornerWidget()`, which lays the tabs out again (High Raven `TabList`).
- **`QTextDocument::setMarkdown()` leaves a text view's cursor at the end**, so a `QTextBrowser` filled
  before it shows opens scrolled to its last line *(Qt 6.10.3)*. Set `QTextCursor(document)` after it.
  For text from the network, add `MarkdownNoHTML`, and override `loadResource()` to return nothing, or
  an image in it is read from a local file (High Raven `ReleaseNotesView`).
- **Plain-English status lines** beat terse columns: one line for the version, one coloured line
  for the state ("Update available", "✓ Up to date").

## Images

- **SVG, ICNS and WebP need more than qtbase:** install the `qtsvg` archive and the
  `qtimageformats` module in the Qt setup scripts, and check that the deploy step ships their
  plugins and `Qt6Svg`. Without them those files load as null images, with no error.
- **ICNS sizes are unknown until decoded:** `QImageReader::size()` is invalid for `.icns`, so read
  the image before ranking icons by size, or the 16 px entry wins.
- **Qt's SVG renderer ignores `clip-path`:** round or clip in code (favdir `AndroidIcon` rounds
  adaptive icons itself).

## Slow computers

- **Never leave the window empty while it loads.** Where the list will be, show what is happening
  and how far (pages and files read, with a determinate bar once a total is known, from a
  `totalCount` in the first page); later refreshes show a small bar beside the status line. An
  empty result says why (no token, nothing found) and offers the fix.
- **Blocking OS reads go to a worker thread:** the registry's Uninstall keys or every app bundle's
  `Info.plist` take seconds on an old machine. `QtConcurrent::run` with a `QFutureWatcher` that is
  a child of the receiver (if it goes first, the result is dropped); let tests inject a
  synchronous version.
- **Long work that must stop on demand** (walking folders): `QThread::create` with a lambda and a
  shared `std::atomic_bool` to cancel, reporting back on `QThread::finished` (rrapps
  `LocalClones::Scanner`). It needs only Qt Core; the owner's destructor sets the flag and waits.
- **`QProcess::write()` only queues on Unix** until that process object gets its turn. Code that then
  waits for something else leaves it unsent: call `waitForBytesWritten()` first.

## HTTP server and TLS

Seen with `QHttpServer` in Qt 6.10.3, on Windows and in a Debian container.

- **Free the socket of a streamed response yourself.** When the client of a `writeBeginChunked`
  response leaves, Qt closes the connection but keeps the `QSslSocket` object, about 40 KB each, so
  a client that reconnects all day fills the memory. Call `deleteLater()` on it in `disconnected`.
- **`QHttpServerResponder` says neither that its client left nor how much is unsent.** Subclass
  `QSslServer`, keep the sockets that `nextPendingConnection()` gives out, and find a request's by
  its remote address and port. Then `bytesToWrite()`, `encryptedBytesToWrite()` and `abort()` can
  drop a client that stopped reading.
- **A client whose network vanishes is noticed only after minutes**, once the send buffer is full. Set
  `TCP_USER_TIMEOUT` (Linux), `TCP_MAXRT` (Windows) or `TCP_RXT_CONNDROPTIME` (macOS) on the socket.
- **Use an RSA key for a server certificate.** On Windows Qt uses OpenSSL only when it finds one on
  the `PATH`, else Schannel, where a server with an elliptic-curve key fails with "No credentials".
  It works on the developer's machine and breaks on others. To test Schannel, offer only its plugin.
- **`QNetworkAccessManager` opens at most six connections to a host**, and a stream holds one.
- **A server stops accepting at 30 unfinished TLS handshakes**, the default of
  `maxPendingConnections`, and every new client hangs until one of them is given up (5 s each). Set
  it far above a limit of your own, and count connections in `incomingConnection()`: `QSslServer`
  tells of one only after its handshake.
- **In a container** the server needs no Gui library, but does need `libgssapi-krb5-2`, `libbrotli1`,
  GLib, OpenSSL and `LANG=C.UTF-8`.

## Strings and shortcuts

- **Non-ASCII in `tr()`:** keep symbols out of the translated string
  (`QStringLiteral("✓ ") + tr("Up to date")`), so the source charset cannot garble them.
- **Shortcuts:** when adding your own key to a `QKeySequence::keyBindings()` list, drop
  duplicates (F5 is already in `Refresh` on Windows), and never put one key on two actions or on an
  action and a `keyPressEvent`: Qt reports an ambiguous shortcut and runs neither.

## Tests and screenshots

- **moc skips a file with a multi-line raw string literal** (no `.moc`, then link errors). Test
  data spanning lines uses ordinary string literals.
- **Message boxes on macOS have no title**, so tests find a `QMessageBox` by `objectName`, never by
  `windowTitle()`.
- **Screenshots for the README:** render with the real platform and `Qt::WA_DontShowOnScreen`, then
  `grab()`. The offscreen platform has no real fonts, and the deploy folder has no offscreen plugin.
  Keep the screenshot tool out of `all` and rebuild it explicitly, or it shows stale code.
- **`Qt::WA_DontShowOnScreen` holds only for what Qt itself shows** *(Qt 6.10, macOS 27)*. Two
  things still put a window on the screen while the screenshots are drawn:
  - Native code of your own, such as `makeKeyAndOrderFront:` in a "bring to front" function. Return
    from it early when the widget has the attribute.
  - A native dialog: a `QMessageBox` opens as an `NSAlert`. Set `Qt::AA_DontUseNativeDialogs` before
    the `QApplication` of the screenshot tool.

  To check, list the windows of the tool's process with `CGWindowListCopyWindowInfo` and
  `kCGWindowListOptionOnScreenOnly`, every few milliseconds while it draws. There must be none.
- **Platform code you cannot build locally** (macOS `.mm` on a Windows machine) is first compiled
  by the release; read it once more before tagging, for MSVC-only habits such as `append({...})`
  that another compiler finds ambiguous.
- **`QTRY_*` and `qWaitFor()` sleep for up to 10 ms after each pass of the event loop** *(Qt 6.10)*.
  With both ends of a connection in the test's thread, every step of it waits for that sleep: test
  functions with a TLS server and its client took 0.5 s in place of 0.14. Redefine `QTRY_LOOP_IMPL`
  in a header that tests include in place of `<QTest>`, with a loop that calls
  `processEvents(AllEvents | WaitForMoreEvents)` under a 10 ms wake-up timer. Include it above the
  first `QTRY_*`: a file that includes it too late still compiles, and waits in Qt's way.
- **A `QTRY_*` that fails waits up to twice its limit again before it reports** *(Qt 6.10,
  `QTRY_TIMEOUT_DEBUG_IMPL`)*. A long wait that fails then outlives ctest's limit, and shows only as
  a ctest timeout with no message; a short limit (5 s) that suits an idle machine fails on a busy
  one. Redefine `QTRY_IMPL` as well as `QTRY_LOOP_IMPL`: give every wait for a condition a floor
  (30 s, scaled by one setting for sanitizer builds), pass each test its ctest limit from CMake, and
  fail a wait at once, with what it waited for, when it would run past that limit less a margin.
  A test that checks timing measures it itself, never through a `QTRY_*` limit.
- **On macOS a refused TCP connect to the computer's own address can report connected**
  *(Qt 6.10, macOS 27)*: `waitForConnected()` returns true with a null `peerAddress()` and a
  `peerPort()` of 0, where `nc` is refused. A test that checks something is not reachable counts a
  connection only when `peerPort()` is the port it asked for, and first checks a free port.

## Windows setup (NSIS through CPack)

- **Upgrades lose the start-at-sign-in choice:** the old version's uninstaller deletes the `Run`
  value before the new setup's finish page reads it. Read it at the start of `.onInit`, through a
  patched copy of CPack's `NSIS.template.in`, and set the finish page checkbox from it. Fail the
  configure if the template's anchors move in a new CMake.
- **"Run the app" on the finish page:** the setup runs elevated, so start the app through
  `explorer.exe`, which runs it as the signed-in user.
- **Passing `-D<APP>_VERSION=1.2.3` from PowerShell** splits the argument at the first dot; run
  the configure step in bash.

## Installers the app runs

- **Downloads go to the app's cache** (`QStandardPaths::CacheLocation`), never the user's
  Downloads folder.
- **macOS disk images:** attach with `hdiutil attach -plist` to learn the mount point and open it
  in Finder; once the new version shows as installed, `hdiutil detach` (not forced) and delete the
  file. On Windows, delete the setup once installed.
