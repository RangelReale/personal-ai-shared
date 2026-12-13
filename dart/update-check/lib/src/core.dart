import 'dart:convert';
import 'dart:developer' as developer;
import 'dart:ffi' show Abi;
import 'dart:io' show Platform;

import 'version.dart';

/// How often an automatic check may fetch.
const throttle = Duration(hours: 24);

/// What the app persists between runs (shared preferences, a config file); the package takes it
/// and returns the new state, and never stores anything itself.
class UpdateCheckState {
  const UpdateCheckState({
    this.enabled = true,
    this.lastCheck,
    this.skippedVersion,
  });

  /// Automatic checks on or off; a manual check ignores it.
  final bool enabled;

  /// When a manifest was last read; `null` = never.
  final DateTime? lastCheck;

  /// A version the user chose to skip.
  final String? skippedVersion;

  UpdateCheckState copyWith({
    bool? enabled,
    DateTime? lastCheck,
    String? skippedVersion,
  }) =>
      UpdateCheckState(
        enabled: enabled ?? this.enabled,
        lastCheck: lastCheck ?? this.lastCheck,
        skippedVersion: skippedVersion ?? this.skippedVersion,
      );

  @override
  bool operator ==(Object other) =>
      other is UpdateCheckState &&
      other.enabled == enabled &&
      other.lastCheck == lastCheck &&
      other.skippedVersion == skippedVersion;

  @override
  int get hashCode => Object.hash(enabled, lastCheck, skippedVersion);

  @override
  String toString() =>
      'UpdateCheckState(enabled: $enabled, lastCheck: $lastCheck, '
      'skippedVersion: $skippedVersion)';
}

/// Why a check runs.
enum Trigger {
  /// At start-up or on a timer: throttled to once in 24 h, honours `enabled` and the skip.
  automatic,

  /// The user asked: always runs, ignores `enabled` and `skippedVersion`.
  manual,
}

/// The running system, in the manifest's vocabulary.
class UpdatePlatform {
  const UpdatePlatform(this.os, this.arch);

  /// The system this code runs on: `os` from [Platform.operatingSystem] (`windows`, `macos`,
  /// `linux`, `android`, `ios`), `arch` from [Abi.current] (`x86_64`, `aarch64`, `x86`, or
  /// the ABI's own name for others).
  factory UpdatePlatform.current() =>
      UpdatePlatform(Platform.operatingSystem, _arch(Abi.current()));

  /// `windows`, `macos`, `linux`, `android` or `ios`.
  final String os;

  /// `x86_64`, `aarch64`, `x86` or `universal`.
  final String arch;

  static String _arch(Abi abi) {
    // Abi.toString() is `<os>_<arch>`, for example `windows_x64` or `android_arm64`.
    final name = abi.toString();
    final arch = name.substring(name.indexOf('_') + 1);
    return switch (arch) {
      'x64' => 'x86_64',
      'arm64' => 'aarch64',
      'ia32' => 'x86',
      _ => arch,
    };
  }

  @override
  bool operator ==(Object other) =>
      other is UpdatePlatform && other.os == os && other.arch == arch;

  @override
  int get hashCode => Object.hash(os, arch);

  @override
  String toString() => '$os-$arch';
}

/// One download from the manifest's assets.
class UpdateAsset {
  const UpdateAsset({
    required this.key,
    required this.url,
    this.name = '',
    this.size,
    this.sha256 = '',
  });

  /// The assets key it came from, for example `windows-x86_64`.
  final String key;

  /// File name; may be empty.
  final String name;

  /// Always an absolute `http` or `https` URL.
  final String url;

  /// Bytes, when given.
  final int? size;

  /// Lower-case hex; may be empty.
  final String sha256;
}

/// What a release says about itself (`update.json`, schema 1).
class UpdateManifest {
  const UpdateManifest({
    required this.version,
    required this.url,
    this.tag = '',
    this.published,
    this.notes = '',
    this.assets = const {},
  });

  /// The release's version.
  final String version;

  /// The release's tag; may be empty.
  final String tag;

  /// ISO 8601 UTC, as written; `null` when not given.
  final String? published;

  /// Markdown; empty when GitHub generated the notes (link [url] instead).
  final String notes;

  /// The release page.
  final String url;

  /// Downloads by platform key.
  final Map<String, UpdateAsset> assets;
}

/// A newer version the app should tell the user about.
class Update {
  const Update({
    required this.version,
    required this.url,
    this.notes = '',
    this.published,
    this.asset,
  });

  /// The new version.
  final String version;

  /// Its notes, Markdown; may be empty.
  final String notes;

  /// ISO 8601 UTC, as written; `null` when not given.
  final String? published;

  /// The release page.
  final String url;

  /// The download for this platform, if the release has one.
  final UpdateAsset? asset;

  /// The download for this platform, else the release page.
  String get downloadUrl => asset?.url ?? url;
}

/// Why a check failed. Log it; never show it.
sealed class UpdateCheckError implements Exception {
  const UpdateCheckError(this.message);

  final String message;
}

/// Offline, timeout, HTTP status other than 2xx, too large.
class FetchError extends UpdateCheckError {
  const FetchError(super.message);

  @override
  String toString() => 'fetching the manifest failed: $message';
}

/// Not a schema 1 manifest.
class ManifestError extends UpdateCheckError {
  const ManifestError(super.message);

  @override
  String toString() => 'bad manifest: $message';
}

/// How a check ended. Everything but [UpdateAvailable] means "no update".
sealed class Outcome {
  const Outcome();
}

/// Throttled or disabled: nothing was fetched.
class NotDue extends Outcome {
  const NotDue();
}

/// See the error; never show it.
class Failed extends Outcome {
  const Failed(this.error);

  final UpdateCheckError error;
}

/// Read the manifest; nothing newer (or the newer one is skipped).
class UpToDate extends Outcome {
  const UpToDate();
}

/// Tell the user.
class UpdateAvailable extends Outcome {
  const UpdateAvailable(this.update);

  final Update update;
}

/// A check's outcome and the state to persist.
class CheckResult {
  const CheckResult(this.outcome, this.state);

  /// How it ended.
  final Outcome outcome;

  /// The state to persist: `lastCheck` is set after a manifest was read.
  final UpdateCheckState state;
}

/// Reads `update.json`; throws [ManifestError] when it is not a schema 1 manifest.
UpdateManifest parseManifest(String json) {
  final Object? root;
  try {
    root = jsonDecode(json);
  } on FormatException catch (e) {
    throw ManifestError('not JSON: ${e.message}');
  }
  if (root is! Map<String, Object?>) {
    throw const ManifestError('not a JSON object');
  }
  final schema = root['schema'];
  if (schema is! int || schema != 1) {
    throw const ManifestError('unsupported schema');
  }
  final version = root['version'];
  if (version is! String || !isValidVersion(version)) {
    throw const ManifestError('missing or invalid version');
  }
  final url = _httpUrl(root['url']);
  if (url == null) throw const ManifestError('missing or invalid url');
  String text(Object? v) => v is String ? v : '';

  final assets = <String, UpdateAsset>{};
  final list = root['assets'];
  if (list is Map<String, Object?>) {
    for (final MapEntry(:key, :value) in list.entries) {
      if (value is! Map<String, Object?>) continue;
      final assetUrl = _httpUrl(value['url']);
      if (assetUrl == null) continue;
      final size = value['size'];
      assets[key] = UpdateAsset(
        key: key,
        name: text(value['name']),
        url: assetUrl,
        size: size is int && size >= 0 ? size : null,
        sha256: text(value['sha256']).toLowerCase(),
      );
    }
  }

  final published = root['published'];
  return UpdateManifest(
    version: version,
    tag: text(root['tag']),
    published: published is String ? published : null,
    notes: text(root['notes']),
    url: url,
    assets: assets,
  );
}

/// An absolute `http` or `https` URL with a host, or `null`.
String? _httpUrl(Object? value) {
  if (value is! String) return null;
  if (value.runes.any((c) => c <= 0x20 || c == 0x7f)) return null;
  final Uri uri;
  try {
    uri = Uri.parse(value);
  } on FormatException {
    return null;
  }
  final scheme = uri.scheme.toLowerCase();
  if ((scheme != 'http' && scheme != 'https') || uri.host.isEmpty) return null;
  return value;
}

/// The asset for a platform: `<os>-<arch>`, then `macos-universal` on macOS, then `<os>`.
UpdateAsset? findAsset(UpdateManifest manifest, UpdatePlatform platform) {
  final keys = [
    '${platform.os}-${platform.arch}',
    if (platform.os == 'macos') 'macos-universal',
    platform.os,
  ];
  for (final key in keys) {
    final asset = manifest.assets[key];
    if (asset != null) return asset;
  }
  return null;
}

/// Whether a check should fetch at all (24 h throttle, `enabled`, manual bypass).
bool isDue(UpdateCheckState state, DateTime now, Trigger trigger) {
  if (trigger == Trigger.manual) return true;
  if (!state.enabled) return false;
  final last = state.lastCheck;
  if (last == null) return true;
  // A last check later than now means the clock moved back.
  final since = now.difference(last);
  return since.isNegative || since >= throttle;
}

/// The update to show for a read manifest, or `null` (not newer, skipped, invalid current).
Update? evaluate(
  UpdateManifest manifest,
  String currentVersion,
  UpdateCheckState state,
  Trigger trigger,
  UpdatePlatform platform,
) {
  final newer = compareVersions(manifest.version, currentVersion);
  if (newer == null) {
    developer.log(
      'cannot compare versions ${manifest.version} and $currentVersion',
      name: 'update_check',
    );
    return null;
  }
  if (newer <= 0) return null;
  final skipped = state.skippedVersion;
  if (trigger == Trigger.automatic && skipped != null && skipped.isNotEmpty) {
    final c = compareVersions(manifest.version, skipped);
    if (c != null && c <= 0) {
      developer.log('version ${manifest.version} is skipped',
          name: 'update_check');
      return null;
    }
  }
  return Update(
    version: manifest.version,
    notes: manifest.notes,
    published: manifest.published,
    url: manifest.url,
    asset: findAsset(manifest, platform),
  );
}

/// `https://github.com/<owner>/<repo>/releases/latest/download/update.json`
String manifestUrl(String owner, String repo) =>
    'https://github.com/$owner/$repo/releases/latest/download/update.json';
