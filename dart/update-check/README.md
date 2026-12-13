# update-check (Dart / Flutter)

Tells an app when a newer release is out, from the `update.json` its releases attach. The
contract is [`spec/update-check`](../../spec/update-check/README.md); this package implements it.

```yaml
dependencies:
  update_check:
    git:
      url: https://github.com/RangelReale/personal-ai-shared.git
      path: dart/update-check
      ref: v0.3.0
```

- Pure Dart, no dependencies: `check()` fetches with `dart:io`'s `HttpClient`, so it works in
  Flutter on Android, iOS, macOS, Windows and Linux (not on the web). It is async and never
  throws; failures come back as `Failed` and are logged with `dart:developer`.
- The package stores nothing: the app persists `UpdateCheckState` (`enabled`, `lastCheck`,
  `skippedVersion`) and saves the state each check returns.
- `UpdatePlatform.current()` is the running system (`Platform.operatingSystem` and
  `Abi.current()`), so an Android or iOS build picks the release's `android` or `ios` download.
- The app needs network access: on Android the `INTERNET` permission in the main manifest, on
  macOS the `com.apple.security.network.client` entitlement.

```dart
import 'package:update_check/update_check.dart';

final options = UpdateCheckOptions(
  appName: 'myapp',
  currentVersion: '1.2.0', // package_info_plus, or a constant the release checks
  manifestUrl: manifestUrl('owner', 'myapp'),
);
final state = const UpdateCheckState(); // load it from the app's settings
final result = await check(options, state, Trigger.automatic);
// save result.state
if (result.outcome case UpdateAvailable(:final update)) {
  // Offer update.downloadUrl (this platform's download, else the release page),
  // "Skip this version" (skippedVersion: update.version) and "Later".
}
```

Checks, in `dart/update-check`: `dart format --set-exit-if-changed lib test`, `dart analyze`,
`dart test` (the spec vectors and `check()` against a local server).
