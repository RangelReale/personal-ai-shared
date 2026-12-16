# Changelog

All notable changes to rrapps. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and rrapps uses [Semantic Versioning](https://semver.org/). Releases are the tags `rrapps/vX.Y.Z`.

Unreleased changes are fragments in `changelog.d/`; a release merges them here.

## [0.1.0] - 2026-12-16

### Added

- A tray app for Windows and macOS that lists the apps of chosen GitHub owners whose releases
  carry `update.json`, with the installed and the latest version and each app's icon, and
  downloads, verifies and opens the setup to install or upgrade one.
- Android, iOS and other apps with no download for the computer are listed with their platforms,
  without an install button.
