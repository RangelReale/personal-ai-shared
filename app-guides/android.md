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
