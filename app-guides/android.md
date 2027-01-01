# Android apps (Kotlin, Gradle)

Lessons on top of the `personal-rules:android` skill, which has the project setup, the checks and the releases.

## Versions

**There is one set of versions for every app.** A new app starts with it. An existing app may stay on its
older versions, and moves when the user asks for it: do not move it, or press for it, during other work.

The set was tested as a whole: each version of the Android Gradle Plugin (AGP) needs certain versions of
Gradle, and Compose needs a certain Android SDK. A lesson learned in one app then holds in the others.

| What | Version | Where |
|---|---|---|
| Gradle | 9.9.4 | `gradle/wrapper/gradle-wrapper.properties` |
| AGP | 9.5.3 | `agp` in `gradle/libs.versions.toml` |
| Kotlin, with its Compose compiler | 2.5.0 | `kotlin` in `gradle/libs.versions.toml` |
| Compose BOM | 2026.09.00 | `composeBom` in `gradle/libs.versions.toml` |
| `compileSdk` | 37 | `app/build.gradle.kts` |
| `targetSdk` | 36 | `app/build.gradle.kts` |
| NDK, only in apps with native code | 28.2.13676358 | `ndkVersion` in `app/build.gradle.kts` |

- **An app that needs a feature of a newer version may use that one.** Say which feature in a comment
  beside the version. It goes back to the set once the set has caught up.
- **`targetSdk` is 36, the most common one now.** Google Play asks for it since 2026-08-31, and in a sample
  of 145 apps from there, 68 targeted 36 and 38 targeted 37 (2026-12-31). It changes how Android treats
  the app, so test the screens after raising it. Never lower it in an app that already targets 37.
- **`compileSdk` is 37 because this Compose does not build with less.** It only says which Android functions
  the code can name. The app still runs on every phone from its `minSdk` on.
- **Compose stays at 2026.09.00** because later ones ask for Android SDK 37.1.
- **Each version of Gradle or of the NDK takes space of its own:** often more than 1 GB of caches for
  Gradle, and 2.8 GB for the NDK. That is why a second one is not worth it.
- **Raise a version here first,** once one small app passes its full checks with the whole set.

## Moving an app to the set

Make it a change of its own, never a side effect of other work.

1. In `gradle/wrapper/gradle-wrapper.properties`, set the version in `distributionUrl`.
2. Run the command below. It writes the checksum, and the wrapper files that belong to the version.
3. Set the other versions, run the app's full checks, and look at its screens: a newer Compose can
   move or resize things.

```sh
./gradlew wrapper --gradle-version 9.9.4 --distribution-type bin \
  --gradle-distribution-sha256-sum b2e9488498a2495d12f499d55c9a16fc48b1961ef051d384e13276e333de9f9b
```

- **The checksum comes from Gradle's own list**, `https://services.gradle.org/versions/all`. The
  wrapper then refuses a download that is not that file.
- **Always run `./gradlew`, never a `gradle` installed on the computer.** That one has a version of
  its own, and leaves caches for it.

What changed in an app that moved from Gradle 9.6.0, AGP 9.4.1, Kotlin 2.2.10 and Compose 2024.12.01:

- **Outlined buttons turn gray** *(Material 3 1.4 and later)*: their text and icons no longer have the theme's
  primary color, and their border is fainter. To keep the old look, give `OutlinedButton` its `colors` and
  `border`, in one function for the whole app (TLPT Clock's `ui/AccentOutlinedButton.kt`).
- **`createComposeRule` of the Compose tests is deprecated.** It still works. The one that replaces it, in the
  package `junit4.v2`, starts coroutines later, so a test may need to wait for them.
- **The opt-outs `android.builtInKotlin=false` and `android.newDsl=false` can go.** With them go the plugin
  `org.jetbrains.kotlin.android` and `kotlinOptions`: use `kotlin { compilerOptions { … } }`.

## Screens in Compose

Seen with Compose BOM 2026.09.00 (Material 3 1.5.0) on Android 17.

- **A round icon button has a fixed size in `dp`. Text and buttons with words grow with the system's text
  size.** Buttons that grow too push the words of each row away, and fewer rows fit on the screen.
- **Check every screen at a text size of 1.3, not only at 1.0 and 2.0.** A line that just fits at 1.0
  breaks there, and 2.0 often has a layout of its own that hides it. For an emulator:
  `adb -s <device> shell settings put system font_scale 1.3`.
- **No `LargeTopAppBar` on a screen that a tab at the bottom opens.** It leaves an empty area above a large
  title, and the tab says the name already. Without a bar, set `paneTitle` in the `semantics` of the screen, so that
  TalkBack still says the name.
- **The standard tabs and outlined fields alone make an app look like any other.** A filled track for the tabs,
  and filled, rounded fields in the app's own colors, are enough to change that.
- **Small controls need room around them.** Google's accessibility check wants 48 dp for each control. Between two
  smaller ones that stand above each other, leave half of what each lacks: a control of 36 dp and one of 32 dp
  need 6 + 8 = 14 dp. Test a phone and a tablet, as one can pass where the other fails.
- **An action that people must not start by accident gets no menu on each row.** A ⋯ beside the main button is
  easy to hit instead of it. One ⋯ above the list, off at first, can show the extra buttons on all rows.
- **Call `clearFocus()` when somebody presses Return in a search or address field.** The keyboard covers the
  answer otherwise.
- **`LazyColumn` follows its first visible row.** When a change moves that row to another place, the list
  scrolls after it. Call `requestScrollToItem` with the present position before the change.
- **In a long list, nothing outside the rows may read a value that changes with every row that goes by.** Read the
  scroll state in a `snapshotFlow`, not in the composition. The same mistake made a list slow in SwiftUI (see
  *Long lists* in [`swift.md`](swift.md)); on Android it was avoided, and a long
  list scrolled well on a phone *(Android 17)*. Nobody measured the frame rate.

## Builds for a person's phone

- **Install the release build, not the debug one.** It runs as people will get it, and has no test pages in it.
- **Without a release key, let the release build use the computer's debug key.** It then installs over a debug
  build with `adb install -r` and keeps the app's data. A build with another key does not: it needs an
  uninstall first, which deletes the data.
- **A test page in the debug build gets no `LAUNCHER` intent filter.** Its second icon looks like another app,
  and uninstalling that one removes the real app too. Start the page with `adb shell am start`.
- **Test the release build on an emulator before it goes to a person.** What R8 removes by mistake shows only while
  the app runs. A Gradle property that gives the debug build the release's R8 rules lets the usual tests find it.
- **With native code, build it and the app in one step.** `assembleRelease` alone packs the library that was
  built last, which can be an older one.

## UI tests in Compose

- **The test clock stands still while nothing on the screen moves.** For something that happens after a time, such
  as a panel that closes by itself, move it with `mainClock.advanceTimeBy`.
- **Press the keyboard's own key to end typing in a test.** A screen that moves as the keyboard opens
  makes a tap miss.
- **To test dragging a row, use the distance between two rows**, not the height of one: the gap counts too.
- **After `adb install -r`, Android can start the last activity again without its extras.** Start it anew before
  a test or a picture that needs them.
