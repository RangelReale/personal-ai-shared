<img src="docs/icon.svg" alt="personal-ai-shared icon: one shared core linked to a module in each language" width="96" align="right">

# personal-ai-shared

A library of small, unrelated modules that several of my apps share, in each language the apps
are written in: Rust, Go, C++ (Qt 6), Android (Kotlin), Dart (Flutter) and Swift. One repository holds every module; an
app that uses one module builds and downloads nothing for the others.

## Modules

| Module | What it does | Languages |
|---|---|---|
| [`update-check`](spec/update-check/README.md) | notify-only client for the `update.json` manifest that [personal-ai-rules](https://github.com/RangelReale/personal-ai-rules) releases attach | C++/Qt ([usage](cpp/update-check/README.md)), Rust ([usage](rust/update-check/README.md)), Go ([usage](go/updatecheck/README.md)), Dart/Flutter ([usage](dart/update-check/README.md)), Swift ([usage](swift/update-check/README.md)), Android/Kotlin ([usage](android/update-check/README.md)) |

## App guides

[`app-guides/`](app-guides/README.md) keeps what I learned building one kind of app, so the next
one starts with it: [Android apps](app-guides/android.md),
[Qt 6 desktop apps](app-guides/qt6.md) and [Swift apps for macOS and iOS](app-guides/swift.md) so far.

## Claude skill backups

[`claude-skills/`](claude-skills/README.md) keeps backup copies of my local Claude Code skills. They
do not run from here; a skill is copied to a machine to use it.

## Layout

Language comes first, so each folder is an ordinary project for its build tool. The root of each
folder is a neutral container that holds no module code; each module sits beside the others:

| Folder | What it is | A module is |
|---|---|---|
| `spec/` | cross-language contracts | `spec/<module>/`: the contract and JSON test vectors ([spec/README.md](spec/README.md)) |
| `rust/` | a virtual Cargo workspace | a crate, `rust/<module>/`, package `<module>` (`update-check`) |
| `go/` | a folder of Go modules, no `go.mod` of its own | a Go module, `go/<module>/go.mod`, path `github.com/RangelReale/personal-ai-shared/go/<module>` (`updatecheck`) ([go/README.md](go/README.md)) |
| `cpp/` | a CMake project that only adds modules | a target, `cpp/<module>/`, `shared::<module>` (`shared::update_check`), behind the option `PAS_BUILD_<MODULE>` |
| `android/` | a Gradle multi-module build (Kotlin) | a library module, `android/<module>/` (`:update-check`) |
| `dart/` | a folder of Dart packages, no `pubspec.yaml` of its own | a package, `dart/<module>/`, named `<module>` in snake case (`update_check`) |
| `swift/` | the Swift code; `Package.swift` is at the root, because SwiftPM finds a git package only there | a target and product, `swift/<module>/`, named `<module>` in camel case (`UpdateCheck`) |

Not every module needs every language: a module exists in the languages that apps use it from.

## Using a module

Every language uses the same release tag, `vX.Y.Z` (see [Versions](#versions)).

**Rust**: a git dependency on the crate, by name and tag. Cargo builds only that crate and its
dependencies.

```toml
[dependencies]
update-check = { git = "https://github.com/RangelReale/personal-ai-shared", tag = "v0.2.0" }
```

**Go**: each module is a Go module of its own, tagged `go/<module>/vX.Y.Z`; `go get` takes the
plain version.

```sh
go get github.com/RangelReale/personal-ai-shared/go/updatecheck@v0.7.0
```

**C++ (CMake)**: fetch the `cpp/` folder, turn on the modules you link, and link them. Fetched
like this every module is off by default, builds no tests, and uses the app's Qt (6.10 or newer,
C++20). A module's dependencies on other modules turn on with it.

```cmake
include(FetchContent)
set(PAS_BUILD_UPDATE_CHECK ON)
FetchContent_Declare(personal_ai_shared
    GIT_REPOSITORY https://github.com/RangelReale/personal-ai-shared.git
    GIT_TAG v0.1.0
    SOURCE_SUBDIR cpp)
FetchContent_MakeAvailable(personal_ai_shared)
target_link_libraries(myapp PRIVATE shared::update_check)
```

**Android (Gradle)**: through [JitPack](https://jitpack.io). While `update-check` is the only Android
module, JitPack leaves its name out, as below. With a second module, each becomes
`com.github.RangelReale.personal-ai-shared:<module>:<tag>`.

```kotlin
// settings.gradle.kts
dependencyResolutionManagement {
    repositories { maven("https://jitpack.io") }
}
// app/build.gradle.kts
dependencies {
    implementation("com.github.RangelReale:personal-ai-shared:v0.6.0")
}
```

**Dart (Flutter)**: a git dependency on the package's folder, by tag. Pub fetches the repository
once and builds only that package.

```yaml
dependencies:
  update_check:
    git:
      url: https://github.com/RangelReale/personal-ai-shared.git
      path: dart/update-check
      ref: v0.3.0
```

**Swift (SwiftPM)**: a package dependency on this repository, by tag. An app builds only the
products it names. The package needs macOS 14 or iOS 17.

```swift
// Package.swift
dependencies: [
    .package(url: "https://github.com/RangelReale/personal-ai-shared", exact: "0.4.0"),
],
targets: [
    .target(name: "MyApp", dependencies: [.product(name: "UpdateCheck", package: "personal-ai-shared")]),
]
```

Nothing is published to crates.io, pub.dev, Maven Central or GitHub Packages.

## Versions

- One version for the whole repository: every module and language moves together. The tag
  `vX.Y.Z` is the version; `rust/Cargo.toml` (`[workspace.package] version`) and
  `cpp/CMakeLists.txt` (`project(VERSION)`) hold it too, and the release fails unless they match
  the tag. Go, Android, Dart and Swift take the version from the tag.
- The release also pushes `go/<module>/vX.Y.Z` for every Go module, on the same commit.
- `0.x` while the modules settle: a minor version may break a module's API.
- `CHANGELOG.md` describes the repository; each line starts with the module it is about
  (`update-check: ...`), or `repo:`.
- `/personal-rules:release` makes the release: it raises the version, merges the changelog
  fragments, and pushes the `vX.Y.Z` tag that starts `.github/workflows/release.yml`.

## What goes in

- Only code that at least two projects use. Code with one user stays in that project.
- **Isolation**: an app that uses one module imports, downloads (beyond the repository checkout)
  and compiles nothing for the others. Each module declares only its own dependencies, with
  minimal default features; nothing at a language folder's root is shared by every module.
- Modules stand alone. Code that two modules really share (semver comparison, say) becomes a
  small module of its own (`rust/semver`, `go/semver`, `shared::semver`, `:semver`, `dart/semver`) that they
  depend on explicitly; never a catch-all `common` or `utils`. Until a second user exists, the
  helper stays inside the module that uses it.
- A module in more than one language has `spec/<module>/` with its contract and JSON test vectors,
  and every language's tests run those vectors. A module's tests read only its own spec folder.

## Building

See [AGENTS.md](AGENTS.md) for the commands that check each language.

## License

MIT, see [LICENSE](LICENSE).

## Author

Rangel Reale <realerangel@gmail.com>
