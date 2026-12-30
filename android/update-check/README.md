# update-check (Android / Kotlin)

Tells an app when a newer release is out, from the `update.json` its releases attach. The
contract is [`spec/update-check`](../../spec/update-check/README.md); this module implements it.

```kotlin
// settings.gradle.kts
dependencyResolutionManagement {
    repositories { maven("https://jitpack.io") }
}
// app/build.gradle.kts
dependencies {
    implementation("com.github.RangelReale.personal-ai-shared:update-check:v0.6.0")
}
```

- Android 8 (API 26) or later. The only dependency is the Kotlin standard library: JSON is Android's
  `org.json`, and `check()` fetches with `HttpURLConnection`.
- `check()` blocks, so call it on a background thread. It never throws: a failure comes back as
  `CheckOutcome.Failed` and is written to Android's log.
- The module stores nothing: the app keeps `UpdateCheckState` (`enabled`, `lastCheck`,
  `skippedVersion`) and saves the state each check returns.
- `UpdatePlatform.current()` is `android` and the device's first ABI, so a check picks the release's
  `android` download.
- The app needs the `INTERNET` permission in its manifest to use `check()`.

```kotlin
import com.rangelreale.updatecheck.*

val options = UpdateCheckOptions(
    appName = "myapp",
    currentVersion = BuildConfig.VERSION_NAME,
    manifestUrl = manifestUrl("owner", "myapp"),
)
val state = UpdateCheckState() // load it from the app's settings
val result = check(options, state, Trigger.AUTOMATIC) // on a background thread
// save result.state
when (val outcome = result.outcome) {
    is CheckOutcome.UpdateAvailable -> {
        // Offer outcome.update.downloadUrl (this platform's download, else the release page),
        // "Skip this version" (skippedVersion = outcome.update.version) and "Later".
    }
    else -> Unit // no update
}
```

## Without a check

These functions use no network and work alone, for an app that fetches manifests itself:

- `parseManifest(json)` reads a manifest, or throws `ManifestException`.
- `compareVersions(a, b)` compares two versions; `null` when either is invalid. `isValidVersion(version)`
  checks one.
- `findAsset(manifest, platform)` picks the download for an `os` and `arch`. `manifest.assets` has
  them all, by key.
- `UpdateAsset.packageName` is the Android package name, when the manifest has `package`.

In an app's own JVM unit tests, `parseManifest` needs a real `org.json`, because the Android SDK only
has stubs there. Add `testImplementation("com.vaadin.external.google:android-json:0.0.20131108.vaadin1")`,
which is Android's own code, or run the test with Robolectric.

## Checks

In `android/`: `./gradlew testDebugUnitTest lintDebug assembleDebug` (the spec vectors, and `check()`
against a local server).
