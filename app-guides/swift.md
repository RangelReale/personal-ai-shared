# Swift apps (macOS and iOS)

Lessons from [AI Account Switch](https://github.com/rrgmc/ai-account-switch) (a macOS menu bar app),
[High Raven](https://github.com/rrgmc/highraven)'s `mobile/ios`,
[PeopleFace](https://github.com/rrgmc/peopleface)'s `ios/`,
[CK Karaoke](https://github.com/rrgmc/ck-karaoke)'s `ports/ios`,
[TickTapDrum](https://github.com/rrgmc/ticktapdrum)'s `ports/ios`,
[ClassApp Triage](https://github.com/rrgmc/classapptriage)'s `apple/`, and
[KaraokeMachine](https://github.com/rrgmc/karaokemachine)'s `ports/remote-native/apple`. The `personal-rules` plugin has no
Swift skill, so the project setup is here too. The system version in brackets is where a lesson was
seen: recheck it on a newer one.

## Project setup

- **Put everything that needs no screen in a Swift package, `Core`,** without AppKit, UIKit or SwiftUI.
  `swift test --package-path Core` then tests it on the Mac in seconds, with no simulator. Code that
  needs AppKit but no running app can be a second target of the package, so the tests cover it too
  (AI Account Switch `CopyIcons`).
- **Reach the system through protocols,** each with a real and an invented version: running apps, the
  login item, the default app, updates. The invented ones serve the tests and the demo mode.
- **Swift 6 language mode from the first commit.** The checks for data races are cheap to satisfy in a
  new project. Mark window and app code `@MainActor`. If a framework's delegate protocol names no actor,
  conform with `NSObject, @MainActor SomeDelegate`.
- **The Xcode project, one of two ways:**
  - *XcodeGen:* `project.yml` is in git; the project and the `Info.plist` are not. Run `xcodegen` after
    adding a file. Write a `schemes:` block. Without one, `xcodebuild` rejects every `-destination`, and
    blames the destination and not the missing scheme.
  - *Synchronised folders:* the project is in git, and a new file does not change it. Keep its format
    readable by the oldest Xcode that builds it, such as the CI runner's.
- **Never commit the signing team.** Put `DEVELOPMENT_TEAM` in a `Local.xcconfig` that git ignores, and
  remove it when Xcode writes it into the project.
- **`xcode-select` may point at the Command Line Tools,** which have no `xcodebuild` and no iOS SDK.
  Export `DEVELOPER_DIR` in the build script. If `xcodebuild` says that iOS is "not installed", run
  `xcodebuild -downloadPlatform iOS`: the platform comes apart from the SDK.
- **A debug build's program is a small stub.** The code is in `<App>.debug.dylib` beside it, so look for
  symbols there *(Xcode 26)*.
- **CI:** GitHub's `macos-26` runner has no Xcode after 26. Use the `xcode-27` runner for Xcode 27.

## Demo mode and trying a change

- **Give the app a demo mode from the start,** with invented data, a data folder of its own and no
  access to real accounts or system settings. Make it the default of Debug builds, because macOS can
  start any build that it knows, for example to open a link (AI Account Switch `AppEnvironment`,
  `LaunchOptions`).
- **Let the demo write a picture of each window and quit** (`--demo-render <folder>`), for light and
  dark. Lay out an `NSHostingView` in a window that is not shown, and use `cacheDisplay(in:to:)`. It
  needs no permission to record the screen (AI Account Switch `WindowRenderer`). Pictures of single
  views miss faults of the real window, such as a wrong size, so draw the windows too.
- **Keep the windows of tests and test runs out of sight, and never take the focus.** Prefer this for every Mac
  app: such windows interrupt the person who works on the Mac. In debug builds, set the activation policy
  `.prohibited` in `applicationWillFinishLaunching`. With `.accessory`, macOS still activates the app at its
  start. Put each window outside the screens before it is shown. SwiftUI shows its windows by itself, and AppKit
  slides a window back to the screen for a sheet, so exchange the methods of `NSWindow` that show and move one.
  A low window level hides nothing: even the lowest is drawn in front of the desktop picture *(macOS 27.3;
  ClassApp Triage `QuietWindows`)*.
- **ScreenCaptureKit takes no picture of a window outside the screens** (error -3811). One point of a corner on
  the screen is enough. An app needs no permission for pictures of its own windows, and they show the real glass
  and toolbar *(macOS 27.3; ClassApp Triage `PictureMode`)*.
- **Check it by measuring,** not by eye: log `NSWorkspace.didActivateApplicationNotification`, and compare the
  frames in `CGWindowListCopyWindowInfo` with the screen, while the tests run.
- **A layout fault that needs clicks can be reproduced without a person:** in a throwaway copy, post
  mouse events to the app's own window with `NSApp.postEvent`, and after each one write the frames and a
  picture. Tab does nothing in a window that isn't active; call `window.selectNextKeyView(nil)`.
- **Start a Mac app with `open`,** not its program in a terminal. Started directly, it acts with the
  terminal's permissions, and macOS ignores `LSUIElement`. `open -n -W` starts a second copy and waits
  for its end.
- **An app started with `open` has no visible stderr.** Log with `Logger` and read it with
  `log show --last 5m --predicate 'subsystem == "<bundle ID>"'`.
- **Don't end a menu bar app with `pkill`.** After about eight times in one login session, macOS showed
  no new menu bar icons of any app, while `isVisible` still said yes *(macOS 26)*. `killall ControlCenter`
  repaired it. Quit with `osascript -e 'quit app "<name>"'`.
- **macOS registers every build** as a candidate for its links and file types. Give test builds a test
  scheme through a build setting, check it in the built `Info.plist`, and take a build out again with
  `lsregister -u <app>`.

## macOS: start and menu bar

- **Without a nib, assign the delegate in `main.swift`.** `@main` on an `NSApplicationDelegate` takes the
  delegate from the main nib. Without one the app runs, and never calls
  `applicationDidFinishLaunching`, with no error.
- **An app without a Dock icon still needs a main menu.** It isn't shown, but Cmd+C, Cmd+V, Cmd+W and
  undo come from it (AI Account Switch `NSMenu.forWindows`).
- **A link can start the app,** and arrives before `applicationDidFinishLaunching`. Register the handler
  in `applicationWillFinishLaunching`. For the exact text of the link, handle the Apple event
  `kAEGetURL` yourself: `application(_:open:)` gives parsed URLs.
- **A panel under the menu bar icon** is a borderless, non-activating `NSPanel` with `canBecomeKey`. A
  click in another app doesn't always take the keyboard from it, so also close it with
  `addGlobalMonitorForEvents` (AI Account Switch `FloatingPanel`, `StatusItemController`).
- **Update the icon with `withObservationTracking`,** which reports one change only: call it again from
  `onChange`, in a `Task` on the main actor.
- **Right clicks on the icon:** `sendAction(on: [.leftMouseUp, .rightMouseUp])` works on an
  `NSStatusBarButton`, and not on other buttons. A menu that stays in `statusItem.menu` takes over the
  left click too, so remove it after showing it.

## macOS: an app with a window that can also stay in the menu bar

Seen with a SwiftUI app with a `Window` scene, on macOS 27.3.

- **Closing the window is enough.** Observe `willCloseNotification`, and in the next turn of the main loop
  leave the Dock with `setActivationPolicy(.accessory)` if no window is left. During the notification
  the window is still there. Leave the Dock only after a window closed: a check at the start runs before
  SwiftUI has opened the first window, and the app then opens without the focus.
- **Go back to `.regular` before a window is shown,** then call `NSApp.activate()`. An accessory app has no
  menu bar.
- **`canBecomeMain` is false for a minimized window,** so a search for the app's windows with it misses
  them. Ask for `isMiniaturized` too.
- **To hide a window that is minimized, close it in `didMiniaturizeNotification`,** unless it has an
  `attachedSheet`: a question must stay reachable.
- **SwiftUI opens no window when an accessory app is opened again** from the Finder. Implement
  `applicationShouldHandleReopen` in the delegate. Outside a view, the menu items of SwiftUI (`Cmd+0`,
  `Cmd+,`) can open the window and the settings: `NSMenu.performActionForItem(at:)`.
- **An app that the user keeps in the Dock should stay `.regular`,** or its icon loses the dot of a running
  app. macOS has no call for it: read `persistent-apps` in the preferences of `com.apple.dock` (Mirante
  Pages `DockPins`).
- **Don't give the icon a tooltip.** To show one, macOS brings back an app that was hidden with Cmd+H.

## macOS: windows and activation

- **macOS can refuse to activate an app at its start.** Its window then opens behind the others, also
  with `orderFrontRegardless()`, and without a Dock icon nobody finds it. Give the window the level
  `.floating` until the app is active *(macOS 27.3; AI Account Switch `showInFront`)*.
- **A link brings the app's normal windows forward,** because `open` activates the app about 50 ms before it
  gets the link, and AppKit raises the window that had the keyboard before. Putting it back afterwards
  flashes. In `applicationWillResignActive`, give the keyboard to an invisible window, and set
  `canBecomeKey` to false for the others until the user clicks or opens them. Otherwise AppKit also raises
  one when a panel with the keyboard closes *(macOS 27.3; AI Account Switch `StandardWindow`)*.
- **To bring another app forward,** call `unhide()`, `NSApp.yieldActivation(to:)` and
  `activate(from:options:)`. Only the active app can pass the focus on. It needs macOS 14, and switches
  to the right Space.
- **A permission question of macOS takes the focus from an app without a Dock icon.** After the answer, its
  window was behind the others. Remember the key window before you ask, and show it in front again after
  the answer *(macOS 27.3; AI Account Switch `ControlSetting`)*.
- **Give the window `.moveToActiveSpace`,** so that it opens on the current Space, and test with windows
  on several Spaces. In an app without a Dock icon, such as for a settings window, it can stay. In an
  app with one, set it before showing the window or activating the app, and take it away about 2 s later:
  left on the window, it makes a Dock click and Cmd+Tab move the window too, instead of going to its
  Space as in other apps. Not right after the call, as the app becomes active only later.
- **A click on a notification** activates the app before the app hears of it. Set `.moveToActiveSpace`
  first of all in the handler: it worked up to about 60 ms after the activation, and later macOS had
  already switched to the window's Space *(macOS 27.3; seen with an AppKit test app)*.
- **A colour in a layer doesn't follow dark mode.** A `CGColor` is fixed when it is made. Use an `NSView`
  with `wantsUpdateLayer`, and set the colour in `updateLayer()`.

## SwiftUI in AppKit windows

- **Give a settings page a constant height when its content changes a lot,** and let the details scroll.
  With `NSTabViewController` and `sizingOptions = .preferredContentSize`, a page that grew after a click
  got its window size only at the next change. SwiftUI centred it in the window that was too short, and
  its top went under the toolbar. Simpler pages did follow their height, and the reason for the
  difference isn't known *(macOS 27.3; AI Account Switch `AccountsPage`)*.
- **What opens at the end of a scrolling page can be out of sight.** After a "Remove…" button, scroll to
  the question with a `ScrollViewReader`.
- **Plain buttons get a focus ring when keyboard navigation is on in macOS,** which it isn't by
  default. For rows, use `.focusEffectDisabled()` and show the focus in the background. A click
  doesn't move the focus, so set it with the selection, or another row keeps that background
  *(macOS 27.3; AI Account Switch `AccountRow`)*. To test, turn on Keyboard navigation in System
  Settings, Keyboard.
- **Text fields keep what is typed in `@State`.** Give the form an `.id()` of the item that it edits, or
  the next item shows the old text.
- **An empty text field in a grouped form can't be seen.** Use `.textFieldStyle(.roundedBorder)`.

## Other apps, processes and permissions (macOS)

- **Read `NSWorkspace`'s notifications instead of polling.** `willLaunchApplicationNotification` comes
  before the app's first window. macOS announces neither a new default app nor the start of a menu bar
  app, so look at those once a minute, with a timer tolerance.
- **macOS reuses process IDs.** Keep the start time with the ID, and compare both before acting on a
  process.
- **`createsNewApplicationInstance`** is needed to start a second copy of an app. Otherwise macOS brings
  the running one forward.
- **Ask for permission to send Apple events with `AEDeterminePermissionToAutomateTarget`.** It can also
  check without asking. When it asks, it returns only after the user's answer, so call it on a dispatch
  queue. The app needs `NSAppleEventsUsageDescription`, and the entitlement
  `com.apple.security.automation.apple-events` with the hardened runtime.
- **Blocking system calls don't belong in Swift tasks.** `SecStaticCodeCheckValidity` waits for other
  threads. A few at once took every thread that Swift has for tasks on a Mac with 3 processors, and none
  finished. Run such calls on a dispatch queue of your own, and continue with
  `withCheckedContinuation`.
- **A login item is `SMAppService.mainApp`.** Its status can be `.requiresApproval`: say so, and offer
  `SMAppService.openSystemSettingsLoginItems()`. `register()` can throw then although the item is kept, so
  trust the status and not the error. Read it again when the app becomes active: the user can change it in
  System Settings. A test copy with a data folder of its own must not offer it, because macOS starts the app
  without arguments.
- **Whether macOS started the app at login** is in the launch event, which is there only during
  `applicationDidFinishLaunching`: `NSAppleEventManager.shared().currentAppleEvent`, whose `keyAEPropData` is
  `keyAELaunchedAsLogInItem`. To start without a window, give the SwiftUI scene
  `.defaultLaunchBehavior(.suppressed)` and open the window yourself at any other start.
- **Try a login start without signing out:** start the app with `NSWorkspace.openApplication`, and put an
  `oapp` event with that property into `OpenConfiguration.appleEvent` *(macOS 27.3)*.

## iOS

- **Set the minimum to iOS 17 and build for iPhone and iPad from the first commit**
  (`IPHONEOS_DEPLOYMENT_TARGET = 17.0`, `TARGETED_DEVICE_FAMILY = 1,2`, and `.iOS(.v17)` in the package).
  Xcode's template takes the newest system, and older iPads stay on iPadOS 17. ClassApp Triage started with
  iOS 26 and could not be installed on the device that it was to be tried on.
- **An old device decides the oldest system.** Use `if #available` for what came later, and try the app
  on that device: a simulator with a newer iOS doesn't show its differences.
- **What iOS 17 lacks, and what to use there** (ClassApp Triage `OlderSystems.swift`, `observedValues`):

  | From | Newer | On iOS 17 |
  |---|---|---|
  | iOS 26 | `Observations` | A small `AsyncStream` over `withObservationTracking` |
  | iOS 26 | `glassEffect`, `.buttonStyle(.glass)` | `.background(.regularMaterial, in:)` |
  | iOS 26 | `navigationSubtitle` | Two lines in a `ToolbarItem(placement: .principal)` |
  | iOS 26 | `Button(role: .close)` and `.confirm`, `Button(role:action:)` without a title | A button with a title |
  | iOS 26 | `LabeledContent` with a `LocalizedStringResource` | `LabeledContent { } label: { }` |
  | iOS 18 | `Tab` in a `TabView` | `tabItem` and `tag` |
  | iOS 18 | `Mutex` | `OSAllocatedUnfairLock` |

- **An SF Symbol that the system lacks shows nothing,** and the compiler doesn't say so. iOS 18 renamed
  `doc` to `document`, for example; the old names still work. `name_availability.plist` in
  `/System/Library/CoreServices/CoreGlyphs.bundle/Contents/Resources` has the first system of each symbol, so a
  script can check all names in the code.
- **The system remembers the hidden columns of a split view** in `UserDefaults`, under
  `com.apple.UIKit.UISplitViewController.Root`. Remove that key before a test that opens a window, or the
  sidebar stays hidden because of another test *(iPadOS 27)*.
- **Closing what a split view has open can fail in a narrow window:** the list doesn't come back when the model
  sets `preferredCompactColumn`, such as after a deletion *(iPadOS 17)*. Use a `NavigationStack` there (ClassApp
  Triage `TwoColumns`). Set `columnVisibility` too, or the list can start hidden.
- **Run the unit tests on the old device too** (`-destination 'platform=iOS,id=<device>'`). They need no login, and
  they found both problems above, which newer simulators don't have. Keep the device unlocked.
- **What the simulator can't show:** the camera, the question for the local network, energy use, and
  Vision's face detection, which always fails there *(iOS 27)*. It gives the Keychain and App Groups
  only to a signed app; signing without a certificate (`CODE_SIGN_IDENTITY=-`) is enough.
- **On a busy Mac the simulator kills an app that leaves the screen.** The log says "watchdog provision
  violated". Try again on a quiet Mac before looking for a fault *(iOS 27)*.
- **Local network:**
  - `NSLocalNetworkUsageDescription` is required. Without it, packets are dropped with no error.
  - Until the user answers the question, every connection fails. So try again when the app becomes active,
    and try an address before a name: a name fails only after the time limit *(iPadOS 17)*.
  - Broadcast and multicast need an entitlement that Apple reviews by hand. Ordinary packets to one
    address don't, so CK Karaoke asks each address of the subnet, starting next to its own.
  - `openSettingsURLString` can open another page of Settings, so also write the way in words.
- **A streaming request asks for the server's certificate at the task,** a plain one at the session.
  `URLSession`'s delegate must answer both when the app checks the certificate itself.
- **The Keychain can outlive the app.** At the first start of a new installation, delete what an old one
  left.
- **`NavigationSplitView` lays the list over the details in a window that is too narrow.** The details
  need about 447 points. Use the phone's layout below the sum of both *(iPadOS 27)*.
- **A `List` doesn't say which row is at its top.** To keep the place in a short list, use a `ScrollView`
  (High Raven `KeptScroll`). In a long one, read the system's view behind the `List`: [Long lists](#long-lists).
- **SwiftUI's gestures don't say how many fingers are down.** Use one UIKit gesture recogniser for a
  canvas with drag and pinch (PeopleFace's crop screen).
- **A share sheet needs an anchor on the iPad.** Without `sourceView`, `UIActivityViewController` raises
  an exception there, and not on an iPhone.
- **A share extension gets only about 120 MB of memory.** Copy the files, and never decode a picture in it.
- **An app without scenes doesn't start when built with the iOS 27 SDK.** Declare one in the `Info.plist`.
- **A preview that uses sample data stands in `#if DEBUG`,** or the release build doesn't compile.

## Long lists

Measured with three fast swipes through a list that gets 50 more rows at a time, in a Release build on an
old iPad *(iPadOS 17, built with Xcode 27; KaraokeMachine)*. A hitch is a frame that came too late. Light
rows have no menu, popover, hover effect or tap gesture of their own; their buttons are the same.

| The list | Frames per second | Hitches per second of scrolling |
|---|---|---|
| `LazyVStack` with `scrollPosition(id:)` in an `@Observable` model | 10 | 647 ms |
| the same, with the place in an object that nothing observes | 47 | 135 ms |
| the same, without `scrollPosition(id:)` | 52 | 52 ms |
| the first one, with light rows | 20 | 605 ms |
| `List` with the full rows | 56 | 54 ms |
| `List` with light rows | 55 | 0 ms |

- **Use a `List` for a list that can get long.** Apple's own list reuses its rows, and was nearly smooth
  here even with rows that were too heavy for the `LazyVStack`.
- **Make each element of a `ForEach` in a `List` exactly one view,** such as a `VStack` around it. With a bare `if`
  or `switch`, the list builds every loaded row to count them, again with each page. The hitches then grew
  from 24 to 237 ms per second within seven rounds of swipes, and stayed below 92 ms with the stack.
- **Never bind `scrollPosition(id:)` to something that a view observes.** It changes with every row that
  passes the top, and each change updates the whole screen. The first row of the table is that fault. A
  profile hides it: the setter itself took 6% of the time, and SwiftUI's own code nearly all the rest.
- **Give the list one popover or sheet, and not one to each row.** The same holds for `Menu` and
  `contextMenu`: each row pays for them while it scrolls in, although nobody opens them.
- **Measure on the oldest device, in a Release build.** The tests in the simulator were green, and nobody saw
  the fault there: it runs on the Mac's processor.
- **Measure far down the list too,** with seven rounds or more. Three rounds didn't show a fault that grows with
  the number of loaded rows.
- **Compare versions in one build:** choose the version by an environment variable that the UI test sets with
  `launchEnvironment`, and measure each with `XCTOSSignpostMetric.scrollingAndDecelerationMetric`. It
  reports the frame rate and the hitches.
- **Keep the place in a `List` by reading the system's own view:** a `UICollectionView` on iOS, an `NSTableView`
  on macOS. An invisible view in the first row finds it among its superviews. Ask it for the top row only
  about 400 ms after the last move, and let no view observe the answer (KaraokeMachine `ListScroll.swift`).
- **Repeat the jump to a row until it is there.** The height of a row is a guess until it is drawn. Call
  `scrollToItem` and `layoutIfNeeded` until the row's distance to the top is 0. Compare that distance and
  never `contentOffset`, which changes when rows above are measured. Look again for half a second
  after that: the next page can still correct the heights above the row.
- **Read the words of the rows once for the whole list** when they come from Rust or Go, and not in each row.
- **Handle the arrow keys yourself with `List(selection:)` on macOS.** The system's list can leave the selected
  row half under the edge.
- **Scroll to a kept row only after rows are on the screen.** A `LazyVStack` that has drawn none guesses how
  high they are, and stopped up to 40 rows away while the binding named the right row *(iOS 27)*. Don't hide
  the list without a time limit until then: with the largest text, what stands above the rows can fill the
  screen, and no row ever appears.
- **Use one `ForEach` for all kinds of rows in a `LazyVStack`.** It takes two rows with the same id for one
  row, also from two loops, and goes on drawing the first.

## UI tests on a device

- **"Lost connection to testmanagerd" at the start of a test** can be Xcode's screen recording, which
  iPadOS 17 can't do for Xcode 27. The crash report of `testmanagerd` on the device names
  `ScreenRecordingProvider`. Set `preferredScreenCaptureFormat: screenshots` in the scheme's `test:` block
  (XcodeGen).
- **Let a test hold a row until it lifts before it drags.** The first drag after the device's start took up to
  1.2 s to begin, and the test's finger was up again by then *(iOS 27 simulator)*.
- **A `Toggle`, or a button with the trait `.isToggle`, is a switch for XCUITest** and not a button. Its state is
  in `value` ("0" or "1"); `isSelected` stays false.
- **Wait for the scene and the list, and not for a fixed time,** in tests that open a window.
- **Run the accessibility audit on an iPad too.** It found a popover there that was cut off, which the iPhone
  doesn't show. A popover picks its side by its first height, so give content that loads later a height from
  the start *(iOS 27 simulator)*.
- **Read a profile without Instruments:** `xcrun xctrace record --template 'Time Profiler' --device <id>
  --attach <process>`, then `xctrace export --xpath` with the table `time-profile`. A UI test's own reading of
  the screen is part of it, here 17%.

## Go or Rust inside a Swift app

- **Build one library for devices and one for the simulator,** and join them with
  `xcodebuild -create-xcframework`. Both are arm64. In Go, only clang's `-target` tells them apart; Rust
  has a target for each. A Mac app needs no xcframework, but XcodeGen then needs `LIBRARY_SEARCH_PATHS`.
- **Put UniFFI's Swift code in a target of its own in the Swift 5 mode.** The code that it generates for
  async functions does not conform to Swift 6. The app itself can stay in Swift 6.
- **Copy a string from Swift as soon as the call begins.** `withCString` frees it when the call returns.
  A Go closure that reads it later gets freed memory, which the simulator can hide.
- **Name the libraries that Go links by itself** in the project: `CoreFoundation`, `Security` and
  `-lresolv`. A Go archive doesn't carry them.
- **Go copies the environment before any Swift runs.** What Swift sets with `setenv` is visible only
  through C's `getenv`. iOS also gives Go no time zones, so pass the offset yourself.

## App icon

- **One Icon Composer document (`AppIcon.icon`) is enough.** Xcode makes the layered icon from it, and
  the `.icns` for macOS 14 and 15 *(Xcode 27)*.
- **The `.icns` fills the inside of stroked lines,** although Icon Composer's preview is right. Draw the
  layers as filled outlines.
- **In dark mode, a white layer without its own fill takes the background colour.** Set the fill for each
  appearance in `icon.json`, and check with `ictool`.

## Signing, release and updates (macOS)

Working example: AI Account Switch `scripts/release-macos.sh`.

- **Tell about a new version with [`update-check`](../swift/update-check/README.md)** and let the user
  install it. It needs no keys, no framework to sign and no installer to test. AI Account Switch used
  Sparkle until 0.2.0 and then changed to this. Its `Updates` keeps the last manifest, so that a version
  stays known after a new start. The lessons about Sparkle below are for an app that must update itself;
  their scripts, `make-appcast.sh` and `test-update.sh`, are in AI Account Switch's tag `v0.2.0`.

- **Hardened runtime only with a Developer ID.** An app that is signed ad hoc and has the hardened runtime
  can't load a framework such as Sparkle.
- **Sign from the inside out,** each program in `Sparkle.framework` first, and never with `--deep`. Keep
  the entitlements of `Downloader.xpc`.
- **Check keys, identity and notary credentials before the build,** not after it.
- **Read the status of `notarytool`.** It can exit with 0 for a rejected file. Try `stapler` again when it
  fails, as Apple's server sometimes drops the connection.
- **Staple first, then sign the disk image for Sparkle.** Stapling changes the file.
- **`generate_appcast` only warns when the key is wrong,** and writes the update without a signature.
  Check the result.
- **Sparkle compares `CFBundleVersion`,** so that must grow with each release. The number of commits does.
- **An app without a Dock icon shows a scheduled update in its menu bar,** through Sparkle's user driver
  delegate. Sparkle's own window would open behind the other apps.
- **Test an update between two test builds,** with a throwaway key, a feed on `http://localhost` and a
  bundle ID of their own. Otherwise they share Sparkle's settings with the installed app. Sparkle starts
  the new version without arguments, so a test build must be a demo by default.
- **A stable signature keeps permissions.** With ad hoc signing, macOS can take each build for a new app
  and ask again.
