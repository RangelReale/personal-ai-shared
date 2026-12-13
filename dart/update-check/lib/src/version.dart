// Semantic Versioning 2.0 precedence.

class _Version {
  _Version(this.core, this.prerelease);

  /// Three numbers, as digits without leading zeros (any length).
  final List<String> core;

  /// Empty for a release.
  final List<String> prerelease;
}

final _digits = RegExp(r'^[0-9]+$');
final _identifier = RegExp(r'^[0-9A-Za-z-]+$');

bool _isDigits(String s) => _digits.hasMatch(s);

bool _hasLeadingZero(String digits) =>
    digits.length > 1 && digits.startsWith('0');

_Version? _parse(String s) {
  if (s.startsWith('v') || s.startsWith('V')) s = s.substring(1);
  // Build metadata: validated, then ignored.
  final plus = s.indexOf('+');
  if (plus >= 0) {
    final build = s.substring(plus + 1);
    if (!build.split('.').every(_identifier.hasMatch)) return null;
    s = s.substring(0, plus);
  }
  var prerelease = const <String>[];
  final dash = s.indexOf('-');
  if (dash >= 0) {
    prerelease = s.substring(dash + 1).split('.');
    if (prerelease.any(
      (id) =>
          !_identifier.hasMatch(id) || (_isDigits(id) && _hasLeadingZero(id)),
    )) {
      return null;
    }
    s = s.substring(0, dash);
  }
  final core = s.split('.');
  if (core.length != 3 ||
      core.any((part) => !_isDigits(part) || _hasLeadingZero(part))) {
    return null;
  }
  return _Version(core, prerelease);
}

/// Digit strings without leading zeros: the longer is larger, else compare as text.
int _compareNumbers(String a, String b) {
  final byLength = a.length.compareTo(b.length);
  return byLength != 0 ? byLength : a.compareTo(b);
}

int _compareIdentifiers(String a, String b) {
  final aNum = _isDigits(a), bNum = _isDigits(b);
  if (aNum && bNum) return _compareNumbers(a, b);
  if (aNum) return -1; // a number is lower than text
  if (bNum) return 1;
  // ASCII order; Dart's compareTo compares UTF-16 code units, the same for ASCII.
  return a.compareTo(b);
}

/// Whether [version] is a valid semantic version (one leading `v` or `V` allowed).
bool isValidVersion(String version) => _parse(version) != null;

/// Semantic Versioning 2.0 precedence of [a] and [b]: `-1`, `0` or `1`, or `null` when either
/// is invalid. Build metadata is ignored.
int? compareVersions(String a, String b) {
  final va = _parse(a), vb = _parse(b);
  if (va == null || vb == null) return null;
  for (var i = 0; i < 3; i++) {
    final c = _compareNumbers(va.core[i], vb.core[i]);
    if (c != 0) return c.sign;
  }
  final pa = va.prerelease, pb = vb.prerelease;
  // A prerelease is lower than its release.
  if (pa.isEmpty || pb.isEmpty) {
    return pa.isEmpty == pb.isEmpty ? 0 : (pa.isEmpty ? 1 : -1);
  }
  for (var i = 0; i < pa.length && i < pb.length; i++) {
    final c = _compareIdentifiers(pa[i], pb[i]);
    if (c != 0) return c.sign;
  }
  return pa.length.compareTo(pb.length).sign;
}
