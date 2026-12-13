import 'dart:async';
import 'dart:convert';
import 'dart:developer' as developer;
import 'dart:io';
import 'dart:typed_data' show BytesBuilder;

import 'core.dart';

/// What a check needs to know about the app.
class UpdateCheckOptions {
  /// The defaults of the contract: 15 s timeout, 1 MiB limit, this platform.
  const UpdateCheckOptions({
    required this.appName,
    required this.currentVersion,
    required this.manifestUrl,
    this.timeout = const Duration(seconds: 15),
    this.maxSize = 1024 * 1024,
    this.platform,
  });

  /// For the User-Agent: `<appName>/<currentVersion>`.
  final String appName;

  /// The running version, semver.
  final String currentVersion;

  /// `manifestUrl(owner, repo)`, or a `file://` or local URL in tests.
  final String manifestUrl;

  /// The whole request, redirects included.
  final Duration timeout;

  /// Bytes; a larger manifest fails the check.
  final int maxSize;

  /// The platform whose download to pick; `null` = [UpdatePlatform.current].
  final UpdatePlatform? platform;
}

/// Runs a check now; never throws. Persist the returned state.
Future<CheckResult> check(
  UpdateCheckOptions options,
  UpdateCheckState state,
  Trigger trigger, {
  DateTime? now,
}) async {
  now ??= DateTime.now().toUtc();
  if (!isDue(state, now, trigger)) return CheckResult(const NotDue(), state);
  final UpdateManifest manifest;
  try {
    manifest = parseManifest(await _fetch(options));
  } on UpdateCheckError catch (e) {
    developer.log('update check of ${options.manifestUrl}: $e',
        name: 'update_check');
    return CheckResult(Failed(e), state);
  }
  final newState = state.copyWith(lastCheck: now);
  final update = evaluate(
    manifest,
    options.currentVersion,
    state,
    trigger,
    options.platform ?? UpdatePlatform.current(),
  );
  return CheckResult(
    update == null ? const UpToDate() : UpdateAvailable(update),
    newState,
  );
}

Future<String> _fetch(UpdateCheckOptions options) async {
  final Uri uri;
  try {
    uri = Uri.parse(options.manifestUrl);
  } on FormatException catch (e) {
    throw FetchError('bad manifest URL: ${e.message}');
  }
  try {
    final bytes = uri.scheme == 'file'
        ? await _readFile(uri, options.maxSize)
        : await _get(uri, options);
    return utf8.decode(bytes);
  } on UpdateCheckError {
    rethrow;
  } on TimeoutException {
    throw FetchError('timed out after ${options.timeout.inSeconds} s');
  } catch (e) {
    // SocketException, HttpException, HandshakeException, FormatException (not UTF-8), ...
    throw FetchError('$e');
  }
}

Future<List<int>> _readFile(Uri uri, int maxSize) async {
  final file = File.fromUri(uri);
  if (await file.length() > maxSize) {
    throw const FetchError('the manifest is too large');
  }
  return file.readAsBytes();
}

Future<List<int>> _get(Uri uri, UpdateCheckOptions options) async {
  final client = HttpClient()
    ..userAgent = '${options.appName}/${options.currentVersion}'
    ..connectionTimeout = options.timeout;
  try {
    return await _request(client, uri, options.maxSize)
        .timeout(options.timeout);
  } finally {
    // Also aborts a request the timeout left running.
    client.close(force: true);
  }
}

Future<List<int>> _request(HttpClient client, Uri uri, int maxSize) async {
  // GET follows redirects (GitHub answers with one to its CDN).
  final request = await client.getUrl(uri);
  final response = await request.close();
  if (response.statusCode < 200 || response.statusCode > 299) {
    throw FetchError('HTTP ${response.statusCode}');
  }
  if (response.contentLength > maxSize) {
    throw const FetchError('the manifest is too large');
  }
  final body = BytesBuilder(copy: false);
  await for (final chunk in response) {
    body.add(chunk);
    if (body.length > maxSize) {
      throw const FetchError('the manifest is too large');
    }
  }
  return body.takeBytes();
}
