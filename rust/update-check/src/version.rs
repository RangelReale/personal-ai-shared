//! Semantic Versioning 2.0 precedence.

use std::cmp::Ordering;

struct Version<'a> {
    /// Three numbers, as digits without leading zeros (any length).
    core: [&'a str; 3],
    /// Empty for a release.
    prerelease: Vec<&'a str>,
}

fn is_digits(s: &str) -> bool {
    !s.is_empty() && s.bytes().all(|b| b.is_ascii_digit())
}

fn is_identifier(s: &str) -> bool {
    !s.is_empty() && s.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-')
}

fn has_leading_zero(digits: &str) -> bool {
    digits.len() > 1 && digits.starts_with('0')
}

fn parse(s: &str) -> Option<Version<'_>> {
    let s = s.strip_prefix(['v', 'V']).unwrap_or(s);
    // Build metadata: validated, then ignored.
    let s = match s.split_once('+') {
        Some((rest, build)) => {
            if !build.split('.').all(is_identifier) {
                return None;
            }
            rest
        }
        None => s,
    };
    let (core, prerelease) = match s.split_once('-') {
        Some((core, pre)) => {
            let ids: Vec<&str> = pre.split('.').collect();
            if ids
                .iter()
                .any(|id| !is_identifier(id) || (is_digits(id) && has_leading_zero(id)))
            {
                return None;
            }
            (core, ids)
        }
        None => (s, Vec::new()),
    };
    let mut parts = core.split('.');
    let mut numbers = [""; 3];
    for n in &mut numbers {
        let part = parts.next()?;
        if !is_digits(part) || has_leading_zero(part) {
            return None;
        }
        *n = part;
    }
    if parts.next().is_some() {
        return None;
    }
    Some(Version {
        core: numbers,
        prerelease,
    })
}

/// Digit strings without leading zeros: the longer is larger, else compare as text.
fn compare_numbers(a: &str, b: &str) -> Ordering {
    a.len().cmp(&b.len()).then_with(|| a.cmp(b))
}

fn compare_identifiers(a: &str, b: &str) -> Ordering {
    match (is_digits(a), is_digits(b)) {
        (true, true) => compare_numbers(a, b),
        (true, false) => Ordering::Less, // a number is lower than text
        (false, true) => Ordering::Greater,
        (false, false) => a.cmp(b), // ASCII order
    }
}

fn compare(a: &Version<'_>, b: &Version<'_>) -> Ordering {
    for (x, y) in a.core.iter().zip(&b.core) {
        let c = compare_numbers(x, y);
        if c != Ordering::Equal {
            return c;
        }
    }
    match (a.prerelease.is_empty(), b.prerelease.is_empty()) {
        (true, true) => Ordering::Equal,
        (true, false) => Ordering::Greater, // a release is higher than its prerelease
        (false, true) => Ordering::Less,
        (false, false) => {
            for (x, y) in a.prerelease.iter().zip(&b.prerelease) {
                let c = compare_identifiers(x, y);
                if c != Ordering::Equal {
                    return c;
                }
            }
            a.prerelease.len().cmp(&b.prerelease.len())
        }
    }
}

/// Semantic Versioning 2.0 precedence, or `None` when either version is invalid. One leading
/// `v` or `V` is stripped; build metadata is ignored.
pub fn compare_versions(a: &str, b: &str) -> Option<Ordering> {
    Some(compare(&parse(a)?, &parse(b)?))
}

/// Whether a version is valid semver (after one leading `v` or `V`).
pub fn is_valid_version(version: &str) -> bool {
    parse(version).is_some()
}
