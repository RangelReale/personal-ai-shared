/// Tells an app when a newer release is out, from the `update.json` manifest that
/// personal-ai-rules releases attach. Notify-only and without UI: the app shows its own notice.
/// The contract, shared with the other languages, is `spec/update-check/README.md`.
///
/// ```dart
/// import 'package:update_check/update_check.dart';
///
/// final options = UpdateCheckOptions(
///   appName: 'myapp',
///   currentVersion: '1.2.0',
///   manifestUrl: manifestUrl('owner', 'myapp'),
/// );
/// final result = await check(options, const UpdateCheckState(), Trigger.automatic);
/// // persist result.state
/// if (result.outcome case UpdateAvailable(:final update)) {
///   print('${update.version} is out: ${update.downloadUrl}');
/// }
/// ```
library;

export 'src/core.dart';
export 'src/http.dart' show UpdateCheckOptions, check;
export 'src/version.dart' show compareVersions, isValidVersion;
