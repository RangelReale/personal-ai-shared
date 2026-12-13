// check() against a local HTTP server.

import 'dart:convert';
import 'dart:io';

import 'package:test/test.dart';
import 'package:update_check/update_check.dart';

const manifest = {
  'schema': 1,
  'version': '1.3.0',
  'tag': 'v1.3.0',
  'notes': 'New.',
  'url': 'https://e.com/r/v1.3.0',
  'assets': {
    'windows-x86_64': {
      'name': 'app.exe',
      'url': 'https://e.com/w.exe',
      'size': 3
    },
  },
};

final now = DateTime.utc(2026, 11, 28, 12);

const windows = UpdatePlatform('windows', 'x86_64');

late HttpServer server;
String userAgent = '';

String url(String path) => 'http://127.0.0.1:${server.port}$path';

UpdateCheckOptions options(String url, {String current = '1.2.0'}) =>
    UpdateCheckOptions(
      appName: 'app',
      currentVersion: current,
      manifestUrl: url,
      timeout: const Duration(seconds: 2),
      maxSize: 4096,
      platform: windows,
    );

void main() {
  setUp(() async {
    server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    server.listen((request) async {
      userAgent = request.headers.value(HttpHeaders.userAgentHeader) ?? '';
      final res = request.response;
      switch (request.uri.path) {
        case '/update.json':
          res.headers.contentType = ContentType.json;
          res.write(jsonEncode(manifest));
        case '/redirect':
          res.statusCode = HttpStatus.found;
          res.headers.set(HttpHeaders.locationHeader, url('/update.json'));
        case '/not-json':
          res.write('<html>');
        case '/schema-2':
          res.write(jsonEncode({...manifest, 'schema': 2}));
        case '/large':
          res.write(' ' * 5000);
        case '/slow':
          await Future<void>.delayed(const Duration(seconds: 5));
          res.write(jsonEncode(manifest));
        default:
          res.statusCode = HttpStatus.notFound;
      }
      await res.close();
    });
  });

  tearDown(() => server.close(force: true));

  test('finds an update and sets last_check', () async {
    final r = await check(options(url('/update.json')),
        const UpdateCheckState(), Trigger.automatic,
        now: now);
    final outcome = r.outcome as UpdateAvailable;
    expect(outcome.update.version, '1.3.0');
    expect(outcome.update.notes, 'New.');
    expect(outcome.update.asset?.key, 'windows-x86_64');
    expect(outcome.update.downloadUrl, 'https://e.com/w.exe');
    expect(r.state.lastCheck, now);
    expect(userAgent, 'app/1.2.0');
  });

  test('follows a redirect', () async {
    final r = await check(
        options(url('/redirect')), const UpdateCheckState(), Trigger.automatic,
        now: now);
    expect(r.outcome, isA<UpdateAvailable>());
  });

  test('up to date still sets last_check', () async {
    final r = await check(
      options(url('/update.json'), current: '1.3.0'),
      const UpdateCheckState(),
      Trigger.automatic,
      now: now,
    );
    expect(r.outcome, isA<UpToDate>());
    expect(r.state.lastCheck, now);
  });

  test('skipped version is up to date unless manual', () async {
    const state = UpdateCheckState(skippedVersion: '1.3.0');
    final auto = await check(
        options(url('/update.json')), state, Trigger.automatic,
        now: now);
    expect(auto.outcome, isA<UpToDate>());
    final manual = await check(
        options(url('/update.json')), state, Trigger.manual,
        now: now);
    expect(manual.outcome, isA<UpdateAvailable>());
  });

  test('not due fetches nothing', () async {
    userAgent = '';
    final state =
        UpdateCheckState(lastCheck: now.subtract(const Duration(hours: 1)));
    final r = await check(
        options(url('/update.json')), state, Trigger.automatic,
        now: now);
    expect(r.outcome, isA<NotDue>());
    expect(r.state, state);
    expect(userAgent, isEmpty);
    final disabled = await check(
      options(url('/update.json')),
      const UpdateCheckState(enabled: false),
      Trigger.automatic,
      now: now,
    );
    expect(disabled.outcome, isA<NotDue>());
  });

  test('failures keep the state', () async {
    const paths = {
      '/missing': false,
      '/not-json': true,
      '/schema-2': true,
      '/large': false,
      '/slow': false,
    };
    for (final MapEntry(key: path, value: manifestError) in paths.entries) {
      final r = await check(
          options(url(path)), const UpdateCheckState(), Trigger.automatic,
          now: now);
      final outcome = r.outcome;
      expect(outcome, isA<Failed>(), reason: path);
      expect(
        (outcome as Failed).error,
        manifestError ? isA<ManifestError>() : isA<FetchError>(),
        reason: path,
      );
      expect(r.state, const UpdateCheckState(), reason: path);
    }
  });

  test('offline fails', () async {
    final closed = await ServerSocket.bind(InternetAddress.loopbackIPv4, 0);
    final port = closed.port;
    await closed.close();
    final r = await check(
      options('http://127.0.0.1:$port/update.json'),
      const UpdateCheckState(),
      Trigger.automatic,
      now: now,
    );
    expect((r.outcome as Failed).error, isA<FetchError>());
  });

  test('reads a file url', () async {
    final dir = await Directory.systemTemp.createTemp('update_check');
    addTearDown(() => dir.delete(recursive: true));
    final file = File('${dir.path}/update.json')
      ..writeAsStringSync(jsonEncode(manifest));
    final r = await check(
        options(file.uri.toString()), const UpdateCheckState(), Trigger.manual,
        now: now);
    expect(r.outcome, isA<UpdateAvailable>());
  });

  test('the current platform uses the manifest names', () {
    final p = UpdatePlatform.current();
    expect(['windows', 'macos', 'linux', 'android', 'ios'], contains(p.os));
    expect(p.arch, isNot(anyOf('x64', 'arm64', 'ia32')));
  });
}
