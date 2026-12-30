# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[Semantic Versioning](https://semver.org/). One version covers every module and language; each
line starts with the module it is about (`update-check: ...`), or `repo:` for the whole repository.

## [0.6.0] - 2026-12-30

### Added

- update-check: Android library `:update-check` (`android/update-check`, Kotlin, Android 8 or later), the same contract as the other modules, with no dependencies beyond the Kotlin standard library. It also reads the optional `package` of a download, the Android package name.
- update-check: the spec names the optional `package` field of an entry of `assets`.

## [0.5.0] - 2026-12-26

### Added

- update-check: The C++ module can tell what changed in every version since the running one, from the repository's `CHANGELOG.md`. It is off unless the app sets `Checker::Options::changelogUrl`; `Update::releases` then has the versions.
- update-check: `Changelog` in the C++ module fetches the whole changelog, for a window with the history of versions.

## [0.4.0] - 2026-12-24

### Added

- update-check: Swift package product `UpdateCheck` (`swift/update-check`, with `Package.swift` at the root) for macOS 14 and iOS 17 apps, the same contract as the other modules, with no dependencies beyond Foundation.

## [0.3.0] - 2026-12-13

### Added

- update-check: Dart package `update_check` (`dart/update-check`) for Flutter apps, the same contract as the Rust and C++ modules, with no dependencies beyond `dart:io`.

## [0.2.0] - 2026-11-28

### Added

- update-check: Rust crate `update-check` (`rust/update-check`), the same contract as the C++ module: `check()` fetches with ureq and rustls (feature `http`, on by default), and `parse_manifest`, `is_due` and `evaluate` work without it.
- update-check: the spec names the `android` and `ios` platforms, whose downloads have the keys `android` and `ios`.

## [0.1.0] - 2026-11-28

### Added

- repo: Repository layout for shared modules in Rust, Go, C++ (Qt 6) and Android (Kotlin).
- update-check: C++/Qt client `shared::update_check` (Qt 6.10+, Core and Network) that reads a release's `update.json`, compares versions as semver, picks the download for the running platform, and honours a 24-hour throttle, a skipped version and an off switch; with the cross-language contract and test vectors in `spec/update-check/`.
