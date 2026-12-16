# tools

Small standalone programs that live beside the shared modules: apps for me, not code for other
apps. Each tool is a project of its own in `tools/<tool>/`, with its own build, version, changelog
and release. Nothing outside `tools/` depends on a tool.

| Tool | What it does | Language |
|---|---|---|
| [`rrapps`](rrapps/README.md) | tray app that lists my apps that publish `update.json`, with the installed and latest version, and installs or upgrades them | C++/Qt |

## Rules

- **Self-contained.** A tool has its own build files (`CMakeLists.txt` + `CMakePresets.json`,
  `Cargo.toml`, `go.mod`...) and never becomes part of a language folder's build: `cpp/`,
  `rust/`, `go/`, `dart/` and `android/` do not list tools.
- **Uses modules like an app does,** but from the same checkout: a C++ tool adds `../../cpp` with
  `add_subdirectory` and turns on only the `PAS_BUILD_<MODULE>` it links. So a tool always builds
  against the modules of its own commit.
- **Its own version.** The tag `<tool>/vX.Y.Z` is the version (for example `rrapps/v1.2.0`). No
  version sits in the tree: the release passes it to the build (`-D<TOOL>_VERSION=1.2.0`). The
  library's `vX.Y.Z` tags and `rust/Cargo.toml`/`cpp/CMakeLists.txt` versions never move for a tool.
- **Its own changelog:** fragments in `tools/<tool>/changelog.d/` (`<branch>.<type>.md`), merged
  into `tools/<tool>/CHANGELOG.md` by the tool's release. Never in the root `changelog.d/`.
- **Its own release.** `.github/workflows/tool-<tool>.yml` runs on `<tool>/v*` tags and calls a
  reusable workflow for the tool's kind (`tool-release-qt.yml` for Qt desktop tools). The release
  is never marked "latest": that stays with the library. It attaches `update.json`, so `rrapps`
  (which reads every release stream of a repository, not only the latest) lists the tool.
- **Names:** lower case, letters and digits and hyphens. Not `go`, `cpp`, `rust`, `dart`,
  `android`, `spec` or `swift`: `go/<module>/vX.Y.Z` tags already use the `go/` prefix.

## Adding a tool

1. Make `tools/<tool>/` with its build, `README.md`, `CHANGELOG.md` and `changelog.d/`.
2. Add it to the table above and to the root `README.md`.
3. For a Qt desktop tool, copy `.github/workflows/tool-rrapps.yml` to `tool-<tool>.yml` and change
   the tool name; follow `rrapps`' layout (`CMakeLists.txt` takes `<TOOL>_VERSION`, `cpack` makes
   `<tool>-<version>-win64.exe` and `<tool>-<version>-macos.dmg`, `scripts/release-macos.sh
   <version>` signs and notarises, reading `NOTARY_KEY`, `NOTARY_KEY_ID` and `NOTARY_ISSUER`).
4. Let the repository's `release` environment (which holds the macOS signing secrets) admit
   `<tool>/v*` tags.

## Releasing a tool

1. On a branch: move the tool's `changelog.d/` fragments into a `## [X.Y.Z] - <date>` section of
   its `CHANGELOG.md`, in a commit of its own (`chore(<tool>): release vX.Y.Z`), and merge it.
2. Tag the merge on `master`: `git tag -a <tool>/vX.Y.Z -m "<tool> vX.Y.Z"` and push the tag.
