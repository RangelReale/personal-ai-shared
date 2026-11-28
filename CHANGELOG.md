# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[Semantic Versioning](https://semver.org/). One version covers every module and language; each
line starts with the module it is about (`update-check: ...`), or `repo:` for the whole repository.

## [0.1.0] - 2026-11-28

### Added

- repo: Repository layout for shared modules in Rust, Go, C++ (Qt 6) and Android (Kotlin).
- update-check: C++/Qt client `shared::update_check` (Qt 6.10+, Core and Network) that reads a release's `update.json`, compares versions as semver, picks the download for the running platform, and honours a 24-hour throttle, a skipped version and an off switch; with the cross-language contract and test vectors in `spec/update-check/`.
