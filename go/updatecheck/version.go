package updatecheck

import (
	"cmp"
	"strings"
)

// version is a parsed semantic version.
type version struct {
	// core is three numbers, as digits without leading zeros (any length).
	core [3]string
	// prerelease is empty for a release.
	prerelease []string
}

func isDigits(s string) bool {
	if s == "" {
		return false
	}
	for i := range len(s) {
		if s[i] < '0' || s[i] > '9' {
			return false
		}
	}
	return true
}

func isIdentifier(s string) bool {
	if s == "" {
		return false
	}
	for i := range len(s) {
		c := s[i]
		if !(c >= '0' && c <= '9' || c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c == '-') {
			return false
		}
	}
	return true
}

func hasLeadingZero(digits string) bool { return len(digits) > 1 && digits[0] == '0' }

func parseVersion(s string) (version, bool) {
	if s != "" && (s[0] == 'v' || s[0] == 'V') {
		s = s[1:]
	}
	// Build metadata is checked, then ignored.
	s, build, hasBuild := strings.Cut(s, "+")
	if hasBuild {
		for id := range strings.SplitSeq(build, ".") {
			if !isIdentifier(id) {
				return version{}, false
			}
		}
	}
	core, pre, hasPre := strings.Cut(s, "-")
	var v version
	if hasPre {
		v.prerelease = strings.Split(pre, ".")
		for _, id := range v.prerelease {
			if !isIdentifier(id) || isDigits(id) && hasLeadingZero(id) {
				return version{}, false
			}
		}
	}
	parts := strings.Split(core, ".")
	if len(parts) != len(v.core) {
		return version{}, false
	}
	for i, part := range parts {
		if !isDigits(part) || hasLeadingZero(part) {
			return version{}, false
		}
		v.core[i] = part
	}
	return v, true
}

// compareNumbers compares digits without leading zeros: the longer is larger,
// else they compare as text.
func compareNumbers(a, b string) int {
	return cmp.Or(cmp.Compare(len(a), len(b)), strings.Compare(a, b))
}

func compareIdentifiers(a, b string) int {
	switch da, db := isDigits(a), isDigits(b); {
	case da && db:
		return compareNumbers(a, b)
	case da:
		return -1 // a number is lower than text
	case db:
		return 1
	default:
		return strings.Compare(a, b)
	}
}

// CompareVersions compares two versions by the precedence of Semantic
// Versioning 2.0: -1, 0 or 1. ok is false when either version is invalid. One
// leading "v" or "V" is stripped, and build metadata is ignored.
func CompareVersions(a, b string) (order int, ok bool) {
	va, okA := parseVersion(a)
	vb, okB := parseVersion(b)
	if !okA || !okB {
		return 0, false
	}
	for i := range va.core {
		if c := compareNumbers(va.core[i], vb.core[i]); c != 0 {
			return c, true
		}
	}
	switch pa, pb := va.prerelease, vb.prerelease; {
	case len(pa) == 0 || len(pb) == 0:
		// A release is higher than its prerelease.
		return cmp.Compare(min(len(pb), 1), min(len(pa), 1)), true
	default:
		for i := range min(len(pa), len(pb)) {
			if c := compareIdentifiers(pa[i], pb[i]); c != 0 {
				return c, true
			}
		}
		return cmp.Compare(len(pa), len(pb)), true
	}
}

// IsValidVersion reports whether version is a semantic version, after one
// leading "v" or "V".
func IsValidVersion(version string) bool {
	_, ok := parseVersion(version)
	return ok
}
