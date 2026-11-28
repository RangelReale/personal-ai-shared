# personal-ai-shared

Shared modules for my apps, one folder per language (`rust/`, `go/`, `cpp/`, `android/`) and
cross-language contracts in `spec/`. `README.md` is for people who use the modules: layout, how
each language consumes them, versions, and what goes in.

The `personal-rules` plugin supplies the general rules (worktrees, commits, merging by stage,
releases, changelog). This file holds only what is specific to this repository.

## Commands

Run each from its folder; check every language a change touches. Load the `personal-rules` skill
for that language first.

- `rust/`: `cargo fmt --all --check`, `cargo clippy --workspace --all-targets -- -D warnings`,
  `cargo test --workspace`. Until the first crate exists the workspace has no members and these
  fail; `cargo metadata --no-deps --format-version 1` checks the manifest.
- `go/`: `gofmt -l .` (prints nothing), `go vet ./...`, `go test -race ./...` (`-race` needs cgo;
  drop it on Windows without a C compiler).
- `cpp/`: `pwsh scripts/setup.ps1` or `sh scripts/setup.sh` once (Qt into `$QT_ROOT` or
  `cpp/.qt/`), then `cmake --preset <windows|macos|linux> && cmake --build --preset <p> -j 4 &&
  ctest --preset <p>`.
- `android/`: `./gradlew testDebugUnitTest lintDebug assembleDebug` (JDK 21). With no modules yet,
  `./gradlew help` checks the build.

## Rules

- Follow the "What goes in" rules in `README.md`: two users at least, modules stand alone, a spec
  with JSON vectors for every multi-language module. Why: this repository is a dependency of many
  apps, so each module must be cheap to pull in.
- Name a module the same everywhere: crate `update-check`, Go package `updatecheck`, CMake target
  `shared::update_check` (`shared_update_check`), Gradle module `:update-check`, spec
  `spec/update-check/`.
- Tests read shared vectors from `spec/<module>/` by a path from the repository root; never copy
  them into a language folder.
- A new module registers itself: `members` in `rust/Cargo.toml`, `add_subdirectory` in
  `cpp/CMakeLists.txt`, `include` in `android/settings.gradle.kts`. An Android module applies
  `com.android.library` and `maven-publish`, with a `release` publication named after the module
  (JitPack runs `publishToMavenLocal`).
- One version: a release changes `rust/Cargo.toml` `[workspace.package] version` and
  `cpp/CMakeLists.txt` `project(VERSION)` together; `release.yml` checks both and pushes
  `go/vX.Y.Z`. Do not add a version anywhere else.
- Changelog fragments start with the module name: `- update-check: ...` (`- repo: ...` for the
  whole repository).
- Swift/iOS: `Package.swift` at the root and `swift/`, only when an iOS app needs a module.
- CI: none at stage `early`. When added, it is `custom: [ci]` with one job per language folder,
  each gated on its folder's paths (and `spec/`).
