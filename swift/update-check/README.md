# update-check (Swift)

Tells an app when a newer release is out, from the `update.json` its releases attach. The
contract is [`spec/update-check`](../../spec/update-check/README.md); this module implements it.

```swift
.package(url: "https://github.com/RangelReale/personal-ai-shared", exact: "0.4.0")
// and in the target
.product(name: "UpdateCheck", package: "personal-ai-shared")
```

- Only Foundation, for macOS 14 and iOS 17 or later. `check` is async and never throws. A failure
  comes back as `.failed`, with a `Problem` that holds no text from the system or the server, so it can
  be logged as it is.
- The module stores nothing. The app keeps `UpdateCheckState`, which is `Codable`, and saves the state
  that each check returns. It can also keep `result.manifest`, and make an `Update` from it at the next
  start, so that a version stays known without another check.
- `UpdatePlatform.current` is the system that the app was built for, so an iOS build picks the
  release's `ios` download.
- `plainNotes` removes the marks of Markdown from the notes, for a plain text view.
- A sandboxed Mac app needs the entitlement `com.apple.security.network.client`.

```swift
import UpdateCheck

guard let manifest = UpdateChecker.manifestURL(owner: "owner", repo: "myapp") else { return }
let checker = UpdateChecker(appName: "myapp", currentVersion: "1.2.0", manifest: manifest)
let state = UpdateCheckState()  // load it from the app's settings
let result = await checker.check(state, .automatic)
// save result.state
if case .available(let update) = result.outcome {
    // Offer update.downloadURL (this system's download, else the release page),
    // "Skip this version" (state.skippedVersion = update.version) and "Later".
}
```

An app that runs for a long time asks again now and then. The module lets one automatic check through in
24 hours. Working example: AI Account Switch `Core/Sources/AccountSwitchCore/Updates.swift`.

Checks, at the root of the repository: `swift build`, `swift test` (the spec vectors, and `check`
against a local server).
