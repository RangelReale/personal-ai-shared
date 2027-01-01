# updatecheck (Go)

Tells an app when a newer release is out, from the `update.json` its releases attach. The
contract is [`spec/update-check`](../../spec/update-check/README.md); this package implements it.

```sh
go get github.com/RangelReale/personal-ai-shared/go/updatecheck@v0.7.0
```

- It uses only the standard library.
- It stores nothing: the app keeps the `State` (`Enabled`, `LastCheck`, `SkippedVersion`), which
  reads and writes as JSON, and saves the state each check returns. Start from `DefaultState()`.
- `Check` blocks while it fetches, so run it on a goroutine.
- `CurrentPlatform()` is the build's target, so an Android or iOS build picks the release's
  `android` or `ios` download.
- **Android without cgo:** Go finds no DNS server there, so every name fails to resolve. Ask
  Android for the network's DNS servers (`LinkProperties.getDnsServers`), and set `Options.Client`
  to a client whose dialer uses a `net.Resolver` on them.

```go
options := updatecheck.Options{
	AppName:        "myapp",
	CurrentVersion: version,
	ManifestURL:    updatecheck.ManifestURL("owner", "myapp"),
}
result := updatecheck.Check(ctx, options, state, updatecheck.Automatic)
// Save result.State.
if result.Outcome == updatecheck.UpdateAvailable {
	// Offer result.Update.Asset's URL (the download for this platform) or
	// result.Update.URL (the release page), "Skip this version"
	// (State.SkippedVersion) and "Later".
}
```

Checks: `go test ./...` runs the spec vectors and `Check` against a local server.
