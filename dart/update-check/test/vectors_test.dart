// Runs the shared vectors in spec/update-check/vectors.

import 'dart:convert';
import 'dart:io';

import 'package:test/test.dart';
import 'package:update_check/update_check.dart';

/// The cases of a vector file, read from the repository root (tests run in dart/update-check).
List<Map<String, Object?>> cases(String file) {
  final path = '../../spec/update-check/vectors/$file';
  final root =
      jsonDecode(File(path).readAsStringSync()) as Map<String, Object?>;
  final cases = (root['cases'] as List).cast<Map<String, Object?>>();
  if (cases.isEmpty) throw StateError('$file has no cases');
  return cases;
}

UpdateCheckState state(Object? v) {
  final m = v as Map<String, Object?>;
  final last = m['last_check'] as String?;
  return UpdateCheckState(
    enabled: m['enabled'] as bool,
    lastCheck: last == null ? null : DateTime.parse(last),
    skippedVersion: m['skipped_version'] as String?,
  );
}

Trigger trigger(Object? v) => switch (v) {
      'auto' => Trigger.automatic,
      'manual' => Trigger.manual,
      _ => throw ArgumentError('trigger $v'),
    };

UpdatePlatform platform(Map<String, Object?> c) =>
    UpdatePlatform(c['os'] as String, c['arch'] as String);

void main() {
  group('compare', () {
    for (final c in cases('compare.json')) {
      test(c['name'], () {
        expect(
            compareVersions(c['a'] as String, c['b'] as String), c['expected']);
      });
    }
  });

  group('manifest', () {
    for (final c in cases('manifest.json')) {
      test(c['name'], () {
        final raw = c['raw'] as String;
        if (c['valid'] != true) {
          expect(() => parseManifest(raw), throwsA(isA<ManifestError>()));
          return;
        }
        final m = parseManifest(raw);
        expect(m.version, c['version']);
        expect(m.url, c['url']);
        expect(m.notes, c['notes']);
        expect(m.assets.keys.toList()..sort(), c['asset_keys']);
      });
    }
  });

  group('asset', () {
    for (final c in cases('asset.json')) {
      test(c['name'], () {
        final manifest = parseManifest(
          jsonEncode({
            'schema': 1,
            'version': '1.0.0',
            'url': 'https://e.com/r',
            'assets': c['assets']
          }),
        );
        expect(findAsset(manifest, platform(c))?.key, c['expected']);
      });
    }
  });

  group('due', () {
    for (final c in cases('due.json')) {
      test(c['name'], () {
        final now = DateTime.parse(c['now'] as String);
        expect(isDue(state(c['state']), now, trigger(c['trigger'])),
            c['expected']);
      });
    }
  });

  group('evaluate', () {
    for (final c in cases('evaluate.json')) {
      test(c['name'], () {
        final manifest = parseManifest(jsonEncode(c['manifest']));
        final update = evaluate(
          manifest,
          c['current'] as String,
          state(c['state']),
          trigger(c['trigger']),
          platform(c),
        );
        final expected = c['expected'] as Map<String, Object?>?;
        if (expected == null) {
          expect(update, isNull);
          return;
        }
        expect(update, isNotNull);
        expect(update!.version, expected['version']);
        expect(update.url, expected['url']);
        expect(update.asset?.key, expected['asset_key']);
      });
    }
  });
}
