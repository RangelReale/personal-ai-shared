# personal-ai-shared

Small pieces of code that several of my apps share, in each language the apps are written in:
Rust, Go, C++ (Qt 6) and Android (Kotlin). One repository holds every module; an app depends only
on the modules it uses.

There are no modules yet. The first planned one is `update-check`, a notify-only client for the
`update.json` manifest that [personal-ai-rules](https://github.com/RangelReale/personal-ai-rules)
releases attach.

## Layout

Language comes first, so each folder is an ordinary project for its build tool:

| Folder | What it is | A module is |
|---|---|---|
| `spec/<module>/` | the cross-language contract and shared test vectors (JSON) | a folder ([spec/README.md](spec/README.md)) |
| `rust/` | a Cargo workspace | a crate, `rust/<module>/`, package `<module>` (`update-check`) |
| `go/` | one Go module, `github.com/RangelReale/personal-ai-shared/go` | a package, `go/<module>/` (`updatecheck`) |
| `cpp/` | one CMake project (Qt 6, C++20) | a target, `cpp/<module>/`, `shared::<module>` (`shared::update_check`) |
| `android/` | a Gradle multi-module build (Kotlin) | a library module, `android/<module>/` (`:update-check`) |

Swift (`Package.swift` at the root plus `swift/`, one SwiftPM product per module) comes later,
only when an iOS app needs a module. It is not created yet.

Not every module needs every language: a module exists in the languages that apps use it from.

## Using a module

Every language uses the same tag, `vX.Y.Z` (see [Versions](#versions)).

**Rust**: a git dependency on the crate, by name and tag. Cargo finds the crate in the workspace.

```toml
[dependencies]
update-check = { git = "https://github.com/RangelReale/personal-ai-shared", tag = "v0.1.0" }
```

**Go**: import only the packages you need. The Go module lives in `go/`, so its tags are
`go/vX.Y.Z`; `go get` takes the plain version.

```sh
go get github.com/RangelReale/personal-ai-shared/go@v0.1.0
```

```go
import "github.com/RangelReale/personal-ai-shared/go/updatecheck"
```

**C++ (CMake)**: fetch the `cpp/` folder and link one target. As a subproject it uses the app's Qt
(6.8 or newer) and builds no tests.

```cmake
include(FetchContent)
FetchContent_Declare(personal_ai_shared
    GIT_REPOSITORY https://github.com/RangelReale/personal-ai-shared.git
    GIT_TAG v0.1.0
    SOURCE_SUBDIR cpp)
FetchContent_MakeAvailable(personal_ai_shared)
target_link_libraries(myapp PRIVATE shared::update_check)
```

**Android (Gradle)**: through [JitPack](https://jitpack.io), one artifact per module.

```kotlin
// settings.gradle.kts
dependencyResolutionManagement {
    repositories { maven("https://jitpack.io") }
}
// app/build.gradle.kts
dependencies {
    implementation("com.github.RangelReale.personal-ai-shared:update-check:v0.1.0")
}
```

Nothing is published to crates.io, Maven Central or GitHub Packages.

## Versions

- One version for the whole repository: every module and language moves together. The tag
  `vX.Y.Z` is the version; `rust/Cargo.toml` (`[workspace.package] version`) and
  `cpp/CMakeLists.txt` (`project(VERSION)`) hold it too, and the release fails unless they match
  the tag. Go and Android take the version from the tag.
- The release also pushes `go/vX.Y.Z` on the same commit, because the Go module is in a folder.
- `0.x` while the modules settle: a minor version may break a module's API.
- `CHANGELOG.md` lines start with the module they are about (`update-check: ...`).
- `/personal-rules:release` makes the release: it raises the version, merges the changelog
  fragments, and pushes the `vX.Y.Z` tag that starts `.github/workflows/release.yml`.

## What goes in

- Only code that at least two projects use. Code with one user stays in that project.
- Modules stand alone: no module depends on another, and each keeps its dependencies few.
- A module in more than one language has `spec/<module>/` with its contract and JSON test vectors,
  and every language's tests run those vectors.

## Building

See [AGENTS.md](AGENTS.md) for the commands that check each language.

## License

MIT, see [LICENSE](LICENSE).
