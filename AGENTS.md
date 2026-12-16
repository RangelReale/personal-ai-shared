# personal-ai-shared

A library of unrelated shared modules, one folder per language (`rust/`, `go/`, `cpp/`,
`android/`, `dart/`) and cross-language contracts in `spec/`, plus standalone tools in `tools/`
(see `tools/README.md`) and guides per kind of app in `app-guides/`. `README.md` is for people who
use the modules: layout, how each language consumes them, versions, and what goes in.

**Building or changing an app of a kind `app-guides/` covers** (Qt 6: `app-guides/qt6.md`), here or
in another repository, read that guide first, and add what you learn to it in the same change.

The `personal-rules` plugin supplies the general rules (worktrees, commits, merging by stage,
releases, changelog). This file holds only what is specific to this repository.

## Commands

Check every language a change touches. Load the `personal-rules` skill for that language first.

- `rust/`: `cargo fmt --all --check`, `cargo clippy --workspace --all-targets -- -D warnings`,
  `cargo test --workspace`. Until the first crate exists the workspace has no members and these
  fail; `cargo metadata --no-deps --format-version 1` checks the manifest.
- `go/<module>/` (each module on its own): `gofmt -l .` (prints nothing), `go vet ./...`,
  `go test -race ./...` (`-race` needs cgo; drop it on Windows without a C compiler).
- `cpp/`: `pwsh scripts/setup.ps1` or `sh scripts/setup.sh` once (Qt into `$QT_ROOT` or
  `cpp/.qt/`), then `cmake --preset <windows|macos|linux> && cmake --build --preset <p> -j 4 &&
  ctest --preset <p>`. Top-level builds every module and its tests.
- `dart/<module>/` (each package on its own; the Flutter SDK's `dart` works): `dart pub get`,
  `dart format --set-exit-if-changed lib test`, `dart analyze`, `dart test`.
- `android/`: `./gradlew testDebugUnitTest lintDebug assembleDebug` (JDK 21). With no modules yet,
  `./gradlew help` checks the build.
- `tools/<tool>/`: the tool's own commands, in its `README.md` (a Qt tool: `cmake --preset
  <windows|macos> && cmake --build --preset <p> -j 4 && ctest --preset <p>`, Qt from
  `cpp/scripts/setup.*`).

## Rules

- Isolation: an app that uses one module must not import, download or compile anything for
  another. Why: every app pulls this repository in, and one module must stay cheap.
  - Nothing at a language root serves all modules: `rust/Cargo.toml` is a virtual workspace
    (`[workspace.dependencies]` may pin versions; a crate inherits only what it uses), `go/` has
    no `go.mod`, `dart/` has no `pubspec.yaml`, `cpp/CMakeLists.txt` finds no package, `android/` only lists modules.
  - Each module declares exactly its own dependencies, with minimal default features
    (C++: `find_package` inside `cpp/<module>/`, for example Qt6 Core Network, not Widgets;
    Android: `implementation` unless a type is part of the module's API).
  - Shared helpers become a module of their own that others depend on explicitly, once a second
    module needs them; never `common` or `utils`.
- Name a module the same everywhere: crate `rust/update-check`, Go module `go/updatecheck`,
  CMake folder `cpp/update-check` with target `shared_update_check` / `shared::update_check` and
  option `PAS_BUILD_UPDATE_CHECK`, Gradle module `:update-check`, Dart package `dart/update-check` named `update_check`, spec `spec/update-check/`.
- A new module registers itself: `members` in `rust/Cargo.toml`; `pas_module(<module> [DEPENDS
  ...])` in `cpp/CMakeLists.txt` (its CMakeLists builds tests only when `PAS_TESTS` is on and uses
  `target_compile_features(... cxx_std_20)`); `include` in `android/settings.gradle.kts`, the
  module applying `com.android.library` and `maven-publish` with a `release` publication (JitPack
  runs `publishToMavenLocal`); Go needs nothing (the release finds every `go/*/go.mod`); Dart needs nothing
  (`publish_to: none`, no `version` in its `pubspec.yaml`: apps pin the tag).
- Tests read shared vectors from `spec/<module>/` by a path from the repository root, only their
  own module's folder; never copy them into a language folder.
- One version: a release changes `rust/Cargo.toml` `[workspace.package] version` and
  `cpp/CMakeLists.txt` `project(VERSION)` together; `release.yml` checks both and pushes
  `go/<module>/vX.Y.Z` for each Go module. Do not add a version anywhere else.
- Changelog fragments start with the module name: `- update-check: ...` (`- repo: ...` for the
  whole repository).
- Tools (`tools/<tool>/`) follow `tools/README.md`: self-contained, own version from
  `<tool>/vX.Y.Z` tags, own `changelog.d/` and `CHANGELOG.md`, own `tool-<tool>.yml` release; their
  changes never touch the library version or the root `changelog.d/`.
- Swift/iOS: `Package.swift` at the root and `swift/`, one target and product per module, only
  when an iOS app needs one.
- CI: none at stage `early`. When added, it is `custom: [ci]` with one job per language folder,
  each gated on its folder's paths (and `spec/`).
