# Changelog

All notable changes to rrapps. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and rrapps uses [Semantic Versioning](https://semver.org/). Releases are the tags `rrapps/vX.Y.Z`.

Unreleased changes are fragments in `changelog.d/`; a release merges them here.

## [0.2.0] - 2026-12-16

### Added

- Repositories set up with personal-ai-rules but without update check (Android apps among them)
  are listed under Without update check, with their latest release and its platforms.
- Each row shows its repository's personal-rules stage (early, established) after the name.
- After an install or upgrade, once the new version shows as installed, rrapps ejects the macOS
  disk image and deletes the download from its cache (on Windows, the setup file).

### Changed

- Each row shows one version with a coloured status under it (Up to date, Update available),
  instead of separate Installed and Latest lines, and the versions line up down the list.
- On macOS the window looks like a Mac app: Refresh, Settings and the filter in a unified toolbar,
  a menu bar (Settings and Quit in the app menu), and each section's apps in one rounded card. It
  comes to the active Space, a click on its Dock icon brings it back, and dialogs stay attached to
  it instead of floating over other apps.
- New shortcuts: Ctrl+F (Cmd+F) filters, Ctrl+R (Cmd+R) refreshes, Ctrl+W (Cmd+W) hides the
  window, Ctrl+, (Cmd+,) opens Settings.

### Removed

- The "Token for every owner" setting: each owner has its own token, and an owner without one
  uses the GitHub CLI's.

### Fixed

- On Windows, the window and its dialogs come to the virtual desktop you are on, and dialogs open
  on the window's monitor, also after rrapps started at sign-in before every monitor was on.
- Clicking the tray icon hides a window on screen even when another app is in front.
- At sign-in, rrapps waits up to a minute for the taskbar's tray instead of starting without one.
- The window keeps its size and position between runs.
- The Settings dialog is tall enough for its text, and its fields are full width on macOS.

## [0.1.0] - 2026-12-16

### Added

- A tray app for Windows and macOS that lists the apps of chosen GitHub owners whose releases
  carry `update.json`, with the installed and the latest version and each app's icon, and
  downloads, verifies and opens the setup to install or upgrade one.
- Android, iOS and other apps with no download for the computer are listed with their platforms,
  without an install button.
