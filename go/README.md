# Go modules

Every shared module is a Go module of its own, so an app's module graph holds only the
dependencies of the modules it imports. There is no `go.mod` in this folder.

- `go/<module>/go.mod` declares `module github.com/RangelReale/personal-ai-shared/go/<module>`
  (`go/updatecheck`), with the package in the same folder.
- Tags: each release `vX.Y.Z` also gets `go/<module>/vX.Y.Z` for every module here, on the same
  commit (`.github/workflows/release.yml` pushes them). `go get` takes the plain version:
  `go get github.com/RangelReale/personal-ai-shared/go/updatecheck@v0.1.0`.
- A module that uses another (`go/semver`) requires it in its `go.mod` at the release's version,
  never through a `replace`. To build against the local copy, use a `go.work` in this folder
  (`go work init ./updatecheck ./semver`); it is gitignored.
- Use the oldest `go` line the module needs, so apps on older Go can still use it.
