# app-guides

What I learned building one kind of app, written down so the next app of that kind starts with it.
Agents: read the guide for the kind of app you are building or changing, before writing code.

| Guide | For |
|---|---|
| [`android.md`](android.md) | Android apps in Kotlin, built with Gradle |
| [`qt6.md`](qt6.md) | Qt 6 Widgets desktop apps for Windows and macOS, tray apps above all |
| [`swift.md`](swift.md) | Swift apps for macOS (AppKit and SwiftUI, menu bar apps above all) and iOS |

## Rules

- **Only what the general rules lack.** The `personal-rules` plugin and its language skills
  (toolchain, layout, build, tests, packaging, releases) are not repeated here. A guide holds the
  lessons a project had to learn on top of them.
- **Each lesson says why**, in a line: the symptom it fixes, so a later Qt or OS version can be
  checked against it.
- **Point at a working example** (a file in one of my app repositories) instead of
  pasting long code.
- Add a lesson to the guide in the same change that learns it.

## Author

Rangel Reale <realerangel@gmail.com>
